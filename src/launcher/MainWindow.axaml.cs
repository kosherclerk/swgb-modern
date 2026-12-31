using System.Diagnostics;
using System.IO;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Interactivity;
using Avalonia.Platform.Storage;
using Avalonia.Threading;
using SWGBModern.Core;

namespace SWGBModern;

public partial class MainWindow : Window
{
    private readonly MainViewModel _vm = new();

    public MainWindow()
    {
        InitializeComponent();
        WindowTexts.Translate(this);
        DataContext = _vm;
        Opened += async (_, _) =>
        {
            LauncherLog.Write($"window opened: {Toolkit}, {ClientSize.Width:0}x{ClientSize.Height:0}, scale {RenderScaling}");
            if (_again) return;
            if (Environment.GetCommandLineArgs().Contains("--updated"))
            {
                Updater.CleanupAfterUpdate();
                if (_vm.IsInstalled) await TryInstall(silent: true);   // after Uninstall, only Play or Install puts it back
                _vm.Status = F($"Updated to {_vm.Version}.");
            }
            else
            {
                // let the window paint before the first-run question appears
                if (_vm.GameDir != null)
                {
                    await Dispatcher.UIThread.InvokeAsync(() => { }, DispatcherPriority.ContextIdle);
                    await AskProfileIfFirstRun();
                }
                if (_vm.CheckUpdates) await CheckForUpdates(interactive: false);
            }
        };
        Closing += (_, e) => { if (_vm.ModBusy) { e.Cancel = true; _vm.Status = T("A mod is still being copied. Wait for it to finish or cancel it on the Mods tab."); } };
        Closing += (_, _) => { if (!_replaced) try { _vm.SaveAll(closing: true); } catch { } };
    }

    /// <summary>All texts are made with the window, so another language needs a new one.</summary>
    private void Language_Changed(object? sender, SelectionChangedEventArgs e)
    {
        if (e.RemovedItems.Count == 0 || !IsLoaded || e.AddedItems is not [Choice to]) return;      // the first choice, made by the program
        _vm.Language = to.Value;                                 // the binding does it only after this event
        try { _vm.Prefs.Save(); } catch { }                      // the choice counts even if the rest can't be saved now
        if (_vm.ModBusy || _updating || _starting || _vm.Generating) { _vm.Status = T("The new language is used the next time you start the launcher."); return; }
        try { _vm.SaveAll(closing: true); }
        catch (Exception ex) { _ = FileError(T("Could not save settings"), ex); return; }
        _replaced = true;
        var next = new MainWindow { WindowStartupLocation = WindowStartupLocation.Manual, Position = Position, Width = Width, Height = Height, WindowState = WindowState, _again = true };
        if (App.Desktop is { } desktop) desktop.MainWindow = next;
        next.Show();
        Close();
    }
    // Win32, X11 or Wayland: the part of Avalonia that made the window
    private string? Toolkit => PlatformImpl?.GetType().Assembly.GetName().Name;

    private bool _again, _replaced;       // made for another language; its settings are with the new window


    private void ProfileFaithful_Click(object? sender, RoutedEventArgs e) { _vm.ApplyProfile("faithful"); _vm.Status = T("Faithful profile selected. Click Save or Play to apply it."); }
    private void ProfileEnhanced_Click(object? sender, RoutedEventArgs e) { _vm.ApplyProfile("enhanced"); _vm.Status = T("Enhanced profile selected. Click Save or Play to apply it."); }

    /// <summary>First start: let the player choose between the original look and all enhancements.</summary>
    private async Task AskProfileIfFirstRun()
    {
        if (_vm.Prefs.Profile != null) return;
        var r = await MessageDialog.Show(this,
            T("How would you like to play?\n\n" +
            "Yes: Enhanced. Widescreen, 60 fps, sharp text and smooth fog of war.\n\n" +
            "No: Faithful. The original look with compatibility fixes only.\n\n" +
            "You can change this at any time on the Components tab."),
            T("Choose a profile"), Buttons.YesNo);
        _vm.ApplyProfile(r == Answer.Yes ? "enhanced" : "faithful");
        try { _vm.SaveAll(); } catch { }
    }

    private async void Save_Click(object? sender, RoutedEventArgs e) { if (await Save()) _vm.Status = T("Settings saved."); }
    private async Task<bool> Save()
    {
        try { _vm.SaveAll(); return true; }
        catch (Exception ex) { await FileError(T("Could not save settings"), ex); return false; }
    }

    /// <summary>Puts the mod's files where they are missing or out of date; repair: writes them again in any case.</summary>
    private async Task<bool> TryInstall(bool silent, bool repair = false)
    {
        if (_vm.GameDir == null) { if (!silent) await MessageDialog.Show(this, T("Select the game folder first.")); return false; }
        try
        {
            var inst = new Installer(_vm.GameDir);
            if (repair || inst.State() != InstallState.Installed) inst.Install();
            _vm.LogHere();
            _vm.SaveAll();
            if (_vm.SelectedGame?.Mod is { } mod)
            {
                var own = new Installer(mod.Dir);
                if (repair || own.State() != InstallState.Installed) own.Install();
                _vm.CopySettingsTo(mod.Dir);
            }
            _vm.RefreshInstallState();
            if (!silent) _vm.Status = T("SWGB Modern was installed.");
            return true;
        }
        catch (Exception ex) { await FileError(T("Installation failed"), ex); }
        return false;
    }

    /// <summary>The two usual reasons in plain words, anything else as it is.</summary>
    private async Task FileError(string what, Exception ex)
    {
        LauncherLog.Write($"{English(what)}: {ex}");
        bool running = ex is IOException && ex.HResult == unchecked((int)0x80070020) ||
                       ex is UnauthorizedAccessException && Process.GetProcesses().Any(p => p.ProcessName.StartsWith("battlegrounds", StringComparison.OrdinalIgnoreCase));
        if (running)
            await MessageDialog.Show(this, T("The game is still running. Close it and try again."));
        else if (ex is UnauthorizedAccessException)
            await MessageDialog.Show(this, OperatingSystem.IsWindows()
                ? T("Windows blocked access to the game folder. If the game is in Program Files, run the launcher once as administrator or move the game to another folder.")
                : T("The launcher isn't allowed to change files in the game folder. Move the game to a folder of your own, such as your home folder."));
        else await Error(what, ex);
    }

    private async void Install_Click(object? sender, RoutedEventArgs e) => await TryInstall(silent: false, repair: true);

    private async void Uninstall_Click(object? sender, RoutedEventArgs e)
    {
        if (_vm.GameDir == null) return;
        var r = await MessageDialog.Show(this,
            (_vm.Games.Any(g => g.Mod != null)
                ? T("This removes the mod from the game folder and restores any files it replaced. The game, your saved games and the versions on the Mods tab are not affected.")
                : T("This removes the mod from the game folder and restores any files it replaced. The game and your saved games are not affected.")) + "\n\n" +
            T("Do you also want to delete the mod's settings, logs, crash dumps and captures?\n\nYes: uninstall and delete them\nNo: uninstall, but keep them\nCancel: don't uninstall"),
            T("Uninstall SWGB Modern"), Buttons.YesNoCancel);
        if (r == Answer.Cancel) return;
        try
        {
            if (r == Answer.Yes) LauncherLog.MoveTo(LauncherLog.Home);     // its folder is deleted
            bool all = new Installer(_vm.GameDir).Uninstall(keepSettings: r == Answer.No);
            if (r == Answer.Yes) _vm.ResetSettings();
            _vm.Status = all ? T("SWGB Modern was uninstalled. Clicking Play installs it again.") : F($"SWGB Modern was uninstalled. An older ddraw.dll or dsound.dll of yours is still in the folder {@"SWGBModern\backup"}.");
        }
        catch (Exception ex) { await FileError(T("Uninstall failed"), ex); }
        _vm.RefreshInstallState();
    }

    private async Task<string?> ChooseFolder(string title) =>
        await StorageProvider.OpenFolderPickerAsync(new FolderPickerOpenOptions { Title = title }) is [var folder, ..] ? folder.TryGetLocalPath() : null;

    private async void Browse_Click(object? sender, RoutedEventArgs e)
    {
        if (await ChooseFolder(T("Select the Star Wars Galactic Battlegrounds folder")) is not { } chosen) return;
        var dir = GameLocator.Normalize(chosen);
        if (dir == null) { await MessageDialog.Show(this, T("The game wasn't found in this folder. Select the folder that contains battlegrounds_x1.exe or Battlegrounds.exe.")); return; }
        try { _vm.SwitchTo(System.IO.Path.TrimEndingDirectorySeparator(dir)); }
        catch (Exception ex) { await FileError(T("Could not save settings"), ex); }
    }

    private void OpenFolder_Click(object? sender, RoutedEventArgs e) { if (_vm.GameDir != null) Shell(_vm.GameDir); }
    private async void Reset_Click(object? sender, RoutedEventArgs e)
    {
        if (_vm.GameDir == null) return;
        if (await MessageDialog.Show(this, T("Reset all settings to their defaults?"), buttons: Buttons.YesNo) != Answer.Yes) return;
        try
        {
            // the whole file: also the settings that only it has
            if (Installer.Payload(Installer.IniName) is { } def) SafeFile.WriteBytes(Path.Combine(_vm.GameDir, Installer.IniName), def);
            _vm.ResetSettings();
            _vm.SaveAll();
            _vm.Status = T("Settings were reset.");
        }
        catch (Exception ex) { await FileError(T("Could not reset the settings"), ex); }
    }

    private async void Update_Click(object? sender, RoutedEventArgs e) => await CheckForUpdates(interactive: true);

    /// <summary>Install any stable version, newer or older.</summary>
    private async void Versions_Click(object? sender, RoutedEventArgs e)
    {
        if (_updating) { _vm.Status = T("An update check or download is already in progress."); return; }
        List<ReleaseInfo> all;
        try
        {
            _vm.Status = T("Loading the list of versions...");
            all = await Updater.AllAsync();
            _vm.Status = "";
        }
        catch (Exception ex) { _vm.Status = T("Could not load the list of versions."); await Error(T("Could not load the list of versions"), ex); return; }
        if (all.Count == 0) { await MessageDialog.Show(this, T("There are no other versions yet.")); return; }
        if (await new VersionsDialog(all, _vm.Version).ShowDialog<ReleaseInfo?>(this) is not { } pick) return;
        bool checks = _vm.CheckUpdates;
        if (Updater.SameVersion(pick)) { _vm.Status = F($"{pick.Tag} is already installed."); return; }
        if (!Updater.IsNewer(pick))
        {
            var ok = await MessageDialog.Show(this,
                F($"Install the older version {pick.Tag}?\n\nThis turns off automatic update checks, so you won't be asked to update every time you start the launcher. You can turn them back on at any time on the Updates tab."),
                T("Install an older version"), Buttons.OkCancel);
            if (ok != Answer.Ok) return;
            _vm.CheckUpdates = false;
        }
        if (_updating) return;
        _updating = true;
        try
        {
            _vm.SaveAll();
            _vm.Status = F($"Downloading {pick.Tag}...");
            await Updater.DownloadAndRestartAsync(pick, new Progress<double>(p => _vm.Status = F($"Downloading {pick.Tag}... {p:P0}")), Quit);
        }
        catch (Exception ex)
        {
            _vm.CheckUpdates = checks;       // still the newer version
            _vm.SaveAll();
            _vm.Status = T("Installation failed.");
            await Error(F($"Could not install {pick.Tag}"), ex);
        }
        finally { _updating = false; }
    }
    private static void Quit() => App.Desktop?.Shutdown();
    private void Project_Click(object? sender, RoutedEventArgs e) => Shell($"https://github.com/{Updater.Repository}");

    private bool _updating;   // one check or download at a time: they write the same file
    private async Task CheckForUpdates(bool interactive)
    {
        if (_updating) { if (interactive) _vm.Status = T("An update check or download is already in progress."); return; }
        _updating = true;
        string? installing = null;
        try
        {
            _vm.Status = T("Checking for updates...");
            var rel = await Updater.LatestAsync();
            if (rel == null || !Updater.IsNewer(rel))
            {
                _vm.Status = F($"SWGB Modern {_vm.Version} is up to date.");
                return;
            }
            if (!await new UpdateDialog(rel, _vm.Version).ShowDialog<bool>(this)) { _vm.Status = F($"Update {rel.Tag} is available."); return; }
            _vm.Status = T("Downloading update...");
            installing = rel.Tag;
            await Updater.DownloadAndRestartAsync(rel, new Progress<double>(p => _vm.Status = F($"Downloading update... {p:P0}")), Quit);
        }
        catch (Exception ex)
        {
            _vm.Status = installing != null ? T("Installation failed.") : T("Update check failed.");
            LauncherLog.Write($"update: {ex.Message}");
            if (installing != null) await Error(F($"Could not install {installing}"), ex);
            else if (interactive) await Error(T("Update check failed"), ex);
        }
        finally { _updating = false; }
    }

    /// <summary>Before launch: without the Indeo codec the intros need an H.264 copy, made once with FFmpeg.</summary>
    private async Task ConvertIntrosIfNeeded()
    {
        var game = _vm.ActiveDir;
        if (game == null || !_vm.PlayIntro || _vm.Generating || !Intros.NeedConversion(game)) return;
        if (!Intros.HaveFfmpeg)
        {
            if (!OperatingSystem.IsWindows()) { _vm.Status = T("The intro videos can't be played because FFmpeg isn't installed."); return; }
            var r = await MessageDialog.Show(this, T("The intro videos use an old codec that is no longer part of Windows.\n\n" +
                                          "Do you want to download FFmpeg (about 100 MB) and convert them now? The conversion takes a few seconds. " +
                                          "Click No to play without the intro videos."), buttons: Buttons.YesNo);
            if (r != Answer.Yes) return;
        }
        _vm.Generating = true;
        var log = new Progress<string>(t => _vm.Status = t);
        try
        {
            await Intros.EnsureFfmpegAsync(log);
            await Intros.ConvertAsync(game, log);
            _vm.Status = T("The intro videos were converted.");
        }
        catch (Exception ex) { _vm.Status = F($"Intro conversion failed: {ex.Message}"); }
        finally { _vm.Generating = false; }
    }

    private static void Shell(string target) => Process.Start(new ProcessStartInfo(target) { UseShellExecute = true });
    private async Task Error(string what, Exception ex)
    {
        LauncherLog.Write($"{English(what)}: {ex}");
        await MessageDialog.Show(this, $"{what}:\n{ex.Message}");
    }
}

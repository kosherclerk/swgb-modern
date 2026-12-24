using System.Diagnostics;
using System.IO;
using System.Windows;
using Microsoft.Win32;
using SWGBModern.Core;

namespace SWGBModern;

public partial class MainWindow : Window
{
    private readonly MainViewModel _vm = new();

    [System.Runtime.InteropServices.DllImport("dwmapi.dll")]
    private static extern int DwmSetWindowAttribute(IntPtr hwnd, int attr, ref int value, int size);

    public MainWindow()
    {
        InitializeComponent();
        WindowTexts.Translate(this);
        DataContext = _vm;
        SourceInitialized += (_, _) =>
        {
            int dark = 1; // DWMWA_USE_IMMERSIVE_DARK_MODE
            DwmSetWindowAttribute(new System.Windows.Interop.WindowInteropHelper(this).Handle, 20, ref dark, sizeof(int));
        };
        Loaded += async (_, _) =>
        {
            if (_again) return;
            if (Environment.GetCommandLineArgs().Contains("--updated"))
            {
                Updater.CleanupAfterUpdate();
                if (_vm.IsInstalled) TryInstall(silent: true);   // after Uninstall, only Play or Install puts it back
                _vm.Status = F($"Updated to {_vm.Version}.");
            }
            else
            {
                // let the window paint before the first-run question appears
                if (_vm.GameDir != null)
                    await Dispatcher.InvokeAsync(AskProfileIfFirstRun, System.Windows.Threading.DispatcherPriority.ContextIdle);
                if (_vm.CheckUpdates) await CheckForUpdates(interactive: false);
            }
        };
        Closing += (_, e) => { if (_vm.ModBusy) { e.Cancel = true; _vm.Status = T("A mod is still being copied. Wait for it to finish or cancel it on the Mods tab."); } };
        Closing += (_, _) => { if (!_replaced) try { _vm.SaveAll(closing: true); } catch { } };
    }

    /// <summary>All texts are made with the window, so another language needs a new one.</summary>
    private void Language_Changed(object sender, System.Windows.Controls.SelectionChangedEventArgs e)
    {
        if (e.RemovedItems.Count == 0 || !IsLoaded) return;      // the first choice, made by the program
        if (_vm.ModBusy || _updating || _starting || _vm.Generating) { _vm.Status = T("The new language is used the next time you start the launcher."); return; }
        try { _vm.SaveAll(closing: true); }
        catch (Exception ex) { FileError(T("Could not save settings"), ex); return; }
        _replaced = true;
        var next = new MainWindow { WindowStartupLocation = WindowStartupLocation.Manual, Left = Left, Top = Top, Width = Width, Height = Height, WindowState = WindowState, _again = true };
        Application.Current.MainWindow = next;
        next.Show();
        Close();
    }
    private bool _again, _replaced;       // made for another language; its settings are with the new window

    private CancellationTokenSource? _convCts;

    private void ProfileFaithful_Click(object sender, RoutedEventArgs e) { _vm.ApplyProfile("faithful"); _vm.Status = T("Faithful profile selected. Click Save or Play to apply it."); }
    private void ProfileEnhanced_Click(object sender, RoutedEventArgs e) { _vm.ApplyProfile("enhanced"); _vm.Status = T("Enhanced profile selected. Click Save or Play to apply it."); }

    /// <summary>First start: let the player choose between the original look and all enhancements.</summary>
    private void AskProfileIfFirstRun()
    {
        if (_vm.Prefs.Profile != null) return;
        var r = MessageBox.Show(this,
            T("How would you like to play?\n\n" +
            "Yes: Enhanced. Widescreen, 60 fps, sharp text and smooth fog of war.\n\n" +
            "No: Faithful. The original look with compatibility fixes only.\n\n" +
            "You can change this at any time on the Components tab."),
            T("Choose a profile"), MessageBoxButton.YesNo, MessageBoxImage.Question);
        _vm.ApplyProfile(r == MessageBoxResult.Yes ? "enhanced" : "faithful");
        try { _vm.SaveAll(); } catch { }
    }

    private void Save_Click(object sender, RoutedEventArgs e) { if (Save()) _vm.Status = T("Settings saved."); }
    private bool Save()
    {
        try { _vm.SaveAll(); return true; }
        catch (Exception ex) { FileError(T("Could not save settings"), ex); return false; }
    }

    /// <summary>Puts the mod's files where they are missing or out of date; repair: writes them again in any case.</summary>
    private bool TryInstall(bool silent, bool repair = false)
    {
        if (_vm.GameDir == null) { if (!silent) MessageBox.Show(this, T("Select the game folder first."), "SWGB Modern"); return false; }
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
        catch (Exception ex) { FileError(T("Installation failed"), ex); }
        return false;
    }

    /// <summary>The two usual reasons in plain words, anything else as it is.</summary>
    private void FileError(string what, Exception ex)
    {
        LauncherLog.Write($"{English(what)}: {ex}");
        bool running = ex is IOException && ex.HResult == unchecked((int)0x80070020) ||
                       ex is UnauthorizedAccessException && Process.GetProcesses().Any(p => p.ProcessName.StartsWith("battlegrounds", StringComparison.OrdinalIgnoreCase));
        if (running)
            MessageBox.Show(this, T("The game is still running. Close it and try again."), "SWGB Modern");
        else if (ex is UnauthorizedAccessException)
            MessageBox.Show(this, T("Windows blocked access to the game folder. If the game is in Program Files, run the launcher once as administrator or move the game to another folder."),
                            "SWGB Modern", MessageBoxButton.OK, MessageBoxImage.Warning);
        else Error(what, ex);
    }

    private void Install_Click(object sender, RoutedEventArgs e) => TryInstall(silent: false, repair: true);

    private void Uninstall_Click(object sender, RoutedEventArgs e)
    {
        if (_vm.GameDir == null) return;
        var r = MessageBox.Show(this,
            (_vm.Games.Any(g => g.Mod != null)
                ? T("This removes the mod from the game folder and restores any files it replaced. The game, your saved games and the versions on the Mods tab are not affected.")
                : T("This removes the mod from the game folder and restores any files it replaced. The game and your saved games are not affected.")) + "\n\n" +
            T("Do you also want to delete the mod's settings, logs, crash dumps and captures?\n\nYes: uninstall and delete them\nNo: uninstall, but keep them\nCancel: don't uninstall"),
            T("Uninstall SWGB Modern"), MessageBoxButton.YesNoCancel, MessageBoxImage.Question);
        if (r == MessageBoxResult.Cancel) return;
        try
        {
            if (r == MessageBoxResult.Yes) LauncherLog.MoveTo(LauncherLog.Home);     // its folder is deleted
            new Installer(_vm.GameDir).Uninstall(keepSettings: r == MessageBoxResult.No);
            if (r == MessageBoxResult.Yes) _vm.ResetSettings();
            _vm.Status = T("SWGB Modern was uninstalled. Clicking Play installs it again.");
        }
        catch (Exception ex) { FileError(T("Uninstall failed"), ex); }
        _vm.RefreshInstallState();
    }

    private void Browse_Click(object sender, RoutedEventArgs e)
    {
        var dlg = new OpenFolderDialog { Title = T("Select the Star Wars Galactic Battlegrounds folder") };
        if (dlg.ShowDialog(this) != true) return;
        var dir = GameLocator.Normalize(dlg.FolderName);
        if (dir == null) { MessageBox.Show(this, T("The game wasn't found in this folder. Select the folder that contains battlegrounds_x1.exe or Battlegrounds.exe."), "SWGB Modern"); return; }
        try { _vm.SwitchTo(System.IO.Path.TrimEndingDirectorySeparator(dir)); }
        catch (Exception ex) { FileError(T("Could not save settings"), ex); }
    }

    private void OpenFolder_Click(object sender, RoutedEventArgs e) { if (_vm.GameDir != null) Shell(_vm.GameDir); }
    private void Reset_Click(object sender, RoutedEventArgs e)
    {
        if (_vm.GameDir == null) return;
        if (MessageBox.Show(this, T("Reset all settings to their defaults?"), "SWGB Modern", MessageBoxButton.YesNo) != MessageBoxResult.Yes) return;
        try
        {
            // the whole file: also the settings that only it has
            if (Installer.Payload(Installer.IniName) is { } def) SafeFile.WriteBytes(Path.Combine(_vm.GameDir, Installer.IniName), def);
            _vm.ResetSettings();
            _vm.SaveAll();
            _vm.Status = T("Settings were reset.");
        }
        catch (Exception ex) { FileError(T("Could not reset the settings"), ex); }
    }

    private async void Update_Click(object sender, RoutedEventArgs e) => await CheckForUpdates(interactive: true);

    /// <summary>Install any stable version, newer or older.</summary>
    private async void Versions_Click(object sender, RoutedEventArgs e)
    {
        if (_updating) { _vm.Status = T("An update check or download is already in progress."); return; }
        List<ReleaseInfo> all;
        try
        {
            _vm.Status = T("Loading the list of versions...");
            all = await Updater.AllAsync();
            _vm.Status = "";
        }
        catch (Exception ex) { _vm.Status = T("Could not load the list of versions."); Error(T("Could not load the list of versions"), ex); return; }
        if (all.Count == 0) { MessageBox.Show(this, T("There are no other versions yet."), "SWGB Modern"); return; }

        var list = new System.Windows.Controls.ListBox { Height = 230, Margin = new Thickness(0, 8, 0, 8) };
        foreach (var r in all)
        {
            string label = $"{r.Tag}   {(r.Published == default ? "" : r.Published.ToLocalTime().ToString("yyyy-MM-dd"))}" +
                           (Updater.SameVersion(r) ? T("   (installed)") : Updater.IsNewer(r) ? T("   (newer)") : "");
            list.Items.Add(new System.Windows.Controls.ListBoxItem { Content = label, Tag = r });
        }
        list.SelectedIndex = 0;
        var field = new System.Windows.Media.SolidColorBrush(System.Windows.Media.Color.FromRgb(0x16, 0x1B, 0x24));
        list.Background = field; list.Foreground = Foreground;
        // Release notes as plain text (a read-only TextBox draws its text greyed out).
        var notesText = new System.Windows.Controls.TextBlock
        {
            TextWrapping = TextWrapping.Wrap, Margin = new Thickness(10, 8, 10, 8),
            Foreground = (System.Windows.Media.Brush)FindResource("Text"),
        };
        var notes = new System.Windows.Controls.Border
        {
            Height = 220, Background = field, BorderThickness = new Thickness(1),
            BorderBrush = (System.Windows.Media.Brush)FindResource("Line"),
            Child = new System.Windows.Controls.ScrollViewer
            {
                VerticalScrollBarVisibility = System.Windows.Controls.ScrollBarVisibility.Auto, Content = notesText,
            },
        };
        static string Plain(string md) => System.Text.RegularExpressions.Regex.Replace(
            md.Replace("\r", "").Replace("**", "").Replace("`", ""), @"(?m)^#+\s*", "").Trim();
        void ShowNotes(ReleaseInfo? r)
        {
            notesText.Text = r == null ? "" : Plain(r.Notes);
            ((System.Windows.Controls.ScrollViewer)notes.Child).ScrollToTop();
        }
        list.SelectionChanged += (_, _) => ShowNotes((list.SelectedItem as System.Windows.Controls.ListBoxItem)?.Tag as ReleaseInfo);
        ShowNotes(all[0]);
        var install = new System.Windows.Controls.Button { Content = T("Install selected version"), IsDefault = true, Margin = new Thickness(0, 0, 8, 0) };
        var cancel = new System.Windows.Controls.Button { Content = T("Cancel"), IsCancel = true };
        var buttons = new System.Windows.Controls.StackPanel { Orientation = System.Windows.Controls.Orientation.Horizontal, HorizontalAlignment = HorizontalAlignment.Right };
        buttons.Children.Add(install); buttons.Children.Add(cancel);
        var panel = new System.Windows.Controls.StackPanel { Margin = new Thickness(16) };
        panel.Children.Add(new System.Windows.Controls.TextBlock
        {
            TextWrapping = TextWrapping.Wrap,
            Text = F($"You have {_vm.Version}. Select the version you want to install. The launcher will restart, and your settings will be kept."),
        });
        panel.Children.Add(list);
        panel.Children.Add(notes);
        panel.Children.Add(new System.Windows.Controls.Border { Height = 10 });
        panel.Children.Add(buttons);
        var dlg = new Window
        {
            Title = T("Choose a version"), Owner = this, Content = panel, Width = 560, SizeToContent = SizeToContent.Height,
            WindowStartupLocation = WindowStartupLocation.CenterOwner, ResizeMode = ResizeMode.NoResize,
            Background = Background, Foreground = Foreground,
        };
        ReleaseInfo? pick = null;
        install.Click += (_, _) => { pick = (list.SelectedItem as System.Windows.Controls.ListBoxItem)?.Tag as ReleaseInfo; dlg.DialogResult = pick != null; };
        if (dlg.ShowDialog() != true || pick == null) return;
        if (Updater.SameVersion(pick)) { _vm.Status = F($"{pick.Tag} is already installed."); return; }
        if (!Updater.IsNewer(pick))
        {
            var ok = MessageBox.Show(this,
                F($"Install the older version {pick.Tag}?\n\nThis turns off automatic update checks, so you won't be asked to update every time you start the launcher. You can turn them back on at any time on the Updates tab."),
                T("Install an older version"), MessageBoxButton.OKCancel, MessageBoxImage.Question);
            if (ok != MessageBoxResult.OK) return;
            _vm.CheckUpdates = false;
        }
        if (_updating) return;
        _updating = true;
        try
        {
            _vm.SaveAll();
            _vm.Status = F($"Downloading {pick.Tag}...");
            await Updater.DownloadAndRestartAsync(pick, new Progress<double>(p => _vm.Status = F($"Downloading {pick.Tag}... {p:P0}")));
        }
        catch (Exception ex) { _vm.Status = T("Installation failed."); Error(F($"Could not install {pick.Tag}"), ex); }
        finally { _updating = false; }
    }
    private void Project_Click(object sender, RoutedEventArgs e) => Shell($"https://github.com/{Updater.Repository}");

    private bool _updating;   // one check or download at a time: they write the same file
    private async Task CheckForUpdates(bool interactive)
    {
        if (_updating) { if (interactive) _vm.Status = T("An update check or download is already in progress."); return; }
        _updating = true;
        try
        {
            _vm.Status = T("Checking for updates...");
            var rel = await Updater.LatestAsync();
            if (rel == null || !Updater.IsNewer(rel))
            {
                _vm.Status = F($"SWGB Modern {_vm.Version} is up to date.");
                return;
            }
            var r = MessageBox.Show(this, F($"SWGB Modern {rel.Tag} is available (you have {_vm.Version}).\n\n{Trim(rel.Notes)}\n\nUpdate now?"),
                                    T("Update available"), MessageBoxButton.YesNo, MessageBoxImage.Information);
            if (r != MessageBoxResult.Yes) { _vm.Status = F($"Update {rel.Tag} is available."); return; }
            _vm.Status = T("Downloading update...");
            await Updater.DownloadAndRestartAsync(rel, new Progress<double>(p => _vm.Status = F($"Downloading update... {p:P0}")));
        }
        catch (Exception ex)
        {
            _vm.Status = T("Update check failed.");
            LauncherLog.Write($"update: {ex.Message}");
            if (interactive) Error(T("Update check failed"), ex);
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
            var r = MessageBox.Show(this, T("The intro videos use an old codec that is no longer part of Windows.\n\n" +
                                          "Do you want to download FFmpeg (about 100 MB) and convert them now? The conversion takes a few seconds. " +
                                          "Click No to play without the intro videos."), "SWGB Modern", MessageBoxButton.YesNo, MessageBoxImage.Question);
            if (r != MessageBoxResult.Yes) return;
        }
        _vm.Generating = true;
        _convCts = new CancellationTokenSource();
        var log = new Progress<string>(t => _vm.Status = t);
        try
        {
            await Intros.EnsureFfmpegAsync(log, _convCts.Token);
            await Intros.ConvertAsync(game, log, _convCts.Token);
            _vm.Status = T("The intro videos were converted.");
        }
        catch (OperationCanceledException) { _vm.Status = "Cancelled."; }
        catch (Exception ex) { _vm.Status = F($"Intro conversion failed: {ex.Message}"); }
        finally { _vm.Generating = false; }
    }

    private static string Trim(string s) => s.Length > 600 ? s[..600] + "..." : s;
    private static void Shell(string target) => Process.Start(new ProcessStartInfo(target) { UseShellExecute = true });
    private void Error(string what, Exception ex)
    {
        LauncherLog.Write($"{English(what)}: {ex}");
        MessageBox.Show(this, $"{what}:\n{ex.Message}", "SWGB Modern", MessageBoxButton.OK, MessageBoxImage.Error);
    }
}

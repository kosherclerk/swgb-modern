using System.ComponentModel;
using System.Diagnostics;
using System.IO;
using Avalonia.Controls;
using Avalonia.Input.Platform;
using Avalonia.Interactivity;
using SWGBModern.Core;

namespace SWGBModern;

// Starting the game. The launcher only closes or minimizes once the game's window is there.
public partial class MainWindow
{
    [System.Runtime.InteropServices.DllImport("user32.dll")] private static extern bool AllowSetForegroundWindow(int processId);
    [System.Runtime.InteropServices.DllImport("user32.dll")] private static extern bool SetForegroundWindow(IntPtr window);

    private bool _starting;
    private async void Play_Click(object? sender, RoutedEventArgs e)
    {
        if (_starting) return;   // clicked again while the intros are converted or the game's window is not there yet
        _starting = true;
        PlayButton.IsEnabled = false;
        try { await Play(); }
        catch (Exception ex) { _vm.Status = T("Could not start the game."); await Error(T("Could not start the game"), ex); }
        finally { _starting = false; PlayButton.IsEnabled = true; }
    }

    private async Task Play()
    {
        if (_vm.ModBusy) { _vm.Status = T("Wait until the mod has been copied."); return; }
        if (_vm.SelectedGame is not { } selected) { await Show(T("No game was found. Select the game folder.")); return; }
        LauncherLog.Write($"play: {selected.Name}, {selected.ExePath}");
        if (!await NotRunning(selected) || !await DirectPlayReady() || !await WineReady(selected)) return;
        if (!await CheckEf(starting: true) || !await TryInstall(silent: true)) return;
        await ConvertIntrosIfNeeded();
        if (Installer.IsSteam(selected.ExePath) && !await SteamReady()) return;
        _vm.Status = F($"Starting {selected.Name}...");
        bool fourGb = _vm.LargeAddressAware;
        using var game = await GameStart.StartWithFallback(selected.ExePath, fourGb);
        try { if (OperatingSystem.IsWindows()) AllowSetForegroundWindow(game.Id); } catch (InvalidOperationException) { }
        if (!await WindowIsThere(game, selected)) return;
        _vm.Status = F($"Started {selected.Name}.");
        if (_vm.CloseOnPlay) Close();   // settings are saved on closing
        else WindowState = WindowState.Minimized;
    }

    /// <summary>Hands the focus to the game's window once it is there. Before that it would go to whatever is behind the launcher.</summary>
    private async Task<bool> WindowIsThere(Process game, GameExecutable selected)
    {
        var t = Stopwatch.StartNew();
        // Expanding Fronts makes its picture files at the first start, which takes a while
        var patience = TimeSpan.FromSeconds(selected.Variant == GameVariant.ExpandingFronts ? 90 : 25);
        for (; ; patience = TimeSpan.FromSeconds(60))
        {
            var r = await GameProcess.WaitForWindow(game, selected.ExePath, patience);
            LauncherLog.Write($"after {t.Elapsed.TotalSeconds:0.0} s: {(r == StartResult.Window ? "the window is there" : r == StartResult.Ended ? $"the game ended, code {game.ExitCode:x8}" : "no window yet")}");
            if (r == StartResult.Window) { if (OperatingSystem.IsWindows()) SetForegroundWindow(game.MainWindowHandle); return true; }
            if (r == StartResult.Ended)
            {
                _vm.Status = F($"{selected.Name} closed before its window opened.");
                await Show(F($"{selected.Name} closed before its window opened (code {game.ExitCode:x8}).\n\nTo report this, click Open logs folder on the Updates tab."));
                return false;
            }
            _vm.Status = F($"{selected.Name} hasn't opened its window yet.");
            await SaveReport(game, selected);
            if (GameProcess.Ended(game, selected.ExePath)) continue;
            if (await Ask(F($"{selected.Name} is running but hasn't opened its window after {t.Elapsed.TotalSeconds:0} seconds. It may be stuck. Details were saved to the launcher log.\n\nDo you want to end it? Click No to keep waiting."), Buttons.YesNo) != Answer.Yes) continue;
            await GameProcess.End(game, selected.ExePath);
            _vm.Status = F($"{selected.Name} was ended.");
            return false;
        }
    }

    /// <summary>The game allows one copy of itself, but a stuck one has no window and would stay in the background unseen.</summary>
    private async Task<bool> NotRunning(GameExecutable selected)
    {
        using var game = GameProcess.Running(selected.ExePath);
        if (game == null) return true;
        bool window = GameProcess.HasWindow(game, selected.ExePath) ?? true;
        LauncherLog.Write($"already running, process {game.Id}, window: {window}");
        if (window)
        {
            if (OperatingSystem.IsWindows()) { AllowSetForegroundWindow(game.Id); SetForegroundWindow(game.MainWindowHandle); }
            _vm.Status = F($"{selected.Name} is already running.");
            return false;
        }
        await SaveReport(game, selected);
        if (await Ask(F($"{selected.Name} is already running in the background without a window. It is probably stuck.\n\nDo you want to end it and start the game again?"), Buttons.YesNo) != Answer.Yes) return false;
        await GameProcess.End(game, selected.ExePath);
        return true;
    }

    private async Task SaveReport(Process game, GameExecutable selected)
    {
        bool dump = _vm.CrashDumps;
        var text = await Task.Run(() =>
        {
            var s = GameProcess.Report(game);
            if (dump && GameProcess.Dump(game, LogFolder.Of(_vm.GameDir ?? selected.Dir)) is { } file) s += "\ndump: " + file;
            try
            {
                var log = Path.Combine(LogFolder.Of(_vm.GameDir ?? selected.Dir), "SWGBModern.log");
                if (File.Exists(log) && File.GetLastWriteTime(log) >= game.StartTime.AddSeconds(-1))
                {
                    using var r = new StreamReader(new FileStream(log, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete));
                    s += "\nend of the game log:\n" + string.Join("\n", r.ReadToEnd().Split('\n').TakeLast(30));
                }
                else s += "\nno game log from this start";
            }
            catch (Exception e) when (e is IOException or UnauthorizedAccessException or InvalidOperationException or Win32Exception) { }
            return s;
        });
        LauncherLog.Write(text);
    }

    /// <summary>Starts Steam if it is not running, and waits until the player is signed in.</summary>
    private async Task<bool> SteamReady()
    {
        if (Steam.Ready()) return true;
        if (!OperatingSystem.IsWindows())
        {
            var option = $"\"{Environment.ProcessPath}\" %command%";
            bool copied = false;
            try { await Clipboard!.SetTextAsync(option); copied = true; } catch (Exception ex) { LauncherLog.Write("clipboard: " + ex.Message); }
            await Show(F($"This is the Steam version of the game. On Linux, Steam has to start it. Right-click the game in Steam, choose Properties and enter this under Launch Options:\n\n{option}\n\nThen click Play in Steam. The launcher opens, and you can start the game from here.") + (copied ? "\n\n" + T("The line has been copied, so you can paste it there.") : ""));
            return false;
        }
        if (!Steam.Start()) { await Show(T("This is the Steam version of the game. It needs Steam, but Steam isn't installed on this PC.")); return false; }
        LauncherLog.Write("started Steam");
        _vm.Status = T("Waiting for Steam. Sign in if it asks you to.");
        for (var t = Stopwatch.StartNew(); t.Elapsed < TimeSpan.FromMinutes(2); await Task.Delay(500))
            if (Steam.Ready()) { await Task.Delay(2000); return true; }      // it is not quite ready at once
        _vm.Status = T("Steam isn't ready.");
        await Show(T("This is the Steam version of the game. Sign in to Steam, then click Play again."));
        return false;
    }

    /// <summary>Linux: there is a Wine, and its folder for the game is made.</summary>
    private async Task<bool> WineReady(GameExecutable selected)
    {
        if (OperatingSystem.IsWindows() || Steam.Command != null || Installer.IsSteam(selected.ExePath)) return true;
        // DirectPlay is only for multiplayer: offered once, later with the buttons on the Play and Fixes tabs
        bool works = false;
        if (!LinuxSetup.NeedsWine)
        {
            if (!Wine.PrefixMade) _vm.Status = T("Setting up Wine for the game. This is only needed once...");
            works = await Task.Run(() => LinuxSetup.Works());
        }
        if (!works || (!_vm.Prefs.LinuxAsked && LinuxSetup.NeedsDirectPlay))
        {
            var dlg = new LinuxDialog(starting: true);
            await dlg.ShowDialog(this);
            _vm.LinuxChanged();
            if (!dlg.Ready) { _vm.Status = LinuxSetup.NeedsWine ? T("Wine wasn't found.") : ""; return false; }
            _vm.Prefs.LinuxAsked = true;
        }
        return true;
    }

    /// <summary>
    /// Every version of the game loads DirectPlay. When it is missing, Windows offers to
    /// install it while the game is starting; so it is installed before.
    /// </summary>
    private async Task<bool> DirectPlayReady()
    {
        if (SystemInfo.DirectPlayInstalled()) return true;
        var r = await Ask(T("The game uses DirectPlay, a part of Windows that isn't installed on this PC. Without it, the game may not start.\n\n" +
                    "Install DirectPlay now? Windows will ask for administrator rights, and the game starts afterwards.\n\n" +
                    "Yes: install it, then play\nNo: start the game anyway\nCancel: don't play now"), Buttons.YesNoCancel);
        if (r == Answer.Cancel) return false;
        if (r == Answer.No) return true;
        return await InstallDirectPlay();
    }

    private bool _installingDirectPlay;
    private async Task<bool> InstallDirectPlay()
    {
        if (_installingDirectPlay) return false;
        _installingDirectPlay = true;
        try
        {
            _vm.Status = T("Installing DirectPlay. This can take a few minutes...");
            using var p = Process.Start(new ProcessStartInfo(Path.Combine(Environment.SystemDirectory, "dism.exe"), "/online /enable-feature /featurename:DirectPlay /all /norestart")
            {
                UseShellExecute = true, Verb = "runas", WindowStyle = ProcessWindowStyle.Normal,
            });
            if (p == null) { _vm.Status = T("DirectPlay could not be installed."); return false; }
            await p.WaitForExitAsync();
            LauncherLog.Write($"DirectPlay: dism ended with code {p.ExitCode}, installed: {SystemInfo.DirectPlayInstalled()}");
            _vm.DirectPlayChanged();
            if (p.ExitCode == 3010)      // done, but only after a restart
            {
                _vm.Status = T("Restart your PC to finish installing DirectPlay.");
                await Show(T("DirectPlay was installed. Restart your PC before you play."));
                return false;
            }
            bool ok = SystemInfo.DirectPlayInstalled();
            _vm.Status = ok ? T("DirectPlay was installed.") : T("DirectPlay could not be installed.");
            if (!ok) await Show(F($"DirectPlay could not be installed (code {p.ExitCode}). You can also turn it on in Windows: search for \"Turn Windows features on or off\" and select Legacy Components > DirectPlay."));
            return ok;
        }
        catch (Win32Exception) { _vm.Status = T("DirectPlay was not installed."); return false; }   // the question about administrator rights was declined
        finally { _installingDirectPlay = false; }
    }

    private async void DirectPlay_Click(object? sender, RoutedEventArgs e) => await InstallDirectPlay();

    private void OpenLogs_Click(object? sender, RoutedEventArgs e)
    {
        var d = _vm.GameDir != null ? LogFolder.Of(_vm.GameDir) : LauncherLog.Folder;
        if (!Directory.Exists(d)) d = LauncherLog.Folder;
        Directory.CreateDirectory(d);
        Shell(d);
    }

    private async Task Show(string text) { LauncherLog.Write("message: " + English(text)); await MessageDialog.Show(this, text); }
    private async Task<Answer> Ask(string text, Buttons buttons)
    {
        var r = await MessageDialog.Show(this, text, buttons: buttons);
        LauncherLog.Write($"question: {English(text)}\nanswer: {r}");
        return r;
    }
}

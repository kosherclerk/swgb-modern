using System.ComponentModel;
using System.Diagnostics;
using System.IO;
using System.Windows;
using SWGBModern.Core;

namespace SWGBModern;

// Starting the game. The launcher only closes or minimizes once the game's window is there.
public partial class MainWindow
{
    [System.Runtime.InteropServices.DllImport("user32.dll")] private static extern bool AllowSetForegroundWindow(int processId);
    [System.Runtime.InteropServices.DllImport("user32.dll")] private static extern bool SetForegroundWindow(IntPtr window);

    private bool _starting;
    private async void Play_Click(object sender, RoutedEventArgs e)
    {
        if (_starting) return;   // clicked again while the intros are converted or the game's window is not there yet
        _starting = true;
        PlayButton.IsEnabled = false;
        try { await Play(); }
        catch (Exception ex) { _vm.Status = "Could not start the game."; Error("Could not start the game", ex); }
        finally { _starting = false; PlayButton.IsEnabled = true; }
    }

    private async Task Play()
    {
        if (_vm.ModBusy) { _vm.Status = "Wait until the mod has been copied."; return; }
        if (_vm.SelectedGame is not { } selected) { Show("No game was found. Select the game folder."); return; }
        LauncherLog.Write($"play: {selected.Name}, {selected.ExePath}");
        if (!await NotRunning(selected) || !await DirectPlayReady()) return;
        if (!CheckEf(starting: true) || !TryInstall(silent: true)) return;
        await ConvertIntrosIfNeeded();
        bool steam = Installer.IsSteam(selected.ExePath);
        if (steam && !await SteamReady()) return;
        var installer = new Installer(selected.Dir);
        string exe = installer.Program(selected.ExePath, _vm.LargeAddressAware);
        LauncherLog.Write(await Task.Run(() => GameProcess.Facts(exe)));
        _vm.Status = $"Starting {selected.Name}...";
        Process? Start(string program)
        {
            var start = new ProcessStartInfo(program)
            {
                WorkingDirectory = selected.Dir,
                UseShellExecute = false,
                // The game's own intro player does not work on modern Windows;
                // the mod plays the intros itself ([Video] PlayIntro).
                Arguments = "NOSTARTUP",
            };
            if (steam) Steam.Name(start);
            return Process.Start(start);
        }
        Process? started;
        try { started = Start(exe); }
        catch (Win32Exception e) when (e.NativeErrorCode == 740 && exe == selected.ExePath)     // ERROR_ELEVATION_REQUIRED
        {
            // the setup of the Steam version does this to every copy of the game on the PC
            LauncherLog.Write("Windows wants administrator rights for the original program: starting a copy");
            started = Start(installer.Program(selected.ExePath, false, otherName: true));
        }
        using var game = started ?? throw new InvalidOperationException("Windows did not start the program.");
        LauncherLog.Write($"started, process {game.Id}");
        try { AllowSetForegroundWindow(game.Id); } catch (InvalidOperationException) { }
        if (!await WindowIsThere(game, selected)) return;
        _vm.Status = $"Started {selected.Name}.";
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
            var r = await GameProcess.WaitForWindow(game, patience);
            LauncherLog.Write($"after {t.Elapsed.TotalSeconds:0.0} s: {(r == StartResult.Window ? "the window is there" : r == StartResult.Ended ? $"the game ended, code {game.ExitCode:x8}" : "no window yet")}");
            if (r == StartResult.Window) { SetForegroundWindow(game.MainWindowHandle); return true; }
            if (r == StartResult.Ended)
            {
                _vm.Status = $"{selected.Name} closed before its window opened.";
                Show($"{selected.Name} closed before its window opened (code {game.ExitCode:x8}).\n\nTo report this, click Open logs folder on the Updates tab.");
                return false;
            }
            _vm.Status = $"{selected.Name} hasn't opened its window yet.";
            await SaveReport(game, selected);
            if (game.HasExited) continue;
            if (Ask($"{selected.Name} is running but hasn't opened its window after {t.Elapsed.TotalSeconds:0} seconds. It may be stuck. Details were saved to the launcher log.\n\n" +
                    "Do you want to end it? Click No to keep waiting.", MessageBoxButton.YesNo) != MessageBoxResult.Yes) continue;
            await End(game);
            _vm.Status = $"{selected.Name} was ended.";
            return false;
        }
    }

    /// <summary>The game allows one copy of itself, but a stuck one has no window and would stay in the background unseen.</summary>
    private async Task<bool> NotRunning(GameExecutable selected)
    {
        using var game = GameProcess.Running(selected.ExePath);
        if (game == null) return true;
        LauncherLog.Write($"already running, process {game.Id}, window: {game.MainWindowHandle != IntPtr.Zero}");
        if (game.MainWindowHandle != IntPtr.Zero)
        {
            AllowSetForegroundWindow(game.Id); SetForegroundWindow(game.MainWindowHandle);
            _vm.Status = $"{selected.Name} is already running.";
            return false;
        }
        await SaveReport(game, selected);
        if (Ask($"{selected.Name} is already running in the background without a window. It is probably stuck.\n\nDo you want to end it and start the game again?", MessageBoxButton.YesNo) != MessageBoxResult.Yes) return false;
        await End(game);
        return true;
    }

    private static async Task End(Process game)
    {
        LauncherLog.Write($"ending process {game.Id}");
        try { game.Kill(); await game.WaitForExitAsync(new CancellationTokenSource(5000).Token); }
        catch (Exception e) when (e is InvalidOperationException or OperationCanceledException) { }   // ended by itself, or takes longer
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
        if (!Steam.Start()) { Show("This is the Steam version of the game. It needs Steam, but Steam isn't installed on this PC."); return false; }
        LauncherLog.Write("started Steam");
        _vm.Status = "Waiting for Steam. Sign in if it asks you to.";
        for (var t = Stopwatch.StartNew(); t.Elapsed < TimeSpan.FromMinutes(2); await Task.Delay(500))
            if (Steam.Ready()) { await Task.Delay(2000); return true; }      // it is not quite ready at once
        _vm.Status = "Steam isn't ready.";
        Show("This is the Steam version of the game. Sign in to Steam, then click Play again.");
        return false;
    }

    /// <summary>
    /// Every version of the game loads DirectPlay. When it is missing, Windows offers to
    /// install it while the game is starting; so it is installed before.
    /// </summary>
    private async Task<bool> DirectPlayReady()
    {
        if (SystemInfo.DirectPlayInstalled()) return true;
        var r = Ask("The game uses DirectPlay, a part of Windows that isn't installed on this PC. Without it, the game may not start.\n\n" +
                    "Install DirectPlay now? Windows will ask for administrator rights, and the game starts afterwards.\n\n" +
                    "Yes: install it, then play\nNo: start the game anyway\nCancel: don't play now", MessageBoxButton.YesNoCancel);
        if (r == MessageBoxResult.Cancel) return false;
        if (r == MessageBoxResult.No) return true;
        return await InstallDirectPlay();
    }

    private bool _installingDirectPlay;
    private async Task<bool> InstallDirectPlay()
    {
        if (_installingDirectPlay) return false;
        _installingDirectPlay = true;
        try
        {
            _vm.Status = "Installing DirectPlay. This can take a few minutes...";
            using var p = Process.Start(new ProcessStartInfo(Path.Combine(Environment.SystemDirectory, "dism.exe"), "/online /enable-feature /featurename:DirectPlay /all /norestart")
            {
                UseShellExecute = true, Verb = "runas", WindowStyle = ProcessWindowStyle.Normal,
            });
            if (p == null) { _vm.Status = "DirectPlay could not be installed."; return false; }
            await p.WaitForExitAsync();
            LauncherLog.Write($"DirectPlay: dism ended with code {p.ExitCode}, installed: {SystemInfo.DirectPlayInstalled()}");
            _vm.DirectPlayChanged();
            if (p.ExitCode == 3010)      // done, but only after a restart
            {
                _vm.Status = "Restart your PC to finish installing DirectPlay.";
                Show("DirectPlay was installed. Restart your PC before you play.");
                return false;
            }
            bool ok = SystemInfo.DirectPlayInstalled();
            _vm.Status = ok ? "DirectPlay was installed." : "DirectPlay could not be installed.";
            if (!ok) Show($"DirectPlay could not be installed (code {p.ExitCode}). You can also turn it on in Windows: search for \"Turn Windows features on or off\" and select Legacy Components > DirectPlay.");
            return ok;
        }
        catch (Win32Exception) { _vm.Status = "DirectPlay was not installed."; return false; }   // the question about administrator rights was declined
        finally { _installingDirectPlay = false; }
    }

    private async void DirectPlay_Click(object sender, RoutedEventArgs e) => await InstallDirectPlay();

    private void OpenLogs_Click(object sender, RoutedEventArgs e)
    {
        var d = _vm.GameDir != null ? LogFolder.Of(_vm.GameDir) : LauncherLog.Folder;
        if (!Directory.Exists(d)) d = LauncherLog.Folder;
        Directory.CreateDirectory(d);
        Shell(d);
    }

    private void Show(string text) { LauncherLog.Write("message: " + text); MessageBox.Show(this, text, "SWGB Modern"); }
    private MessageBoxResult Ask(string text, MessageBoxButton buttons)
    {
        var r = MessageBox.Show(this, text, "SWGB Modern", buttons, MessageBoxImage.Question);
        LauncherLog.Write($"question: {text}\nanswer: {r}");
        return r;
    }
}

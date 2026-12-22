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
        DataContext = _vm;
        SourceInitialized += (_, _) =>
        {
            int dark = 1; // DWMWA_USE_IMMERSIVE_DARK_MODE
            DwmSetWindowAttribute(new System.Windows.Interop.WindowInteropHelper(this).Handle, 20, ref dark, sizeof(int));
        };
        Loaded += async (_, _) =>
        {
            if (Environment.GetCommandLineArgs().Contains("--updated"))
            {
                Updater.CleanupAfterUpdate();
                TryInstall(silent: true);
                _vm.Status = $"Updated to {_vm.Version}.";
            }
            else
            {
                // let the window paint before the first-run question appears
                if (_vm.GameDir != null)
                    await Dispatcher.InvokeAsync(AskProfileIfFirstRun, System.Windows.Threading.DispatcherPriority.ContextIdle);
                if (_vm.CheckUpdates) await CheckForUpdates(interactive: false);
            }
        };
        Closing += (_, e) => { if (_vm.ModBusy) { e.Cancel = true; _vm.Status = "A mod is being copied: wait, or press Cancel on the Mods tab."; } };
        Closing += (_, _) => { try { _vm.SaveAll(); } catch { } };
    }

    private CancellationTokenSource? _convCts;

    private void ProfileFaithful_Click(object sender, RoutedEventArgs e) { _vm.ApplyProfile("faithful"); _vm.Status = "Faithful profile selected - press Save or Play."; }
    private void ProfileEnhanced_Click(object sender, RoutedEventArgs e) { _vm.ApplyProfile("enhanced"); _vm.Status = "Enhanced profile selected - press Save or Play."; }

    /// <summary>First start: let the player choose between the original look and all enhancements.</summary>
    private void AskProfileIfFirstRun()
    {
        if (_vm.Prefs.Profile != null) return;
        var r = MessageBox.Show(this,
            "How would you like to play?\n\n" +
            "YES - Enhanced: widescreen, smooth 60 fps rendering and the Sharp upscaling filter.\n\n" +
            "NO - Faithful: the original look (4:3, 20 fps redraw, plain pixels). Only compatibility fixes " +
            "(modern renderer, audio, crash and CPU fixes) are applied.\n\nYou can change every option later on the Components tab.",
            "SWGB Modern - choose a profile", MessageBoxButton.YesNo, MessageBoxImage.Question);
        _vm.ApplyProfile(r == MessageBoxResult.Yes ? "enhanced" : "faithful");
        try { _vm.SaveAll(); } catch { }
    }

    private void Save_Click(object sender, RoutedEventArgs e)
    {
        try { _vm.SaveAll(); _vm.Status = "Settings saved."; }
        catch (Exception ex) { Error("Could not save settings", ex); }
    }

    private bool TryInstall(bool silent)
    {
        if (_vm.GameDir == null) { if (!silent) MessageBox.Show(this, "Choose the game folder first.", "SWGB Modern"); return false; }
        try
        {
            var inst = new Installer(_vm.GameDir);
            if (inst.State() != InstallState.Installed) inst.Install();
            _vm.SaveAll();
            if (_vm.SelectedGame?.Mod is { } mod)
            {
                var own = new Installer(mod.Dir);
                if (own.State() != InstallState.Installed) own.Install();
                _vm.CopySettingsTo(mod.Dir);
            }
            _vm.RefreshInstallState();
            if (!silent) _vm.Status = "Mod installed.";
            return true;
        }
        catch (UnauthorizedAccessException)
        {
            MessageBox.Show(this, "Windows denied writing to the game folder. If the game is in Program Files, run the launcher as administrator once, or move the game to a folder you own.",
                            "SWGB Modern", MessageBoxButton.OK, MessageBoxImage.Warning);
        }
        catch (IOException ex) when (ex.HResult == unchecked((int)0x80070020))
        {
            MessageBox.Show(this, "The game is running. Close it and try again.", "SWGB Modern");
        }
        catch (Exception ex) { Error("Installation failed", ex); }
        return false;
    }

    private void Install_Click(object sender, RoutedEventArgs e)
    {
        if (_vm.GameDir == null) { TryInstall(false); return; }
        try { new Installer(_vm.GameDir).Install(); _vm.SaveAll(); _vm.RefreshInstallState(); _vm.Status = "Mod installed / repaired."; }
        catch (Exception ex) { Error("Installation failed", ex); }
    }

    private void Uninstall_Click(object sender, RoutedEventArgs e)
    {
        if (_vm.GameDir == null) return;
        var r = MessageBox.Show(this,
            "Remove SWGB Modern from this game?\n\nThe mod's DLLs and generated files are removed and any files it replaced are restored. " +
            "Choose 'Yes' to also delete your SWGB Modern settings, 'No' to keep them.",
            "Uninstall SWGB Modern", MessageBoxButton.YesNoCancel, MessageBoxImage.Question);
        if (r == MessageBoxResult.Cancel) return;
        try
        {
            new Installer(_vm.GameDir).Uninstall(keepSettings: r == MessageBoxResult.No);
            _vm.RefreshInstallState();
            _vm.Status = "SWGB Modern was removed. The game is back to its original state.";
        }
        catch (Exception ex) { Error("Uninstall failed", ex); }
    }

    private bool _starting;
    private async void Play_Click(object sender, RoutedEventArgs e)
    {
        if (_starting) return;   // clicked again while the intros are converted or the game's window is not there yet
        _starting = true;
        try { await Play(); }
        finally { _starting = false; }
    }

    private async Task Play()
    {
        if (_vm.ModBusy) { _vm.Status = "Wait until the mod is copied."; return; }
        if (_vm.SelectedGame == null) { MessageBox.Show(this, "No game executable found. Choose the game folder.", "SWGB Modern"); return; }
        if (!CheckEf(starting: true) || !TryInstall(silent: true)) return;
        await ConvertIntrosIfNeeded();
        try
        {
            string exe = _vm.SelectedGame.ExePath;
            if (_vm.LargeAddressAware) exe = new Installer(_vm.SelectedGame.Dir).LargeAddressAwareCopy(exe);
            var psi = new ProcessStartInfo(exe)
            {
                WorkingDirectory = Path.GetDirectoryName(exe)!,
                UseShellExecute = false,
                // The game's own intro player does not work on modern Windows;
                // the mod plays the intros itself ([Video] PlayIntro).
                Arguments = "NOSTARTUP",
            };
            var game = Process.Start(psi);
            if (game != null) await GiveFocus(game);
            _vm.Status = $"Started {_vm.SelectedGame.Name}.";
            if (_vm.CloseOnPlay) Close();   // settings are saved on closing
            else WindowState = WindowState.Minimized;
        }
        catch (Exception ex) { Error("Could not start the game", ex); }
    }

    [System.Runtime.InteropServices.DllImport("user32.dll")] private static extern bool AllowSetForegroundWindow(int processId);
    [System.Runtime.InteropServices.DllImport("user32.dll")] private static extern bool SetForegroundWindow(IntPtr window);

    /// <summary>
    /// Hands the focus to the game's window. Closing or minimising the launcher
    /// before that window is there would give it to whatever is behind.
    /// </summary>
    private static async Task GiveFocus(Process game)
    {
        try
        {
            AllowSetForegroundWindow(game.Id);
            for (int i = 0; i < 100 && !game.HasExited; i++)   // up to 10 s
            {
                game.Refresh();
                if (game.MainWindowHandle != IntPtr.Zero) { SetForegroundWindow(game.MainWindowHandle); return; }
                await Task.Delay(100);
            }
        }
        catch (Exception e) when (e is InvalidOperationException or System.ComponentModel.Win32Exception) { }   // it ended meanwhile
    }

    private void Browse_Click(object sender, RoutedEventArgs e)
    {
        var dlg = new OpenFolderDialog { Title = "Select the Star Wars Galactic Battlegrounds folder" };
        if (dlg.ShowDialog(this) != true) return;
        var dir = GameLocator.Normalize(dlg.FolderName);
        if (dir == null) { MessageBox.Show(this, "That folder does not contain battlegrounds_x1.exe or Battlegrounds.exe (or a Game subfolder with them).", "SWGB Modern"); return; }
        _vm.GameDir = dir;
        _vm.SaveAll();
    }

    private void OpenFolder_Click(object sender, RoutedEventArgs e) { if (_vm.GameDir != null) Shell(_vm.GameDir); }
    private void OpenLog_Click(object sender, RoutedEventArgs e)
    {
        if (_vm.ActiveDir == null) return;
        var log = Path.Combine(_vm.ActiveDir, "SWGBModern.log");
        if (File.Exists(log)) Shell(log);
        else MessageBox.Show(this, "No log yet. Enable 'Write a diagnostic log' on the Fixes tab and run the game.", "SWGB Modern");
    }
    private void OpenDumps_Click(object sender, RoutedEventArgs e)
    {
        if (_vm.ActiveDir == null) return;
        var d = Path.Combine(_vm.ActiveDir, "CrashDumps");
        if (Directory.Exists(d)) Shell(d); else MessageBox.Show(this, "No crashes recorded.", "SWGB Modern");
    }
    private void OpenCaptures_Click(object sender, RoutedEventArgs e)
    {
        if (_vm.ActiveDir == null) return;
        var d = Path.Combine(_vm.ActiveDir, "SWGBModern", "captures");
        if (Directory.Exists(d)) Shell(d);
        else MessageBox.Show(this, "No captures yet. Turn on Diagnostics, play, and press Ctrl+Shift+F12.", "SWGB Modern");
    }
    private void Reset_Click(object sender, RoutedEventArgs e)
    {
        if (_vm.GameDir == null) return;
        if (MessageBox.Show(this, "Reset all SWGB Modern settings to defaults?", "SWGB Modern", MessageBoxButton.YesNo) != MessageBoxResult.Yes) return;
        var ini = Path.Combine(_vm.GameDir, Installer.IniName);
        if (Installer.Payload(Installer.IniName) is { } def) File.WriteAllBytes(ini, def);
        _vm.Reload();
        _vm.Status = "Settings reset.";
    }

    private async void DirectPlay_Click(object sender, RoutedEventArgs e)
    {
        try
        {
            var p = Process.Start(new ProcessStartInfo(Path.Combine(Environment.SystemDirectory, "dism.exe"), "/online /enable-feature /featurename:DirectPlay /all /norestart")
            {
                UseShellExecute = true, Verb = "runas", WindowStyle = ProcessWindowStyle.Normal,
            });
            _vm.Status = "Windows is adding DirectPlay...";
            if (p != null) await p.WaitForExitAsync();
            _vm.Status = SystemInfo.DirectPlayInstalled() ? "DirectPlay enabled." : "DirectPlay was not enabled.";
        }
        catch (System.ComponentModel.Win32Exception) { _vm.Status = "Cancelled."; }
    }

    private async void Update_Click(object sender, RoutedEventArgs e) => await CheckForUpdates(interactive: true);

    /// <summary>Install any published version (rollback or update).</summary>
    private async void Versions_Click(object sender, RoutedEventArgs e)
    {
        if (_updating) { _vm.Status = "An update check or download is running."; return; }
        List<ReleaseInfo> all;
        try
        {
            _vm.Status = "Loading the list of versions...";
            all = await Updater.AllAsync();
            _vm.Status = "";
        }
        catch (Exception ex) { _vm.Status = "Could not load the versions."; Error("Could not load the list of versions", ex); return; }
        if (all.Count == 0) { MessageBox.Show(this, "No versions found.", "SWGB Modern"); return; }

        var list = new System.Windows.Controls.ListBox { Height = 230, Margin = new Thickness(0, 8, 0, 8) };
        foreach (var r in all)
        {
            string label = $"{r.Tag}   {(r.Published == default ? "" : r.Published.ToLocalTime().ToString("yyyy-MM-dd"))}" +
                           (Updater.SameVersion(r) ? "   (installed)" : Updater.IsNewer(r) ? "   (newer)" : "");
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
        var install = new System.Windows.Controls.Button { Content = "Install selected version", IsDefault = true, Margin = new Thickness(0, 0, 8, 0) };
        var cancel = new System.Windows.Controls.Button { Content = "Cancel", IsCancel = true };
        var buttons = new System.Windows.Controls.StackPanel { Orientation = System.Windows.Controls.Orientation.Horizontal, HorizontalAlignment = HorizontalAlignment.Right };
        buttons.Children.Add(install); buttons.Children.Add(cancel);
        var panel = new System.Windows.Controls.StackPanel { Margin = new Thickness(16) };
        panel.Children.Add(new System.Windows.Controls.TextBlock
        {
            TextWrapping = TextWrapping.Wrap,
            Text = $"You have {_vm.Version}. Choose a version to install: the launcher replaces itself, restarts and installs that version's files into the game. Your settings are kept.",
        });
        panel.Children.Add(list);
        panel.Children.Add(notes);
        panel.Children.Add(new System.Windows.Controls.Border { Height = 10 });
        panel.Children.Add(buttons);
        var dlg = new Window
        {
            Title = "SWGB Modern - choose version", Owner = this, Content = panel, Width = 560, SizeToContent = SizeToContent.Height,
            WindowStartupLocation = WindowStartupLocation.CenterOwner, ResizeMode = ResizeMode.NoResize,
            Background = Background, Foreground = Foreground,
        };
        ReleaseInfo? pick = null;
        install.Click += (_, _) => { pick = (list.SelectedItem as System.Windows.Controls.ListBoxItem)?.Tag as ReleaseInfo; dlg.DialogResult = pick != null; };
        if (dlg.ShowDialog() != true || pick == null) return;
        if (Updater.SameVersion(pick)) { _vm.Status = $"{pick.Tag} is already installed."; return; }
        if (!Updater.IsNewer(pick))
        {
            var ok = MessageBox.Show(this,
                $"Install the older version {pick.Tag}?\n\nAutomatic update checks will be turned off so it does not offer to update again at every start. " +
                "You can turn them back on (Updates tab), or use Check for updates / Choose version at any time.",
                "Install an older version", MessageBoxButton.OKCancel, MessageBoxImage.Question);
            if (ok != MessageBoxResult.OK) return;
            _vm.CheckUpdates = false;
        }
        if (_updating) return;
        _updating = true;
        try
        {
            _vm.SaveAll();
            _vm.Status = $"Downloading {pick.Tag}...";
            await Updater.DownloadAndRestartAsync(pick, new Progress<double>(p => _vm.Status = $"Downloading {pick.Tag}... {p:P0}"));
        }
        catch (Exception ex) { _vm.Status = "Install failed."; Error($"Could not install {pick.Tag}", ex); }
        finally { _updating = false; }
    }
    private void Project_Click(object sender, RoutedEventArgs e) => Shell($"https://github.com/{Updater.Repository}");

    private bool _updating;   // one check or download at a time: they write the same file
    private async Task CheckForUpdates(bool interactive)
    {
        if (_updating) return;
        _updating = true;
        try
        {
            _vm.Status = "Checking for updates...";
            var rel = await Updater.LatestAsync();
            if (rel == null || !Updater.IsNewer(rel))
            {
                _vm.Status = $"SWGB Modern {_vm.Version} is up to date.";
                return;
            }
            var r = MessageBox.Show(this, $"SWGB Modern {rel.Tag} is available (you have {_vm.Version}).\n\n{Trim(rel.Notes)}\n\nUpdate now?",
                                    "Update available", MessageBoxButton.YesNo, MessageBoxImage.Information);
            if (r != MessageBoxResult.Yes) { _vm.Status = $"Update {rel.Tag} available."; return; }
            _vm.Status = "Downloading update...";
            await Updater.DownloadAndRestartAsync(rel, new Progress<double>(p => _vm.Status = $"Downloading update... {p:P0}"));
        }
        catch (Exception ex)
        {
            _vm.Status = "Update check failed.";
            if (interactive) Error("Update check failed", ex);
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
            var r = MessageBox.Show(this, "The intro videos use the old Indeo codec, which Windows no longer includes.\n\n" +
                                          "Download FFmpeg (about 100 MB, kept in your user folder) and convert them now? It takes a few seconds. " +
                                          "Choose No to start without intro videos.", "SWGB Modern", MessageBoxButton.YesNo, MessageBoxImage.Question);
            if (r != MessageBoxResult.Yes) return;
        }
        _vm.Generating = true;
        _convCts = new CancellationTokenSource();
        var log = new Progress<string>(t => _vm.Status = t);
        try
        {
            await Intros.EnsureFfmpegAsync(log, _convCts.Token);
            await Intros.ConvertAsync(game, log, _convCts.Token);
            _vm.Status = "Intro videos converted.";
        }
        catch (OperationCanceledException) { _vm.Status = "Cancelled."; }
        catch (Exception ex) { _vm.Status = "Intro conversion failed: " + ex.Message; }
        finally { _vm.Generating = false; }
    }

    private static string Trim(string s) => s.Length > 600 ? s[..600] + "..." : s;
    private static void Shell(string target) => Process.Start(new ProcessStartInfo(target) { UseShellExecute = true });
    private void Error(string what, Exception ex) =>
        MessageBox.Show(this, $"{what}:\n{ex.Message}", "SWGB Modern", MessageBoxButton.OK, MessageBoxImage.Error);
}

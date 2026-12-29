using Avalonia;
using Avalonia.Controls;
using Avalonia.Input.Platform;
using Avalonia.Interactivity;
using Avalonia.Media;
using SWGBModern.Core;

namespace SWGBModern;

// Linux: what the game needs besides the mod.
public partial class MainWindow
{
    private async void LinuxSetup_Click(object? sender, RoutedEventArgs e) { await new LinuxDialog(starting: false).ShowDialog(this); _vm.LinuxChanged(); }

    private async void LinuxReset_Click(object? sender, RoutedEventArgs e)
    {
        if (await Ask(T("This creates a new Wine folder for the game. Use it if the game no longer starts.\n\nYour saved games are kept. You will have to set up DirectPlay and the settings of Expanding Fronts again. The old folder is kept until the next reset.\n\nContinue?"), Buttons.YesNo) != Answer.Yes) return;
        if (_vm.SelectedGame is { } game && !await NotRunning(game)) return;
        _vm.Status = T("Setting up Wine for the game. This is only needed once...");
        try { await Task.Run(LinuxSetup.Reset); _vm.Prefs.LinuxAsked = false; _vm.Status = T("Wine is ready."); }
        catch (Exception ex) { _vm.Status = T("Wine couldn't be set up."); await Error(T("Wine couldn't be set up"), ex); }
        _vm.LinuxChanged();
    }
}

/// <summary>What the setup window needs to know. Its own record, so that the window can be drawn on any PC.</summary>
public sealed record LinuxState(Distro System, bool NoWine, bool WineFails, bool NoDirectPlay, bool Winetricks, bool CanAsk, string Uses)
{
    /// <summary>"Wine 11.23"</summary>
    public static string Program => "Wine " + Wine.VersionText().Replace("wine-", "");
    public static LinuxState Now() => new(Distro.This(), LinuxSetup.NeedsWine, LinuxSetup.WineFails, LinuxSetup.NeedsDirectPlay, LinuxSetup.HasWinetricks, Wine.Find("pkexec") != null, Program);
}

/// <summary>
/// Sets up what the game needs on Linux: Wine and DirectPlay, both with the packages of the player's own Linux.
/// Shows the command, and runs it only when the player clicks the button and gives the system the password.
/// </summary>
public sealed class LinuxDialog : LauncherDialog
{
    private readonly CancellationTokenSource _stop = new();
    private readonly bool _starting;
    private readonly TextBlock _state = Line("", "Accent", 14);
    private readonly ProgressBar _bar = new() { IsIndeterminate = true, Height = 14, Margin = new Thickness(0, 8, 0, 0), IsVisible = false };
    private readonly TextBlock _how = Line("", "Muted", 12), _byHand = Line("", "Muted", 12), _updates = Line("", "Muted", 12);
    private readonly SelectableTextBlock _line = new() { FontFamily = new FontFamily("Consolas,DejaVu Sans Mono,Liberation Mono,monospace"), TextWrapping = TextWrapping.Wrap, Width = 470, VerticalAlignment = Avalonia.Layout.VerticalAlignment.Center };
    private readonly StackPanel _command = new() { Orientation = Avalonia.Layout.Orientation.Horizontal, Margin = new Thickness(0, 6, 0, 0) };
    private readonly CheckBox _play;
    private readonly TextBlock _title = Line("", bold: true);
    private readonly Button _go, _again, _skip;
    private LinuxState _now;
    private readonly Button _show;
    private bool _busy, _open;

    /// <summary>The game can be started.</summary>
    public bool Ready { get; private set; }

    private bool MissesWine => _now.NoWine || _now.WineFails;
    private bool Play => _now.NoDirectPlay && _play.IsChecked == true;
    private bool Winetricks => Play && !_now.Winetricks;
    private string? Script => _now.CanAsk ? _now.System.Script(MissesWine, Winetricks) : null;

    public LinuxDialog(bool starting, LinuxState? now = null, bool open = false) : base(T("Set up the game on Linux"), 620)
    {
        _now = now ?? LinuxState.Now(); _starting = starting; _open = open;
        if (_now.WineFails) _now = _now with { System = _now.System with { Needs32 = true } };
        var p = new StackPanel { Margin = new Thickness(18) };
        p.Children.Add(_title);

        var body = new StackPanel();
        body.Children.Add(Line(T("Multiplayer: Microsoft's DirectPlay")));
        body.Children.Add(Line(T("The tool winetricks from your Linux distribution downloads it from an archive of Microsoft's files (about 110 MB). Without it, only single player works."), "Muted"));
        _play = new CheckBox { Content = body, IsChecked = true, Margin = new Thickness(0, 14, 0, 0) };
        _play.IsCheckedChanged += (_, _) => Refill();
        p.Children.Add(_play);

        Button copy = null!; copy = Button(T("Copy"), async () => { if (Clipboard is { } c) { await c.SetTextAsync(_line.Text); copy.Content = T("Copied"); } });
        _command.Children.Add(_line); _command.Children.Add(copy);
        _show = Button("", () => { _open = !_open; Refill(); });
        _show.HorizontalAlignment = Avalonia.Layout.HorizontalAlignment.Left; _show.Margin = new Thickness(0, 10, 0, 0);
        p.Children.Add(_how); p.Children.Add(_show); p.Children.Add(_byHand); p.Children.Add(_command); p.Children.Add(_updates);
        _state.IsVisible = false;
        p.Children.Add(_state); p.Children.Add(_bar);

        _go = Button("", () => Go(true), main: true);
        _again = Button(T("Check again"), () => Go(false));
        _skip = Button("", () => { Ready = !_busy && !MissesWine; Close(); });
        p.Children.Add(Row(_go, _again, _skip));
        Refill();
        Closing += (_, e) =>
        {
            if (!_busy) return;
            _stop.Cancel(); e.Cancel = true; Say(T("Canceling..."));      // closes when the work has stopped
        };
        Content = p;
    }

    private void Say(string what) { _state.IsVisible = what != ""; _state.Text = what; }

    private void Refill()
    {
        _title.Text = _now.NoWine ? T("The game needs Wine on Linux, and it isn't installed.")
            : _now.WineFails ? T("The game is a 32-bit program, and your Wine can't run those yet.")
            : _now.NoDirectPlay ? F($"The game runs with {_now.Uses}. For multiplayer, one more part is needed.")
            : F($"The game runs with {_now.Uses}. You can play alone and with others.");
        bool blocked = Winetricks && (_now.System.NoWinetricks || _now.System.Manager == Packages.Unknown);
        var command = _now.System.Command(MissesWine, Winetricks);
        _how.Text = command == null
            ? MissesWine ? Unknown("Wine")
                : blocked && _now.System.Manager == Packages.Unknown ? Unknown("winetricks")
                : blocked ? F($"The package manager of {_now.System.Name} can't find winetricks. On Debian, it is in a section called \"contrib\", which you have to turn on first.") : ""
            : Script != null ? F($"The button installs it with the package manager of {_now.System.Name}. Your system asks for your password.")
            : _now.System.Manager == Packages.RpmOstree ? T("Enter this command in a terminal. Then restart the PC and start the launcher again:")
            : T("Enter this command in a terminal. Then click \"Check again\":");
        if (_now.WineFails && Wine.PlayersPrefix)
            _how.Text = T("You chose this Wine folder yourself with WINEPREFIX, so the launcher doesn't change it. If your Wine already has its 32-bit part, choose a new folder or start the launcher without WINEPREFIX.") + "\n\n" + _how.Text;
        _how.IsVisible = _how.Text != "";
        _play.IsVisible = _now.NoDirectPlay; _play.IsEnabled = !_busy;
        // what is missing can be installed from here, or only winetricks has to run
        _go.IsVisible = Script != null || command == null && !MissesWine && Play && !blocked;
        _go.Content = _starting ? T("Install and play") : T("Install");
        // what the button does, for those who want to know it or do it themselves
        // (one step at a time: a second line pasted behind "sudo" would be taken for the password)
        _line.Text = command ?? (!MissesWine && Play && !blocked ? LinuxSetup.DirectPlayCommand : "");
        _show.IsVisible = _go.IsVisible && _line.Text != "";
        _show.Content = _open ? T("Hide the command") : T("Show the command");
        _command.IsVisible = _line.Text != "" && (_open || !_go.IsVisible);
        _byHand.Text = T("The button does this for you. To do it yourself, enter it in a terminal. Then click \"Check again\":");
        _byHand.IsVisible = _command.IsVisible && _go.IsVisible;
        _updates.Text = T("This command also updates the rest of your system.") + (_go.IsVisible ? " " + T("The button doesn't.") : "");
        _updates.IsVisible = _command.IsVisible && command != null && _now.System.Manager == Packages.Pacman;
        _again.IsVisible = command != null || MissesWine || blocked || _command.IsVisible;
        _skip.Content = !MissesWine && _starting ? T("Play without it") : MissesWine || _now.NoDirectPlay ? T("Not now") : T("Close");
        _go.IsEnabled = _again.IsEnabled = !_busy;
    }

    private string Unknown(string program) => F($"The launcher doesn't know how to install {program} on {_now.System.Name}. Look it up in the documentation of your Linux distribution, install it, and then click \"Check again\".");

    private async void Go(bool install)
    {
        _busy = true; Refill();
        void Step(string what) { Say(what); _bar.IsVisible = true; }
        try
        {
            if (install && Script is { } script)
            {
                Step(T("Installing. Your system may ask for your password..."));
                if (!await LinuxSetup.Install(script)) throw new OperationCanceledException();
            }
            if (!LinuxSetup.NeedsWine)
            {
                Step(T("Setting up Wine for the game. This is only needed once..."));
                await Task.Run(() => LinuxSetup.Works(_stop.Token));
                if (!LinuxSetup.WineFails && _play.IsChecked == true && LinuxSetup.NeedsDirectPlay && LinuxSetup.HasWinetricks)
                {
                    Step(T("Setting up DirectPlay. This can take a few minutes..."));
                    await LinuxSetup.InstallDirectPlay(_stop.Token);
                }
            }
            Refresh();
            if (!MissesWine && !Play) { Ready = true; _busy = false; Close(); return; }
            Stop(_now.NoWine ? T("Wine still wasn't found.") : _now.WineFails ? T("Your Wine still can't run 32-bit programs. Your Linux distribution may have a separate package for that. The installation now includes it. Please try again.") : T("winetricks still wasn't found."));
        }
        catch (OperationCanceledException) { if (_stop.IsCancellationRequested) { _busy = false; Close(); } else { Refresh(); Stop(""); } }
        catch (Exception ex) { LauncherLog.Write("setup: " + ex); Refresh(); Stop(ex.Message); }

        void Refresh() { _now = LinuxState.Now(); if (_now.WineFails) _now = _now with { System = _now.System with { Needs32 = true } }; }
        void Stop(string what) { _busy = false; _bar.IsVisible = false; Say(what); Refill(); }
    }
}

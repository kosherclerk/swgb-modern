using Avalonia;
using Avalonia.Controls;
using Avalonia.Input.Platform;
using Avalonia.Interactivity;
using Avalonia.Media;
using Avalonia.Threading;
using System.IO;
using SWGBModern.Core;

namespace SWGBModern;

// Linux: what the game needs besides the mod.
public partial class MainWindow
{
    private async void LinuxSetup_Click(object? sender, RoutedEventArgs e)
    {
        var dlg = new LinuxDialog(starting: false);
        await dlg.ShowDialog(this);
        if (dlg.Another) await new LinuxDialog(starting: false, change: true).ShowDialog(this);
        _vm.LinuxChanged();
    }

    private async void LinuxReset_Click(object? sender, RoutedEventArgs e)
    {
        if (await Ask(T("This makes a new Wine folder for the game. Use it if the game no longer starts.\n\nYour saved games stay. The settings of Expanding Fronts and Microsoft's DirectPlay have to be set up again. The old folder is kept until the next reset.\n\nContinue?"), Buttons.YesNo) != Answer.Yes) return;
        if (_vm.SelectedGame is { } game && !await NotRunning(game)) return;
        _vm.Status = T("Setting up Wine for the game. This is only needed once...");
        try { await Task.Run(LinuxSetup.Reset); _vm.Prefs.LinuxAsked = false; _vm.Status = T("Wine is ready."); }
        catch (Exception ex) { _vm.Status = T("Wine couldn't be set up."); await Error(T("Wine couldn't be set up"), ex); }
        _vm.LinuxChanged();
    }
}

/// <summary>What the setup window needs to know. Its own record, so that the window can be drawn on any PC.</summary>
public sealed record LinuxState(Distro System, bool NoWine, bool WineFails, bool Proton, bool ProtonPossible, bool SystemWine, bool NoDirectPlay, string? Previous, string Uses)
{
    /// <summary>"Wine 11.23", "GE-Proton11-20".</summary>
    public static string Program => Wine.UsesProton ? Core.Proton.Version : "Wine " + Wine.VersionText().Replace("wine-", "");
    public static LinuxState Now() => new(Distro.This(), LinuxSetup.NeedsWine, LinuxSetup.WineFails, Wine.UsesProton, Core.Proton.Possible,
        Wine.Find("wine") != null, LinuxSetup.NeedsDirectPlay, Path.GetFileName(Core.Proton.Previous), Program);
}

/// <summary>
/// Sets up what the game needs on Linux: Wine, downloaded or from the player's Linux, and DirectPlay. Says what is
/// downloaded and from where, and starts nothing by itself. change: the player wants another Wine than the one in use.
/// </summary>
public sealed class LinuxDialog : LauncherDialog
{
    private readonly CancellationTokenSource _stop = new();
    private readonly LinuxState _now;
    private readonly bool _starting;
    private readonly TextBlock _state = Line("", "Accent", 14);
    private readonly ProgressBar _bar = new() { Maximum = 1, Height = 14, Margin = new Thickness(0, 8, 0, 0), IsVisible = false };
    private readonly StackPanel _choices = new();
    private RadioButton? _automatic;
    private CheckBox? _play;
    private Button _go = null!;
    private ProtonRelease? _found;
    private bool _busy, _update;

    /// <summary>The game can be started.</summary>
    public bool Ready { get; private set; }

    /// <summary>The player asked for another Wine: open the window again for that.</summary>
    public bool Another { get; private set; }

    private bool Choosing => _now.NoWine || _now.WineFails || _change;
    private readonly bool _change;
    private bool Automatic => _automatic?.IsChecked == true || _update;

    public LinuxDialog(bool starting, bool change = false, LinuxState? now = null) : base(T("Set up the game on Linux"), 620)
    {
        _now = now ?? LinuxState.Now(); _starting = starting; _change = change;
        if (change) _now = _now with { NoDirectPlay = true };       // the other Wine has a folder of its own, perhaps without it
        var p = new StackPanel { Margin = new Thickness(18) };
        p.Children.Add(Line(_now.NoWine ? T("The game runs on Linux with a program called Wine, which isn't installed. How do you want to get it?")
            : _now.WineFails ? T("Your Wine can't run 32-bit programs, and this game is one. How do you want to fix that?")
            : _change ? T("Which Wine should the game use?")
            : _now.NoDirectPlay ? F($"The game runs with {_now.Uses}. Only multiplayer needs one more file.")
            : F($"The game runs with {_now.Uses}. You can play alone and with others."), bold: true));
        p.Children.Add(_choices);
        if (Choosing) Choices();
        if (_now.NoDirectPlay)
        {
            var f = LinuxSetup.DirectXFile;
            _play = new CheckBox { IsChecked = true, Margin = new Thickness(0, 14, 0, 0), Content = Texts($"{f.Name} ({f.Megabytes})",
                T("Needed for multiplayer. Without it, only single player works. This is Microsoft's own file, kept by the Internet Archive because Microsoft no longer offers it."), F($"File: {f.FileName}, from {f.From}")) };
            _play.IsCheckedChanged += (_, _) => Enable();
            _choices.Children.Add(_play);
        }
        _state.IsVisible = false;
        p.Children.Add(_state); p.Children.Add(_bar);

        _go = Button("", Go, main: true);
        var skip = Button(starting && !_now.NoWine && !_now.WineFails ? T("Play without it") : Choosing || _now.NoDirectPlay ? T("Not now") : T("Close"), () =>
        {
            Ready = !_busy && !_now.NoWine && !_now.WineFails;
            Close();
        });
        p.Children.Add(Row(_go, skip));
        if (!starting && !Choosing) p.Children.Insert(p.Children.Count - 1, Others());
        Enable();
        if (Choosing && _now.ProtonPossible) Look();
        Closing += (_, e) =>
        {
            if (!_busy) { _stop.Cancel(); return; }
            _stop.Cancel(); e.Cancel = true; _state.Text = T("Canceling...");      // closes when the work has stopped
        };
        Content = p;
    }

    private static StackPanel Texts(string first, params string[] more)
    {
        var body = new StackPanel(); body.Children.Add(Line(first));
        foreach (var t in more) body.Children.Add(Line(t, "Muted"));
        return body;
    }

    private readonly TextBlock _files = Line("", "Muted");
    private void Choices()
    {
        if (_now.ProtonPossible)
        {
            var body = Texts(T("Automatic (recommended)"), T("The launcher downloads GE-Proton, a community build of the Wine that Steam uses, and everything it needs. This doesn't depend on your Linux version, and you don't need a terminal or an administrator password."));
            _files.Text = T("Looking for the newest version..."); body.Children.Add(_files);
            _automatic = new RadioButton { GroupName = "Wine", IsChecked = true, Content = body, Margin = new Thickness(0, 12, 0, 0) };
            _choices.Children.Add(_automatic);
        }
        var own = Texts(F($"With the packages of your Linux: {_now.System.Name}"));
        if (_now.System.Command is { } command)
        {
            own.Children.Add(Line(T("Open a terminal, enter this line and confirm with your password. Then click \"Check again\"."), "Muted"));
            var line = new StackPanel { Orientation = Avalonia.Layout.Orientation.Horizontal, Margin = new Thickness(0, 6, 0, 0) };
            line.Children.Add(new SelectableTextBlock { Text = command, FontFamily = new FontFamily("Consolas,DejaVu Sans Mono,Liberation Mono,monospace"), TextWrapping = TextWrapping.Wrap, Width = 420, VerticalAlignment = Avalonia.Layout.VerticalAlignment.Center });
            Button copy = null!; copy = Button(T("Copy"), async () => { if (Clipboard is { } c) { await c.SetTextAsync(command); copy.Content = T("Copied"); } });
            line.Children.Add(copy); own.Children.Add(line);
        }
        else own.Children.Add(Line(T("The launcher knows no command for this Linux. If you install Wine in another way, click \"Check again\" afterwards. Wine as a Flatpak doesn't work here."), "Muted"));
        if (_now.ProtonPossible)
        {
            var radio = new RadioButton { GroupName = "Wine", Content = own, Margin = new Thickness(0, 12, 0, 0) };
            _choices.Children.Add(radio);
            _automatic!.IsCheckedChanged += (_, _) => Enable();
        }
        else { own.Margin = new Thickness(0, 12, 0, 0); _choices.Children.Add(own); }
    }

    /// <summary>What else the player can do when everything works.</summary>
    private WrapPanel Others()
    {
        var row = new WrapPanel { Margin = new Thickness(0, 14, 0, 0), LineSpacing = 8 };
        if (_now.Proton)
        {
            row.Children.Add(Button(T("Look for a newer version"), () => { _update = true; Look(); }));
            if (_now.Previous is { } before) row.Children.Add(Button(F($"Go back to {before}"), () => { Proton.GoBack(); Close(); }));
            if (_now.SystemWine) row.Children.Add(Button(T("Use the installed Wine"), () => { Proton.Stop(); Close(); }));
        }
        else if (_now.ProtonPossible) row.Children.Add(Button(T("Use Proton instead..."), () => { Another = true; Close(); }));
        return row;
    }

    /// <summary>Finds the newest version and shows what would be downloaded.</summary>
    private async void Look()
    {
        if (_update) Say(T("Looking for the newest version..."));
        try
        {
            _found = await Proton.Newest(_stop.Token);
            var files = new[] { _found.Umu, _found.File }.OfType<SetupFile>().Select(f => F($"{f.FileName} ({f.Megabytes}), from {f.From}"));
            _files.Text = string.Join("\n", files.Append(T("Valve's runtime (about 200 MB), from steampowered.com")));
            if (_update)
            {
                if (_found.Version == Proton.Version) { _found = null; Say(T("You already have the newest version.")); }
                else Say(F($"{_found.Version} is available ({_found.File.Megabytes}, from {_found.File.From}). The version you have now is kept, so you can go back."));
            }
        }
        catch (OperationCanceledException) { return; }
        catch (Exception e) { LauncherLog.Write("setup: " + e.Message); if (_update) Say(e.Message); else _files.Text = e.Message; }
        Enable();
    }

    private void Say(string what) { _state.IsVisible = true; _state.Text = what; }

    private void Enable()
    {
        bool own = Choosing && !Automatic;
        _go.Content = own ? T("Check again") : _starting ? T("Download and play") : T("Download");
        _go.IsVisible = Choosing || _now.NoDirectPlay || _update && _found != null;
        _go.IsEnabled = !_busy && (own || (Choosing || _update ? _found != null : _play?.IsChecked == true));
        _choices.IsEnabled = !_busy;
    }

    private async void Go()
    {
        _busy = true; Enable();
        _bar.IsVisible = true; _bar.IsIndeterminate = false;
        void Step(string what, bool unknown = false) { Say(what); _bar.Value = 0; _bar.IsIndeterminate = unknown; }
        void Far(double part) => Dispatcher.UIThread.Post(() => _bar.Value = part);
        try
        {
            if (Automatic && _found is { } release)
            {
                Step(F($"Downloading {release.Version}..."));
                await Proton.Get(release, Far, () => Step(F($"Unpacking {release.Version}..."), true), _stop.Token);
                Step(T("Setting up Proton. It also gets Valve's runtime now, so this can take a few minutes..."), true);
            }
            else
            {
                if (_change && !Automatic) Proton.Stop();
                if (LinuxSetup.NeedsWine) throw new IOException(T("Wine still wasn't found."));
                Step(T("Setting up Wine for the game. This is only needed once..."), true);
            }
            if (!await Task.Run(() => LinuxSetup.Works(_stop.Token))) throw new IOException(T("This Wine still can't run 32-bit programs. Its 32-bit part is missing, which can be a package of its own."));
            if (_play?.IsChecked == true && LinuxSetup.NeedsDirectPlay) { Step(T("Downloading DirectPlay...")); await LinuxSetup.GetDirectPlay(Far, _stop.Token); }
            Ready = true; _busy = false; Close();
        }
        catch (OperationCanceledException) { _busy = false; Close(); }
        catch (Exception ex)
        {
            LauncherLog.Write("setup: " + ex);
            _busy = false; _bar.IsVisible = false; _bar.IsIndeterminate = false; Say(ex.Message);
            Enable();
        }
    }
}

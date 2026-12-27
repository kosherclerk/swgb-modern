using Avalonia;
using Avalonia.Controls;
using Avalonia.Interactivity;
using Avalonia.Threading;
using SWGBModern.Core;

namespace SWGBModern;

// Linux: what the game needs besides the mod.
public partial class MainWindow
{
    private async void LinuxSetup_Click(object? sender, RoutedEventArgs e) { await new LinuxDialog(starting: false).ShowDialog(this); _vm.LinuxChanged(); }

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

/// <summary>Offers to download what is missing, says what and from where, and shows how far it is.</summary>
public sealed class LinuxDialog : LauncherDialog
{
    private readonly CancellationTokenSource _stop = new();
    private bool _busy;

    /// <summary>The game can be started.</summary>
    public bool Ready { get; private set; }

    public LinuxDialog(bool starting) : base(T("Set up the game on Linux"), 600)
    {
        bool noWine = LinuxSetup.NeedsWine, noPlay = LinuxSetup.NeedsDirectPlay;
        int version = LinuxSetup.OldWine;
        bool old = version > 0;
        var p = new StackPanel { Margin = new Thickness(18) };
        p.Children.Add(Line(noWine ? T("The game runs on Linux with a program called Wine, which isn't installed. The launcher can set up everything for you.")
            : noPlay || old ? T("The launcher can download these for you:") : T("Everything is set up. You can play alone and with others."), bold: true));

        CheckBox Item(SetupFile f, string why, bool on, bool enabled = true)
        {
            var body = new StackPanel();
            body.Children.Add(Line($"{f.Name} ({f.Megabytes})"));
            body.Children.Add(Line(why, "Muted"));
            body.Children.Add(Line(F($"File: {System.IO.Path.GetFileName(f.Url)}, from {f.From}"), "Muted"));
            var c = new CheckBox { Content = body, IsChecked = on, IsEnabled = enabled, Margin = new Thickness(0, 12, 0, 0) };
            p.Children.Add(c);
            return c;
        }
        CheckBox? wine = null, play = null;
        if ((noWine || old) && LinuxSetup.CanGetWine)
            wine = Item(LinuxSetup.WineFile, noWine ? T("Needed to start the game. It is only used for this game.")
                : F($"Your Wine {version} is older than the oldest one the game was tested with ({LinuxSetup.OldestWine}). This one is only used for this game."), true);
        if (noPlay)
            play = Item(LinuxSetup.DirectXFile, T("Needed for multiplayer. Without it, only single player works. This is Microsoft's own file, kept by the Internet Archive because Microsoft no longer offers it."), true);
        if (noWine && !LinuxSetup.CanGetWine) p.Children.Add(Line(T("There is no Wine download for this processor. Install the package \"wine\" with your package manager."), "Accent", 12));
        if (wine != null || play != null)
            p.Children.Add(Line(T("The files are checked, and everything goes into the launcher's own folder. You don't need a terminal or an administrator password."), "Muted", 14));

        var state = Line("", "Accent", 14); state.IsVisible = false;
        var bar = new ProgressBar { Maximum = 1, Height = 14, Margin = new Thickness(0, 8, 0, 0), IsVisible = false };
        p.Children.Add(state); p.Children.Add(bar);

        Button go = null!, skip = null!;
        void Enable() => go.IsEnabled = !_busy && (wine?.IsChecked == true || play?.IsChecked == true && (!noWine || wine?.IsChecked == true));
        go = Button(starting ? T("Download and play") : T("Download"), async () =>
        {
            _busy = true; Enable();
            foreach (var c in new[] { wine, play }) if (c != null) c.IsEnabled = false;
            state.IsVisible = bar.IsVisible = true;
            void Say(string what) { state.Text = what; bar.Value = 0; }
            void Far(double part) => Dispatcher.UIThread.Post(() => bar.Value = part);
            try
            {
                if (wine?.IsChecked == true) { Say(T("Downloading Wine...")); await LinuxSetup.GetWine(Far, _stop.Token); wine.IsChecked = false; wine.IsVisible = false; noWine = false; }
                if (!Wine.PrefixMade) { Say(T("Setting up Wine for the game. This is only needed once...")); bar.IsIndeterminate = true; await Task.Run(Wine.MakePrefix); bar.IsIndeterminate = false; }
                if (play?.IsChecked == true) { Say(T("Downloading DirectPlay...")); await LinuxSetup.GetDirectPlay(Far, _stop.Token); }
                Ready = true; _busy = false; Close();
            }
            catch (OperationCanceledException) { _busy = false; Close(); }
            catch (Exception ex)
            {
                LauncherLog.Write("setup: " + ex);
                _busy = false; bar.IsVisible = false; bar.IsIndeterminate = false; state.Text = ex.Message;
                foreach (var c in new[] { wine, play }) if (c != null) c.IsEnabled = true;
                Enable();
            }
        }, main: true);
        skip = Button(starting && !noWine ? T("Play without it") : wine != null || play != null ? T("Not now") : T("Close"), () =>
        {
            Ready = !_busy && !noWine;
            Close();
        });
        foreach (var c in new[] { wine, play }) if (c != null) c.IsCheckedChanged += (_, _) => Enable();
        var row = wine != null || play != null ? Row(go, skip) : Row(skip);
        p.Children.Add(row);
        Enable();
        Closing += (_, e) => { if (_busy) { _stop.Cancel(); e.Cancel = true; state.Text = T("Canceling..."); } };      // closes when the work has stopped
        Content = p;
    }
}

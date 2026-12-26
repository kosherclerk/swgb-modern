using System.IO;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Input.Platform;
using Avalonia.Interactivity;
using Avalonia.Layout;
using SWGBModern.Core;

namespace SWGBModern;

public partial class MainWindow
{
    private bool _checkingFiles;

    private async void PlayCheck_Click(object? sender, RoutedEventArgs e)
    {
        if (_checkingFiles || _vm.SelectedGame is not { } game) return;
        _checkingFiles = true;
        _vm.Status = T("Checking the game files...");
        try
        {
            var mine = await Task.Run(() => PlayCheck.Of(game.Dir, game.Variant));
            _vm.Status = "";
            await new PlayCheckDialog(game.Name, mine, _vm.DirectPlayMissing || _vm.ShowMultiplayerNeeds).ShowDialog(this);
        }
        catch (Exception ex) when (ex is IOException or UnauthorizedAccessException) { _vm.Status = ""; await FileError(T("Could not read the game files"), ex); }
        finally { _checkingFiles = false; }
    }
}

/// <summary>Compares the game with another player's before a network game: each sends the other a code.</summary>
public sealed class PlayCheckDialog : LauncherDialog
{
    public PlayCheckDialog(string name, PlayCheck mine, bool noDirectPlay) : base(F($"Multiplayer check: {name}"), 640)
    {
        var p = new StackPanel { Margin = new Thickness(18) };
        p.Children.Add(Line(T("A multiplayer game goes out of sync if the players' game files are different. To check before you play, send your code to the other player and paste theirs below."), "Muted"));
        p.Children.Add(Line(T("Your code"), above: 14));
        var own = new TextBox { Text = mine.ToString(), IsReadOnly = true };
        var copy = new Button { Content = T("Copy"), Margin = new Thickness(8, 0, 0, 0) };
        copy.Click += async (_, _) =>
        {
            try { await Clipboard!.SetTextAsync(own.Text); copy.Content = T("Copied"); }
            catch (Exception ex) { LauncherLog.Write("clipboard: " + ex.Message); own.Focus(); own.SelectAll(); }     // another program holds the clipboard
        };
        var row = new DockPanel { Margin = new Thickness(0, 4, 0, 0) };
        DockPanel.SetDock(copy, Dock.Right);
        row.Children.Add(copy); row.Children.Add(own);
        p.Children.Add(row);
        p.Children.Add(Line(T("Other player's code"), above: 14));
        var theirs = new TextBox { Margin = new Thickness(0, 4, 0, 0), MaxLength = 5000 };
        p.Children.Add(theirs);
        var result = new StackPanel { Margin = new Thickness(0, 14, 0, 10), MinHeight = 50 };
        p.Children.Add(result);
        theirs.TextChanged += (_, _) =>
        {
            result.Children.Clear();
            var other = PlayCheck.Read(theirs.Text ?? "", out var problem);
            if (problem != null) result.Children.Add(Line(problem, "Accent"));
            if (other == null) return;
            var differences = mine.Differences(other);
            result.Children.Add(Line(differences.Count == 0 ? T("Your game files match.") : T("Your games don't match:"), differences.Count == 0 ? "Text" : "Accent"));
            foreach (var d in differences) result.Children.Add(Line("•  " + d, above: 4));
            if (differences.Count > 0 && mine.Variant == other.Variant) result.Children.Add(Line(T("Both of you need the same version of the game with the same mods."), "Muted", 8));
        };
        if (noDirectPlay) p.Children.Add(Line(OperatingSystem.IsWindows() ? T("DirectPlay isn't installed on this PC. LAN and IP games need it. You can enable it on the Fixes tab.")
            : T("Multiplayer needs Microsoft's DirectPlay, which isn't installed yet. The Fixes tab shows how to install it."), "Accent"));
        p.Children.Add(Line(T("With more than two players, compare each player's code with yours. The code contains no personal information. Players without SWGB Modern can join, but they can't use this check. In Expanding Fronts, everyone should have the newest version of SWGB Modern, because it fixes a fault that can put the game out of sync."), "Muted", 10));
        var close = Row(Button(T("Close"), Close));
        p.Children.Add(close);
        Content = p;
    }
}

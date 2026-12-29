using System.Text.RegularExpressions;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Media;
using SWGBModern.Core;

namespace SWGBModern;

/// <summary>The notes of a version, all of them, to scroll through.</summary>
public sealed partial class NotesView : Border
{
    [GeneratedRegex(@"(?m)^#+\s*|\*\*|`")] private static partial Regex Marks { get; }
    [GeneratedRegex(@"\[([^\]\n]+)\]\([^)\s]+\)")] private static partial Regex Links { get; }
    [GeneratedRegex(@"(?m)^(\s*)[-*] ")] private static partial Regex Points { get; }

    private readonly SelectableTextBlock _text = new() { TextWrapping = TextWrapping.Wrap, Margin = new Thickness(10, 8, 18, 8) };
    private readonly ScrollViewer _scroll;

    public NotesView()
    {
        _scroll = new ScrollViewer { Content = _text, HorizontalScrollBarVisibility = Avalonia.Controls.Primitives.ScrollBarVisibility.Disabled };
        BorderBrush = (IBrush)Application.Current!.FindResource("Line")!; Background = (IBrush)Application.Current!.FindResource("Panel")!;
        BorderThickness = new Thickness(1);
        Child = _scroll;
    }

    /// <summary>GitHub's notes are Markdown. Without its marks; of a link only the words.</summary>
    public static string Plain(string notes) =>
        Points.Replace(Marks.Replace(Links.Replace(notes.Replace("\r", ""), "$1"), ""), "$1\u2022 ").Trim();

    public string Notes
    {
        get => _text.Text ?? "";
        set { _text.Text = Plain(value); _scroll.ScrollToHome(); }
    }
}

/// <summary>A newer version, with everything that is new in it. Closes with true to install it.</summary>
public sealed class UpdateDialog : LauncherDialog
{
    public UpdateDialog(ReleaseInfo release, string current) : base(T("Update available"), 640)
    {
        SizeToContent = SizeToContent.Manual; Height = 560; MinWidth = 420; MinHeight = 300; CanResize = true;
        var top = Line(F($"SWGB Modern {release.Tag} is available (you have {current})."), bold: true);
        var bottom = new StackPanel();
        bottom.Children.Add(Line(T("Update now?"), above: 12));
        bottom.Children.Add(Row(Button(T("Yes"), () => Close(true), main: true), Button(T("No"), () => Close(false))));
        var p = new DockPanel { Margin = new Thickness(20) };
        DockPanel.SetDock(top, Dock.Top); DockPanel.SetDock(bottom, Dock.Bottom);
        p.Children.Add(top);
        p.Children.Add(bottom);
        p.Children.Add(new NotesView { Notes = release.Notes, Margin = new Thickness(0, 12, 0, 0) });      // the rest of the window
        Content = p;
    }
}

/// <summary>All stable versions with their notes. Closes with the chosen one or null.</summary>
public sealed class VersionsDialog : LauncherDialog
{
    public VersionsDialog(List<ReleaseInfo> all, string current) : base(T("Choose a version"), 560)
    {
        var list = new ListBox { Height = 230, Margin = new Thickness(0, 8, 0, 8) };
        foreach (var r in all)
        {
            string label = $"{r.Tag}   {(r.Published == default ? "" : r.Published.ToLocalTime().ToString("yyyy-MM-dd"))}" +
                           (Updater.SameVersion(r) ? T("   (installed)") : Updater.IsNewer(r) ? T("   (newer)") : "");
            list.Items.Add(new ListBoxItem { Content = label, Tag = r });
        }
        var notes = new NotesView { Height = 220 };
        ReleaseInfo? Chosen() => (list.SelectedItem as ListBoxItem)?.Tag as ReleaseInfo;
        list.SelectionChanged += (_, _) => notes.Notes = Chosen()?.Notes ?? "";
        list.SelectedIndex = 0;
        var p = new StackPanel { Margin = new Thickness(16) };
        p.Children.Add(Line(F($"You have {current}. Select the version you want to install. The launcher will restart, and your settings will be kept.")));
        p.Children.Add(list);
        p.Children.Add(notes);
        p.Children.Add(Row(Button(T("Install selected version"), () => { if (Chosen() is { } r) Close(r); }, main: true), Button(T("Cancel"), Close)));
        Content = p;
    }
}

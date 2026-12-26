using System.Text.RegularExpressions;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Media;
using SWGBModern.Core;

namespace SWGBModern;

/// <summary>All stable versions with their notes. Closes with the chosen one or null.</summary>
public sealed partial class VersionsDialog : LauncherDialog
{
    [GeneratedRegex(@"(?m)^#+\s*")] private static partial Regex Headings { get; }

    public VersionsDialog(List<ReleaseInfo> all, string current) : base(T("Choose a version"), 560)
    {
        var list = new ListBox { Height = 230, Margin = new Thickness(0, 8, 0, 8) };
        foreach (var r in all)
        {
            string label = $"{r.Tag}   {(r.Published == default ? "" : r.Published.ToLocalTime().ToString("yyyy-MM-dd"))}" +
                           (Updater.SameVersion(r) ? T("   (installed)") : Updater.IsNewer(r) ? T("   (newer)") : "");
            list.Items.Add(new ListBoxItem { Content = label, Tag = r });
        }
        var notes = new SelectableTextBlock { TextWrapping = TextWrapping.Wrap, Margin = new Thickness(10, 8, 10, 8) };
        var scroll = new ScrollViewer { Content = notes, HorizontalScrollBarVisibility = Avalonia.Controls.Primitives.ScrollBarVisibility.Disabled };
        ReleaseInfo? Chosen() => (list.SelectedItem as ListBoxItem)?.Tag as ReleaseInfo;
        list.SelectionChanged += (_, _) =>
        {
            notes.Text = Headings.Replace((Chosen()?.Notes ?? "").Replace("\r", "").Replace("**", "").Replace("`", ""), "").Trim();
            scroll.ScrollToHome();
        };
        list.SelectedIndex = 0;
        var p = new StackPanel { Margin = new Thickness(16) };
        p.Children.Add(Line(F($"You have {current}. Select the version you want to install. The launcher will restart, and your settings will be kept.")));
        p.Children.Add(list);
        p.Children.Add(new Border { Height = 220, Background = Of("Panel"), BorderBrush = Of("Line"), BorderThickness = new Thickness(1), Child = scroll });
        p.Children.Add(Row(Button(T("Install selected version"), () => { if (Chosen() is { } r) Close(r); }, main: true), Button(T("Cancel"), Close)));
        Content = p;
    }
}

using System.Windows;
using System.Windows.Controls;
using System.Windows.Media;
using SWGBModern.Core;

namespace SWGBModern;

public enum EfAnswer { Cancel, Apply, Leave, Undo }

/// <summary>Shows what in Expanding Fronts' settings clashes with this mod and offers presets.</summary>
public sealed class EfDialog : Window
{
    public EfAnswer Answer { get; private set; } = EfAnswer.Cancel;
    public EfPreset Preset { get; private set; } = EfPreset.Fix;

    public EfDialog(Window owner, List<EfConflict> conflicts, string resolution, bool starting, bool canUndo, bool ownSize = false)
    {
        Title = T("Expanding Fronts settings"); Width = 600; SizeToContent = SizeToContent.Height; ResizeMode = ResizeMode.NoResize;
        Background = owner.Background; Foreground = (Brush)owner.FindResource("Text"); FontFamily = owner.FontFamily; FontSize = owner.FontSize;
        if (owner.IsVisible) { Owner = owner; WindowStartupLocation = WindowStartupLocation.CenterOwner; }
        Brush Of(string key) => (Brush)owner.FindResource(key);
        TextBlock Line(string s, string? brush = null, FontWeight? weight = null, double above = 0) => new()
        {
            Text = s, TextWrapping = TextWrapping.Wrap, Margin = new Thickness(0, above, 0, 0),
            Foreground = brush == null ? Foreground : Of(brush), FontWeight = weight ?? FontWeights.Normal,
        };

        var p = new StackPanel { Margin = new Thickness(18) };
        p.Children.Add(Line(conflicts.Count > 0 ? T("Some Expanding Fronts settings conflict with SWGB Modern:")
            : ownSize ? T("Expanding Fronts is using its own resolution.") : T("Your Expanding Fronts settings work with SWGB Modern."), null, FontWeights.SemiBold));
        if (ownSize) p.Children.Add(Line(F($"Your resolution ({resolution}) from the Display tab isn't used, and you can zoom in but not out. SWGB Modern can change EF's settings so that yours apply."), "Muted", null, 4));
        foreach (var c in conflicts)
        {
            p.Children.Add(Line("•  " + c.Title, "Accent", FontWeights.SemiBold, 10));
            p.Children.Add(Line(c.Why, "Muted", null, 2));
        }
        p.Children.Add(Line(T("What would you like to do?"), null, FontWeights.SemiBold, 16));
        void Option(EfPreset v, string title, string text)
        {
            var body = new StackPanel();
            body.Children.Add(Line(title));
            body.Children.Add(Line(text, "Muted"));
            var r = new RadioButton { Content = body, GroupName = "ef", IsChecked = v == Preset, Margin = new Thickness(0, 8, 0, 0), Foreground = Foreground };
            r.Checked += (_, _) => Preset = v;
            p.Children.Add(r);
        }
        if (conflicts.Count == 0) Preset = EfPreset.Widescreen;
        if (conflicts.Count > 0) Option(EfPreset.Fix, T("Fix the conflicts only (recommended)"), T("Your other settings won't change."));
        Option(EfPreset.Widescreen, ownSize ? T("Use my resolution and zoom from SWGB Modern, at 60 fps") : T("Widescreen and zoom at 60 fps"), F($"Fixes any conflicts, turns on 60 FPS in EF and turns off its resolution patch. SWGB Modern then sets the resolution ({resolution}), and its zoom setting works in EF too."));
        Option(EfPreset.EfText, T("Use EF's text rendering"), T("Turns on Alternative Text Rendering in EF and turns off HD text in SWGB Modern for all games."));
        p.Children.Add(Line(T("This changes the settings in EF's Configurator for every copy of Expanding Fronts on this PC. To undo it, click 'EF settings...' on the Play tab."), "Muted", null, 14));

        var row = new StackPanel { Orientation = Orientation.Horizontal, HorizontalAlignment = HorizontalAlignment.Right, Margin = new Thickness(0, 16, 0, 0) };
        void Add(string text, EfAnswer a, bool main = false, bool cancel = false)
        {
            var b = new Button { Content = text, IsDefault = main, IsCancel = cancel };
            b.Click += (_, _) => { Answer = a; DialogResult = a != EfAnswer.Cancel; };
            row.Children.Add(b);
        }
        Add(starting ? T("Apply and play") : T("Apply"), EfAnswer.Apply, main: true);
        if (starting) Add(ownSize && conflicts.Count == 0 ? T("Keep EF's resolution") : T("Play without changes"), EfAnswer.Leave);
        if (canUndo && !starting) Add(T("Restore previous settings"), EfAnswer.Undo);
        Add(T("Cancel"), EfAnswer.Cancel, cancel: true);
        p.Children.Add(row);
        Content = p;
    }
}

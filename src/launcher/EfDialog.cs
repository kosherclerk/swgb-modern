using Avalonia;
using Avalonia.Controls;
using SWGBModern.Core;

namespace SWGBModern;

public enum EfAnswer { Cancel, Apply, Leave, Undo }

/// <summary>Shows what in Expanding Fronts' settings clashes with this mod and offers presets.</summary>
public sealed class EfDialog : LauncherDialog
{
    public EfAnswer Answer { get; private set; } = EfAnswer.Cancel;
    public EfPreset Preset { get; private set; } = EfPreset.Fix;

    public EfDialog(List<EfConflict> conflicts, string resolution, bool starting, bool canUndo, bool ownSize = false) : base(T("Expanding Fronts settings"), 600)
    {
        var p = new StackPanel { Margin = new Thickness(18) };
        p.Children.Add(Line(conflicts.Count > 0 ? T("Some Expanding Fronts settings conflict with SWGB Modern:")
            : ownSize ? T("Expanding Fronts is using its own resolution.") : T("Your Expanding Fronts settings work with SWGB Modern."), bold: true));
        if (ownSize) p.Children.Add(Line(F($"Your resolution ({resolution}) from the Display tab isn't used, and you can zoom in but not out. SWGB Modern can change EF's settings so that yours apply."), "Muted", 4));
        foreach (var c in conflicts)
        {
            p.Children.Add(Line("•  " + c.Title, "Accent", 10, true));
            p.Children.Add(Line(c.Why, "Muted", 2));
        }
        p.Children.Add(Line(T("What would you like to do?"), above: 16, bold: true));
        void Option(EfPreset v, string title, string text)
        {
            var body = new StackPanel();
            body.Children.Add(Line(title));
            body.Children.Add(Line(text, "Muted"));
            var r = new RadioButton { Content = body, GroupName = "ef", IsChecked = v == Preset, Margin = new Thickness(0, 8, 0, 0) };
            r.IsCheckedChanged += (_, _) => { if (r.IsChecked == true) Preset = v; };
            p.Children.Add(r);
        }
        if (conflicts.Count == 0) Preset = EfPreset.Widescreen;
        if (conflicts.Count > 0) Option(EfPreset.Fix, T("Fix the conflicts only (recommended)"), T("Your other settings won't change."));
        Option(EfPreset.Widescreen, ownSize ? T("Use my resolution and zoom from SWGB Modern, at 60 fps") : T("Widescreen and zoom at 60 fps"), F($"Fixes any conflicts, turns on 60 FPS in EF and turns off its resolution patch. SWGB Modern then sets the resolution ({resolution}), and its zoom setting works in EF too."));
        Option(EfPreset.EfText, T("Use EF's text rendering"), T("Turns on Alternative Text Rendering in EF and turns off HD text in SWGB Modern for all games."));
        p.Children.Add(Line(T("This changes the settings in EF's Configurator for every copy of Expanding Fronts on this PC. To undo it, click 'EF settings...' on the Play tab."), "Muted", 14));

        var row = Row();
        void Add(string text, EfAnswer a, bool main = false) => row.Children.Add(Button(text, () => { Answer = a; Close(); }, main));
        Add(starting ? T("Apply and play") : T("Apply"), EfAnswer.Apply, main: true);
        if (starting) Add(ownSize && conflicts.Count == 0 ? T("Keep EF's resolution") : T("Play without changes"), EfAnswer.Leave);
        if (canUndo && !starting) Add(T("Restore previous settings"), EfAnswer.Undo);
        Add(T("Cancel"), EfAnswer.Cancel);
        p.Children.Add(row);
        Content = p;
    }
}

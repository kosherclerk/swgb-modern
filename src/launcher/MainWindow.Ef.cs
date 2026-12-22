using System.IO;
using System.Windows;
using SWGBModern.Core;

namespace SWGBModern;

// Expanding Fronts' own settings: checked before it starts, and on request.
public partial class MainWindow
{
    private void EfSettings_Click(object sender, RoutedEventArgs e) => CheckEf(starting: false);

    /// <summary>False: do not start the game.</summary>
    private bool CheckEf(bool starting)
    {
        if (!_vm.IsExpandingFronts || _vm.ActiveDir is not { } dir) return true;
        try
        {
            var ef = new EfSettings(dir);
            var conflicts = ef.Conflicts(_vm.HdText);
            if (starting && conflicts.Count == 0) return true;
            var (w, h) = _vm.EffectiveResolution();
            var dlg = new EfDialog(this, conflicts, $"{w}x{h}", starting, _vm.Prefs.EfBefore is { Count: > 0 });
            dlg.ShowDialog();
            switch (dlg.Answer)
            {
                case EfAnswer.Cancel: return false;
                case EfAnswer.Leave: return true;
                case EfAnswer.Undo:
                    ef.Write(_vm.Prefs.EfBefore!);
                    _vm.Prefs.EfBefore = null;
                    _vm.Status = "The previous Expanding Fronts settings were restored.";
                    break;
                case EfAnswer.Apply:
                    var old = ef.Apply(dlg.Preset, _vm.HdText, w, h);
                    var kept = _vm.Prefs.EfBefore ??= new();
                    foreach (var (n, v) in old) kept.TryAdd(n, v);      // the player's own values, not those of an earlier preset
                    if (dlg.Preset == EfPreset.EfText) _vm.HdText = false;
                    _vm.Status = "The Expanding Fronts settings were changed.";
                    break;
            }
            _vm.SaveAll();
            return true;
        }
        catch (Exception ex) when (ex is IOException or UnauthorizedAccessException or System.Security.SecurityException)
        {
            Error("Could not check the Expanding Fronts settings", ex);
            return true;
        }
    }
}

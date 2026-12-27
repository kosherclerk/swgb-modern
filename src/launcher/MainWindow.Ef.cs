using System.IO;
using Avalonia.Interactivity;
using SWGBModern.Core;

namespace SWGBModern;

// Expanding Fronts' own settings: checked before it starts, and on request.
public partial class MainWindow
{
    private async void EfSettings_Click(object? sender, RoutedEventArgs e) => await CheckEf(starting: false);

    /// <summary>False: do not start the game.</summary>
    private async Task<bool> CheckEf(bool starting)
    {
        if (!_vm.IsExpandingFronts || _vm.ActiveDir is not { } dir) return true;
        try
        {
            var ef = new EfSettings(dir);
            bool picture = _vm.PictureOnly;
            if (starting && picture && _vm.Prefs.EfBefore is { Count: > 0 } before)
            {
                // EF as its player had set it up. Its Window Mode stays off, because the game would close.
                await Task.Run(() => ef.Write(before.Where(v => v.Key != EfSettings.WindowMode).ToDictionary()));
                _vm.Prefs.EfBefore = null;
                _vm.Prefs.EfOwnResolution = false;      // back to "Everything": asked again
                LauncherLog.Write("EF's own settings restored: " + ef.Describe());
            }
            var conflicts = ef.Conflicts(_vm.HdText && !picture);
            // the settings of the Display tab don't reach EF: ask once whether they should
            bool ownSize = ef.OwnResolution && _vm.EnhWidescreen && !picture;
            if (starting && conflicts.Count == 0 && (!ownSize || _vm.Prefs.EfOwnResolution)) return true;
            var (w, h) = _vm.EffectiveResolution();
            var dlg = new EfDialog(conflicts, $"{w}x{h}", starting, _vm.Prefs.EfBefore is { Count: > 0 }, ownSize);
            await dlg.ShowDialog(this);
            switch (dlg.Answer)
            {
                case EfAnswer.Cancel: return false;
                case EfAnswer.Leave: if (ownSize) _vm.Prefs.EfOwnResolution = true; return true;
                case EfAnswer.Undo:
                    await Task.Run(() => ef.Write(_vm.Prefs.EfBefore!));
                    _vm.Prefs.EfBefore = null;
                    _vm.Prefs.EfOwnResolution = ef.OwnResolution;
                    _vm.Status = T("The previous Expanding Fronts settings were restored.");
                    break;
                case EfAnswer.Apply:
                    if (ownSize) _vm.Prefs.EfOwnResolution = dlg.Preset != EfPreset.Widescreen;
                    bool hd = _vm.HdText;
                    var old = await Task.Run(() => ef.Apply(dlg.Preset, hd));
                    var kept = _vm.Prefs.EfBefore ??= new();
                    foreach (var (n, v) in old) kept.TryAdd(n, v);      // the player's own values, not those of an earlier preset
                    if (dlg.Preset == EfPreset.EfText) _vm.HdText = false;
                    _vm.Status = T("The Expanding Fronts settings were changed.");
                    break;
            }
            _vm.SaveAll();
            return true;
        }
        catch (Exception ex) when (ex is IOException or UnauthorizedAccessException or System.Security.SecurityException or InvalidOperationException)
        {
            await Error(T("Could not check the Expanding Fronts settings"), ex);
            return true;
        }
    }
}

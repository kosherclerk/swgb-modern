using System.IO;
using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Interactivity;
using Avalonia.VisualTree;
using SWGBModern.Core;

namespace SWGBModern;

// The Mods tab.
public partial class MainWindow
{
    private CancellationTokenSource? _modStop;

    private void GameList_DoubleClick(object? sender, TappedEventArgs e)
    {
        if ((e.Source as Avalonia.Visual)?.FindAncestorOfType<ListBoxItem>(true) != null) Play_Click(sender, e);
    }

    private void ModOpen_Click(object? sender, RoutedEventArgs e) { if (_vm.ActiveDir != null) Shell(_vm.ActiveDir); }
    private void ModCancel_Click(object? sender, RoutedEventArgs e) => _modStop?.Cancel();

    private async void ModsFolder_Click(object? sender, RoutedEventArgs e)
    {
        if (await ChooseFolder(T("Select a folder for your mods")) is not { } folder) return;
        if (Inside(folder, _vm.GameDir)) { await MessageDialog.Show(this, T("Select a folder outside the game folder.")); return; }
        _vm.Prefs.ModsFolder = folder;
        _vm.ModsFolderChanged();
        await Save();
    }

    private static bool Inside(string folder, string? parent) =>
        parent != null && (Whole(folder) + Path.DirectorySeparatorChar).StartsWith(Whole(parent) + Path.DirectorySeparatorChar, StringComparison.OrdinalIgnoreCase);
    private static string Whole(string folder) => Path.TrimEndingDirectorySeparator(Path.GetFullPath(folder));

    /// <summary>Asks for the mod's folder and looks what is in it.</summary>
    private async Task<ModSource?> ChooseSource()
    {
        if (await ChooseFolder(T("Select the folder with the extracted mod files")) is not { } folder) return null;
        _vm.Status = T("Checking the files...");
        try
        {
            var s = await Task.Run(() => ModLibrary.Inspect(folder));
            _vm.Status = "";
            if (s == null) await MessageDialog.Show(this, T("No mod files were found in this folder. It should contain .dat or .drs files, or folders such as Data, AI or Campaign.\n\nIf the mod came as an archive, extract it first."));
            return s;
        }
        catch (Exception ex) when (ex is IOException or UnauthorizedAccessException) { _vm.Status = ""; await Error(T("Could not read the folder"), ex); return null; }
    }

    private static string Summary(ModSource s)
    {
        string List(List<string> l, int n = 6) => string.Join("\n", l.Take(n).Select(x => "    " + x)) + (l.Count > n ? F($"\n    ... and {l.Count - n} more") : "");
        var t = F($"Files: {s.Files.Count}, {s.Bytes / 1e6:0} MB, from\n    {s.Root}");
        if (s.Target != "") t += F($"\n\nThey will be copied to the {s.Target} folder.");
        if (s.Problems.Count > 0) t += T("\n\nThese files probably won't work:\n") + List(s.Problems);
        if (s.Programs.Count > 0) t += T("\n\nThis mod contains programs that will run on your PC. Only continue if you trust the source:\n") + List(s.Programs);
        return t;
    }

    private async void ModAdd_Click(object? sender, RoutedEventArgs e)
    {
        if (_vm.GameDir == null) { await MessageDialog.Show(this, T("Select the game folder on the Play tab first.")); return; }
        if (await ChooseSource() is not { } source) return;
        var library = _vm.Mods;
        var name = source.SuggestedName;
        for (int i = 2; Directory.Exists(Path.Combine(library.Folder, name)); i++) name = $"{source.SuggestedName} {i}";
        if (await new ModDialog(_vm.ModPrograms, source.Runs, Summary(source), name, library).ShowDialog<ModDialog.Choice?>(this) is not { } mod) return;
        var (chosen, runs) = (mod.Name, mod.Runs);
        var game = _vm.GameDir;
        await ModWork(F($"Creating {chosen}..."), F($"{chosen} is ready. Click Play to start it."), (p, stop) =>
        {
            library.Create(game, chosen, source, runs, p, stop);
            return "mod:" + chosen;
        });
    }

    private async void ModFiles_Click(object? sender, RoutedEventArgs e)
    {
        if (_vm.SelectedGame?.Mod is not { } mod || await ChooseSource() is not { } source) return;
        if (await MessageDialog.Show(this, F($"Add these files to {mod.Name}? Existing files with the same name will be replaced.\n\n{Summary(source)}"), buttons: Buttons.OkCancel) != Answer.Ok) return;
        await ModWork(F($"Adding files to {mod.Name}..."), F($"The files were added to {mod.Name}."), (p, stop) => { _vm.Mods.Add(mod, source, p, stop); return "mod:" + mod.Name; });
    }

    private async Task ModWork(string doing, string done, Func<IProgress<double>, CancellationToken, string> work)
    {
        var before = _vm.SelectedGame?.Key ?? "";
        _modStop = new CancellationTokenSource();
        _vm.ModProgress = 0;
        _vm.ModBusy = true;
        _vm.Status = doing;
        double shown = 0;
        IProgress<double> show = new Progress<double>(v => _vm.ModProgress = v);
        var progress = new Throttle(v => { if (v - shown >= .005 || v >= 1) { shown = v; show.Report(v); } });
        try
        {
            var stop = _modStop.Token;
            var select = await Task.Run(() => work(progress, stop));
            _vm.RefreshGames(select);
            _vm.SaveAll();
            _vm.Status = done;
        }
        catch (OperationCanceledException) { _vm.RefreshGames(before); _vm.Status = T("Canceled."); }
        catch (Exception ex) { _vm.RefreshGames(before); _vm.Status = T("Copying failed."); await Error(T("Could not copy the mod"), ex); }
        finally { _vm.ModBusy = false; _modStop = null; }
    }

    private sealed class Throttle(Action<double> report) : IProgress<double> { public void Report(double value) => report(value); }

    private async void ModRemove_Click(object? sender, RoutedEventArgs e)
    {
        if (_vm.SelectedGame?.Mod is not { } mod) return;
        if (await MessageDialog.Show(this, F($"Move {mod.Name} and its saved games to the Recycle Bin?\n\n{mod.Dir}\n\nYour original game won't be affected."), buttons: Buttons.OkCancel) != Answer.Ok) return;
        try { await Task.Run(() => _vm.Mods.Remove(mod)); _vm.Status = F($"{mod.Name} was removed."); }
        catch (OperationCanceledException) { _vm.Status = T("Canceled."); }
        catch (Exception ex) { await Error(T("Could not remove the mod. Make sure it isn't running."), ex); }
        _vm.RefreshGames(_vm.SelectedGame?.Key ?? "");
    }
}

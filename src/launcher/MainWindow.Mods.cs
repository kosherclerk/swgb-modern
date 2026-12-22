using System.IO;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Media;
using Microsoft.Win32;
using SWGBModern.Core;

namespace SWGBModern;

// The Mods tab.
public partial class MainWindow
{
    private CancellationTokenSource? _modStop;

    private void GameList_DoubleClick(object sender, System.Windows.Input.MouseButtonEventArgs e)
    {
        if (ItemsControl.ContainerFromElement(GameList, (DependencyObject)e.OriginalSource) is ListBoxItem) Play_Click(sender, e);
    }

    private void ModOpen_Click(object sender, RoutedEventArgs e) { if (_vm.ActiveDir != null) Shell(_vm.ActiveDir); }
    private void ModCancel_Click(object sender, RoutedEventArgs e) => _modStop?.Cancel();

    private void ModsFolder_Click(object sender, RoutedEventArgs e)
    {
        var dlg = new OpenFolderDialog { Title = "Folder for mods" };
        if (dlg.ShowDialog(this) != true) return;
        if (Inside(dlg.FolderName, _vm.GameDir)) { MessageBox.Show(this, "Choose a folder outside the game's own folder.", "SWGB Modern"); return; }
        _vm.Prefs.ModsFolder = dlg.FolderName;
        _vm.ModsFolderChanged();
        _vm.SaveAll();
    }

    private static bool Inside(string folder, string? parent) =>
        parent != null && (Path.GetFullPath(folder).TrimEnd('\\') + "\\").StartsWith(Path.GetFullPath(parent).TrimEnd('\\') + "\\", StringComparison.OrdinalIgnoreCase);

    /// <summary>Asks for the mod's folder and looks what is in it.</summary>
    private async Task<ModSource?> ChooseSource()
    {
        var dlg = new OpenFolderDialog { Title = "Select the folder with the mod's files (unpack it first)" };
        if (dlg.ShowDialog(this) != true) return null;
        _vm.Status = "Looking at the files...";
        try
        {
            var s = await Task.Run(() => ModLibrary.Inspect(dlg.FolderName));
            _vm.Status = "";
            if (s == null) MessageBox.Show(this, "No game files found there: neither folders like the game's (Data, AI, Campaign...) nor .dat or .drs files.\n\nIf the mod comes as an archive, unpack it first.", "SWGB Modern");
            return s;
        }
        catch (Exception ex) when (ex is IOException or UnauthorizedAccessException) { _vm.Status = ""; Error("Could not read the folder", ex); return null; }
    }

    private static string Summary(ModSource s)
    {
        string List(List<string> l, int n = 6) => string.Join("\n", l.Take(n).Select(x => "    " + x)) + (l.Count > n ? $"\n    ... and {l.Count - n} more" : "");
        var t = $"{s.Files.Count} file{(s.Files.Count == 1 ? "" : "s")}, {s.Bytes / 1e6:0} MB, from\n    {s.Root}";
        if (s.Target != "") t += $"\n\nThey go into the game's {s.Target} folder.";
        if (s.Problems.Count > 0) t += "\n\nThese files will probably not work:\n" + List(s.Problems);
        if (s.Programs.Count > 0) t += "\n\nThe mod brings programs that will run on your computer. Continue only if you trust where it comes from:\n" + List(s.Programs);
        return t;
    }

    private async void ModAdd_Click(object sender, RoutedEventArgs e)
    {
        if (_vm.GameDir == null) { MessageBox.Show(this, "Choose the game folder first (Play tab).", "SWGB Modern"); return; }
        if (await ChooseSource() is not { } source) return;
        var library = _vm.Mods;
        var name = source.SuggestedName;
        for (int i = 2; Directory.Exists(Path.Combine(library.Folder, name)); i++) name = $"{source.SuggestedName} {i}";
        if (AskMod(source, name, library) is not var (chosen, runs)) return;
        var game = _vm.GameDir;
        await ModWork($"Creating {chosen}...", $"{chosen} is ready. Press Play to start it.", (p, stop) =>
        {
            library.Create(game, chosen, source, runs, p, stop);
            return "mod:" + chosen;
        });
    }

    private async void ModFiles_Click(object sender, RoutedEventArgs e)
    {
        if (_vm.SelectedGame?.Mod is not { } mod || await ChooseSource() is not { } source) return;
        if (MessageBox.Show(this, $"Copy these files into {mod.Name}? Files with the same name there are replaced.\n\n{Summary(source)}", "SWGB Modern",
                            MessageBoxButton.OKCancel, source.Problems.Count > 0 ? MessageBoxImage.Warning : MessageBoxImage.Question) != MessageBoxResult.OK) return;
        await ModWork($"Copying into {mod.Name}...", $"Files added to {mod.Name}.", (p, stop) => { _vm.Mods.Add(mod, source, p, stop); return "mod:" + mod.Name; });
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
        catch (OperationCanceledException) { _vm.RefreshGames(before); _vm.Status = "Cancelled."; }
        catch (Exception ex) { _vm.RefreshGames(before); _vm.Status = "Not finished."; Error("Could not copy the mod", ex); }
        finally { _vm.ModBusy = false; _modStop = null; }
    }

    private sealed class Throttle(Action<double> report) : IProgress<double> { public void Report(double value) => report(value); }

    private void ModRemove_Click(object sender, RoutedEventArgs e)
    {
        if (_vm.SelectedGame?.Mod is not { } mod) return;
        if (MessageBox.Show(this, $"Move {mod.Name} to the recycle bin? Its saved games go with it:\n\n{mod.Dir}\n\nThe original game is not touched.", "SWGB Modern",
                            MessageBoxButton.OKCancel, MessageBoxImage.Question) != MessageBoxResult.OK) return;
        try { _vm.Mods.Remove(mod); _vm.Status = $"{mod.Name} removed."; }
        catch (OperationCanceledException) { _vm.Status = "Cancelled."; }
        catch (Exception ex) { Error("Could not remove the mod (is it running?)", ex); }
        _vm.RefreshGames(_vm.SelectedGame?.Key ?? "");
    }

    /// <summary>Name and program of a new mod, with what was found in its folder.</summary>
    private (string Name, GameVariant Runs)? AskMod(ModSource source, string name, ModLibrary library)
    {
        var box = new TextBox { Text = name, Margin = new Thickness(0, 4, 0, 12) };
        var runs = new ComboBox { ItemsSource = _vm.ModPrograms, SelectedValuePath = "Value", SelectedValue = source.Runs, Margin = new Thickness(0, 4, 0, 12) };
        var wrong = new TextBlock { Foreground = (Brush)FindResource("Accent"), TextWrapping = TextWrapping.Wrap };
        var create = new Button { Content = "Create", IsDefault = true };
        var cancel = new Button { Content = "Cancel", IsCancel = true };
        var buttons = new StackPanel { Orientation = Orientation.Horizontal, HorizontalAlignment = HorizontalAlignment.Right, Margin = new Thickness(0, 12, 0, 0) };
        buttons.Children.Add(create); buttons.Children.Add(cancel);
        var panel = new StackPanel { Margin = new Thickness(16) };
        foreach (var c in new UIElement[]
                 {
                     new TextBlock { Text = "Name" }, box, new TextBlock { Text = "Program it runs" }, runs,
                     new TextBlock { Text = Summary(source), TextWrapping = TextWrapping.Wrap }, wrong, buttons,
                 }) panel.Children.Add(c);
        var dlg = new Window
        {
            Title = "Add a mod", Owner = this, Content = panel, Width = 560, SizeToContent = SizeToContent.Height,
            WindowStartupLocation = WindowStartupLocation.CenterOwner, ResizeMode = ResizeMode.NoResize, Background = Background, Foreground = Foreground,
        };
        void Check() { wrong.Text = library.NameProblem(box.Text) ?? ""; create.IsEnabled = wrong.Text == ""; }
        box.TextChanged += (_, _) => Check();
        Check();
        create.Click += (_, _) => dlg.DialogResult = true;
        return dlg.ShowDialog() == true ? (box.Text.Trim(), (GameVariant)runs.SelectedValue) : null;
    }
}

using System.Diagnostics;
using System.IO;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Interactivity;
using Avalonia.Platform.Storage;
using SWGBModern.Core;

namespace SWGBModern;

// Bug reports and the older versions of saved games.
public partial class MainWindow
{
    private async void Report_Click(object? sender, RoutedEventArgs e)
    {
        if (_vm.GameDir is not { } dir) { await Show(T("Select the game folder first.")); return; }
        var ask = new ReportDialog(BugReport.LatestDump(dir), BugReport.LatestCapture(dir));
        if (!await ask.ShowDialog<bool>(this)) return;
        var save = await StorageProvider.SaveFilePickerAsync(new FilePickerSaveOptions
        {
            Title = T("Save the bug report"), FileTypeChoices = [new("ZIP") { Patterns = ["*.zip"], MimeTypes = ["application/zip"] }], DefaultExtension = "zip",
            SuggestedFileName = $"SWGBModern report {DateTime.Now:yyyy-MM-dd HH.mm}.zip",
            SuggestedStartLocation = await StorageProvider.TryGetWellKnownFolderAsync(WellKnownFolder.Desktop),
        });
        if (save?.TryGetLocalPath() is not { } file) return;
        try
        {
            _vm.SaveAll();
            _vm.Status = T("Creating the bug report...");
            var facts = _vm.Facts(); var exe = _vm.SelectedGame?.ExePath;
            await Task.Run(() => BugReport.Create(file, dir, exe, facts, ask.Dump, ask.Capture));
            _vm.Status = T("The bug report was saved. Attach the file when you report the problem.");
            if (OperatingSystem.IsWindows()) { using var p = Process.Start("explorer.exe", $"/select,\"{file}\""); }
            else Shell(Path.GetDirectoryName(file)!);
        }
        catch (Exception ex) { _vm.Status = T("Could not create the bug report."); await Error(T("Could not create the bug report"), ex); }
    }

    private async void SaveBackups_Click(object? sender, RoutedEventArgs e)
    {
        if (_vm.SelectedGame is not { } game) return;
        try { await new SavesDialog(game).ShowDialog(this); }
        catch (Exception ex) when (ex is IOException or UnauthorizedAccessException) { await FileError(T("Could not read the saved games"), ex); }
    }

    internal async Task<bool> RestoreSave(SaveVersion v)
    {
        try
        {
            SaveBackups.Restore(v);
            _vm.Status = F($"{v.Name} was restored. In the game, load it as usual.");
            return true;
        }
        catch (Exception ex) when (ex is IOException or UnauthorizedAccessException) { await FileError(T("Could not restore the saved game"), ex); return false; }
    }
}

/// <summary>Says what a bug report holds and asks about the parts that may show more than the player wants.</summary>
public sealed class ReportDialog : LauncherDialog
{
    public FileInfo? Dump { get; private set; }
    public DirectoryInfo? Capture { get; private set; }

    public ReportDialog(FileInfo? dump, DirectoryInfo? capture) : base(T("Create a bug report"), 560)
    {
        var p = new StackPanel { Margin = new Thickness(18) };
        p.Children.Add(Line(T("This saves one ZIP file with the logs, your settings and details about your PC: the system version, processor, graphics card and the versions of the game files. Your user name, the PC's name and e-mail addresses are removed. Nothing is sent anywhere.")));
        CheckBox? Option(string text, string hint)
        {
            var c = new CheckBox { Content = text, Margin = new Thickness(0, 12, 0, 0) };
            p.Children.Add(c);
            var h = Line(hint, "Muted"); h.Margin = new Thickness(22, 0, 0, 0); p.Children.Add(h);
            return c;
        }
        var withDump = dump == null ? null : Option(F($"Include the latest crash dump ({dump.LastWriteTime:g}, {dump.Length / 1e6:0} MB)"),
            T("Helps to find the cause of a crash. The file is a copy of parts of the game's memory, which may include your player name, chat messages and folder names."));
        var size = capture?.EnumerateFiles("*", SearchOption.AllDirectories).Sum(f => f.Length) ?? 0;
        var withCapture = capture == null ? null : Option(F($"Include the latest capture ({capture.LastWriteTime:g}, {size / 1e6:0} MB)"),
            T("The video and pictures you saved with the capture key."));
        p.Children.Add(Line(T("If you can make the problem happen again, turn on diagnostics on the Updates tab first and then repeat it. The log will contain more details."), "Muted", 14));

        p.Children.Add(Row(
            Button(T("Create..."), () => { Dump = withDump?.IsChecked == true ? dump : null; Capture = withCapture?.IsChecked == true ? capture : null; Close(true); }, main: true),
            Button(T("Cancel"), Close)));
        Content = p;
    }
}

/// <summary>The kept versions of the selected game's saves, and a button that puts one back.</summary>
public sealed class SavesDialog : LauncherDialog
{
    public SavesDialog(GameExecutable game) : base(F($"Saved game backups: {game.Name}"), 640)
    {
        var p = new StackPanel { Margin = new Thickness(18) };
        p.Children.Add(Line(T("When you save over an existing game, the older version is kept here. Restoring one also keeps the version it replaces."), "Muted"));
        var list = new ListBox { Height = 300, Margin = new Thickness(0, 12, 0, 0) };
        var none = Line(T("There are no backups yet."), above: 12);
        var restore = new Button { Content = T("Restore"), IsEnabled = false };
        void Fill()
        {
            list.Items.Clear();
            foreach (var v in SaveBackups.List(game.Dir))
            {
                var row = new StackPanel();
                row.Children.Add(new TextBlock { Text = v.Multiplayer ? F($"{v.Name} (multiplayer)") : v.Name });
                row.Children.Add(new TextBlock { Text = F($"saved {v.Saved:g}, {v.Size / 1024.0:0} KB"), Foreground = Of("Muted"), FontSize = 12 });
                list.Items.Add(new ListBoxItem { Content = row, Tag = v });
            }
            list.IsVisible = list.Items.Count > 0;
            none.IsVisible = !list.IsVisible;
        }
        list.SelectionChanged += (_, _) => restore.IsEnabled = list.SelectedItem != null;
        restore.Click += async (_, _) =>
        {
            if ((list.SelectedItem as ListBoxItem)?.Tag is not SaveVersion v) return;
            if (await MessageDialog.Show(this, F($"Replace the saved game {v.Name} with the version from {v.Saved:g}?"), buttons: Buttons.OkCancel) != Answer.Ok) return;
            if (Owner is MainWindow main && await main.RestoreSave(v)) Fill();
        };
        p.Children.Add(list); p.Children.Add(none); p.Children.Add(Row(restore, Button(T("Close"), Close)));
        Content = p;
        Fill();
    }
}

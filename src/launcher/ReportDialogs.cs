using System.Diagnostics;
using System.IO;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Media;
using Microsoft.Win32;
using SWGBModern.Core;

namespace SWGBModern;

// Bug reports and the older versions of saved games.
public partial class MainWindow
{
    private async void Report_Click(object sender, RoutedEventArgs e)
    {
        if (_vm.GameDir is not { } dir) { Show(T("Select the game folder first.")); return; }
        var ask = new ReportDialog(this, BugReport.LatestDump(dir), BugReport.LatestCapture(dir));
        if (ask.ShowDialog() != true) return;
        var save = new SaveFileDialog
        {
            Title = T("Save the bug report"), Filter = "ZIP|*.zip", FileName = $"SWGBModern report {DateTime.Now:yyyy-MM-dd HH.mm}.zip",
            InitialDirectory = Environment.GetFolderPath(Environment.SpecialFolder.DesktopDirectory),
        };
        if (save.ShowDialog(this) != true) return;
        try
        {
            _vm.SaveAll();
            _vm.Status = T("Creating the bug report...");
            var facts = _vm.Facts(); var exe = _vm.SelectedGame?.ExePath;
            await Task.Run(() => BugReport.Create(save.FileName, dir, exe, facts, ask.Dump, ask.Capture));
            _vm.Status = T("The bug report was saved. Attach the file when you report the problem.");
            using var p = Process.Start("explorer.exe", $"/select,\"{save.FileName}\"");
        }
        catch (Exception ex) { _vm.Status = T("Could not create the bug report."); Error(T("Could not create the bug report"), ex); }
    }

    private void SaveBackups_Click(object sender, RoutedEventArgs e)
    {
        if (_vm.SelectedGame is not { } game) return;
        try { new SavesDialog(this, game).ShowDialog(); }
        catch (Exception ex) when (ex is IOException or UnauthorizedAccessException) { FileError(T("Could not read the saved games"), ex); }
    }

    internal bool RestoreSave(SaveVersion v)
    {
        try
        {
            SaveBackups.Restore(v);
            _vm.Status = F($"{v.Name} was restored. In the game, load it as usual.");
            return true;
        }
        catch (Exception ex) when (ex is IOException or UnauthorizedAccessException) { FileError(T("Could not restore the saved game"), ex); return false; }
    }
}

/// <summary>A window in the launcher's colors.</summary>
public abstract class LauncherDialog : Window
{
    protected static Brush Of(string key) => (Brush)Application.Current.FindResource(key);
    protected static TextBlock Line(string s, string brush = "Text", double above = 0) =>
        new() { Text = s, TextWrapping = TextWrapping.Wrap, Foreground = Of(brush), Margin = new Thickness(0, above, 0, 0) };

    protected LauncherDialog(Window? owner, string title, double width)
    {
        Title = title; Width = width; SizeToContent = SizeToContent.Height; ResizeMode = ResizeMode.NoResize;
        Background = Of("Bg"); Foreground = Of("Text"); FontSize = 13;
        if (owner == null) return;
        FontFamily = owner.FontFamily;
        if (owner.IsVisible) { Owner = owner; WindowStartupLocation = WindowStartupLocation.CenterOwner; }
    }
}

/// <summary>Says what a bug report holds and asks about the parts that may show more than the player wants.</summary>
public sealed class ReportDialog : LauncherDialog
{
    public FileInfo? Dump { get; private set; }
    public DirectoryInfo? Capture { get; private set; }

    public ReportDialog(Window? owner, FileInfo? dump, DirectoryInfo? capture) : base(owner, T("Create a bug report"), 560)
    {
        var p = new StackPanel { Margin = new Thickness(18) };
        p.Children.Add(Line(T("This saves one ZIP file with the logs, your settings and details about your PC: the Windows version, processor, graphics card and the versions of the game files. Your Windows user name, the PC's name and e-mail addresses are removed. Nothing is sent anywhere.")));
        CheckBox? Option(string text, string hint)
        {
            var c = new CheckBox { Content = text, Margin = new Thickness(0, 12, 0, 0) };
            p.Children.Add(c);
            var h = Line(hint, "Muted"); h.Margin = new Thickness(22, 0, 0, 0); p.Children.Add(h);
            return c;
        }
        var withDump = dump == null ? null : Option(F($"Include the latest crash dump ({dump.LastWriteTime:g}, {dump.Length / 1e6:0} MB)"),
            T("Helps to find a crash. It is a copy of parts of the game's memory, which may include your player name, chat messages and folder names."));
        var size = capture?.EnumerateFiles("*", SearchOption.AllDirectories).Sum(f => f.Length) ?? 0;
        var withCapture = capture == null ? null : Option(F($"Include the latest capture ({capture.LastWriteTime:g}, {size / 1e6:0} MB)"),
            T("The video and pictures you saved with the capture key."));
        p.Children.Add(Line(T("If the problem can be repeated, turn on diagnostics on the Updates tab and repeat it first. The log then contains more details."), "Muted", 14));

        var row = new StackPanel { Orientation = Orientation.Horizontal, HorizontalAlignment = HorizontalAlignment.Right, Margin = new Thickness(0, 16, 0, 0) };
        var create = new Button { Content = T("Create..."), IsDefault = true };
        create.Click += (_, _) => { Dump = withDump?.IsChecked == true ? dump : null; Capture = withCapture?.IsChecked == true ? capture : null; DialogResult = true; };
        row.Children.Add(create); row.Children.Add(new Button { Content = T("Cancel"), IsCancel = true });
        p.Children.Add(row);
        Content = p;
    }
}

/// <summary>The kept versions of the selected game's saves, and a button that puts one back.</summary>
public sealed class SavesDialog : LauncherDialog
{
    public SavesDialog(Window? owner, GameExecutable game) : base(owner, F($"Saved game backups: {game.Name}"), 640)
    {
        var p = new StackPanel { Margin = new Thickness(18) };
        p.Children.Add(Line(T("When you save over an existing game, the older version is kept here. Restoring one also keeps the version it replaces."), "Muted"));
        var list = new ListBox { Height = 300, Margin = new Thickness(0, 12, 0, 0), Background = Of("Panel"), Foreground = Foreground, BorderBrush = Of("Line"), HorizontalContentAlignment = HorizontalAlignment.Stretch };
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
            list.Visibility = list.Items.Count > 0 ? Visibility.Visible : Visibility.Collapsed;
            none.Visibility = list.Items.Count > 0 ? Visibility.Collapsed : Visibility.Visible;
        }
        list.SelectionChanged += (_, _) => restore.IsEnabled = list.SelectedItem != null;
        restore.Click += (_, _) =>
        {
            if ((list.SelectedItem as ListBoxItem)?.Tag is not SaveVersion v) return;
            if (MessageBox.Show(this, F($"Replace the saved game {v.Name} with the version from {v.Saved:g}?"), "SWGB Modern", MessageBoxButton.OKCancel, MessageBoxImage.Question) != MessageBoxResult.OK) return;
            if ((Owner as MainWindow)?.RestoreSave(v) == true) Fill();
        };
        var buttons = new StackPanel { Orientation = Orientation.Horizontal, HorizontalAlignment = HorizontalAlignment.Right, Margin = new Thickness(0, 14, 0, 0) };
        buttons.Children.Add(restore); buttons.Children.Add(new Button { Content = T("Close"), IsCancel = true });
        p.Children.Add(list); p.Children.Add(none); p.Children.Add(buttons);
        Content = p;
        Fill();
    }
}

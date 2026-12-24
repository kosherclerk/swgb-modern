using System.IO;
using Avalonia;
using Avalonia.Automation;
using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Interactivity;
using Avalonia.Layout;
using Avalonia.Media;
using SWGBModern.Core;

namespace SWGBModern;

public partial class MainWindow
{
    private async void Hotkeys_Click(object? sender, RoutedEventArgs e)
    {
        if (_vm.SelectedGame is not { } game) return;
        try { await new HotkeysDialog(game).ShowDialog(this); }
        catch (Exception ex) when (ex is IOException or UnauthorizedAccessException or InvalidDataException) { await FileError(T("Could not open the hotkeys"), ex); }
    }

    internal Task HotkeysNotSaved(Exception ex) => FileError(T("Could not save the hotkeys"), ex);
}

/// <summary>Changes the hotkeys in the game's own file, for one player of the selected game.</summary>
public sealed class HotkeysDialog : LauncherDialog
{
    private readonly GameExecutable _game;
    private readonly Hotkeys _defaults;
    private readonly HotkeyNames _names;
    private readonly ComboBox _player = new() { MinWidth = 220 };
    private readonly ListBox _groups = new() { BorderThickness = new Thickness(0), Width = 200 };
    private readonly StackPanel _rows = new();
    private readonly TextBlock _note = new() { TextWrapping = TextWrapping.Wrap, Margin = new Thickness(0, 10, 0, 0), MinHeight = 34 };
    private Hotkeys _keys;
    private string _path;
    private Hotkey? _waiting;                // the next key pressed is for this one
    private bool _changed;
    private bool _closing;                   // the question about saving was answered

    public HotkeysDialog(GameExecutable game) : base(F($"Hotkeys: {game.Name}"), 760)
    {
        _game = game;
        _defaults = Hotkeys.Default(game.Variant);
        var players = Hotkeys.Players(game.Dir, game.Variant);
        _path = players[0].Path;
        _keys = Hotkeys.Load(_path, game.Variant);
        _names = new HotkeyNames(game.Dir, game.Variant);

        SizeToContent = SizeToContent.Manual; Height = 740; MinWidth = 640; MinHeight = 420; CanResize = true;

        _player.ItemsSource = players.Select(p => p.Label).ToList();
        _player.SelectedIndex = 0;
        _player.SelectionChanged += async (_, _) =>
        {
            // back to the player whose hotkeys are still shown
            if (!await Open(players[Math.Max(0, _player.SelectedIndex)].Path)) _player.SelectedIndex = players.FindIndex(p => p.Path == _path);
        };
        _groups.Background = Brushes.Transparent;
        _groups.SelectionChanged += (_, _) => ShowRows();

        var top = new StackPanel { Orientation = Orientation.Horizontal, Margin = new Thickness(0, 0, 0, 12), IsVisible = players.Count > 1 };
        top.Children.Add(new TextBlock { Text = T("Player"), VerticalAlignment = VerticalAlignment.Center, Margin = new Thickness(0, 0, 12, 0) });
        top.Children.Add(_player);

        var bottom = new DockPanel { Margin = new Thickness(0, 10, 0, 0), LastChildFill = false };
        void Add(string text, Dock side, Action click)
        {
            var b = new Button { Content = text, Focusable = false, Margin = side == Dock.Left ? new Thickness(0, 0, 8, 0) : new Thickness(8, 0, 0, 0) };
            b.Click += (_, _) => click();
            DockPanel.SetDock(b, side);
            bottom.Children.Add(b);
        }
        Add(T("Reset this group"), Dock.Left, () => Reset(_groups.SelectedIndex));
        Add(T("Reset all"), Dock.Left, () => Reset(-1));
        Add(T("Cancel"), Dock.Right, () => { _closing = true; Close(); });
        Add(T("Save"), Dock.Right, async () => { if (await Save()) Close(); });

        var root = new DockPanel { Margin = new Thickness(18) };
        void Put(Control e, Dock side) { DockPanel.SetDock(e, side); root.Children.Add(e); }
        Put(top, Dock.Top); Put(bottom, Dock.Bottom); Put(_note, Dock.Bottom); Put(_groups, Dock.Left);
        root.Children.Add(new ScrollViewer { Content = _rows, Margin = new Thickness(16, 0, 0, 0) });
        Content = root;

        // before the lists and buttons see them
        AddHandler(KeyDownEvent, KeyDownFirst, RoutingStrategies.Tunnel);
        AddHandler(PointerPressedEvent, MouseDownFirst, RoutingStrategies.Tunnel);
        Closing += async (_, e) =>
        {
            if (!_changed || _closing) return;
            e.Cancel = true;
            var answer = await MessageDialog.Show(this, T("Save the changed hotkeys?"), buttons: Buttons.YesNoCancel);
            if (answer == Answer.Cancel || answer == Answer.Yes && !await Save()) return;
            _closing = true; Close();
        };
        FillGroups();
    }

    private void FillGroups()
    {
        int at = Math.Max(0, _groups.SelectedIndex);
        _groups.ItemsSource = _keys.Groups.Select((_, g) => _names.Group(g)).ToList();
        _groups.SelectedIndex = Math.Min(at, _keys.Groups.Count - 1);
        ShowRows();
    }

    private async Task<bool> Open(string path)
    {
        if (path == _path) return true;
        if (_changed && await MessageDialog.Show(this, T("Save the changed hotkeys of the other player first?"), buttons: Buttons.YesNo) == Answer.Yes && !await Save()) return false;
        try { _keys = Hotkeys.Load(path, _game.Variant); _path = path; }
        catch (Exception ex) when (ex is IOException or UnauthorizedAccessException or InvalidDataException) { await MessageDialog.Show(this, F($"Could not read {path}\n\n") + ex.Message); return false; }
        _changed = false;
        FillGroups();
        return true;
    }

    private async Task<bool> Save()
    {
        if (!_changed) return true;
        try { _keys.Save(_path); _changed = false; return true; }
        catch (Exception ex) when (ex is IOException or UnauthorizedAccessException) { if (Owner is MainWindow main) await main.HotkeysNotSaved(ex); return false; }
    }

    private void Reset(int group)
    {
        for (int g = 0; g < _defaults.Groups.Count; g++)
            if (group < 0 || g == group)
                for (int i = 0; i < _defaults.Groups[g].Count; i++) _keys.Groups[g][i].Take(_defaults.Groups[g][i]);
        _changed = true;
        ShowRows();
    }

    private void ShowRows()
    {
        _waiting = null;
        _rows.Children.Clear();
        if (_groups.SelectedIndex < 0) return;
        var list = _keys.Groups[_groups.SelectedIndex].Where(k => k.Name > 0).Select(k => (Key: k, Name: _names.Command(k))).OrderBy(r => r.Name, StringComparer.CurrentCulture).ToList();
        bool twice = false;
        foreach (var (k, name) in list)
        {
            bool same = list.Any(o => o.Key != k && o.Key.SameKey(k));
            twice |= same;
            var row = new Grid { Margin = new Thickness(0, 1, 8, 1) };
            foreach (var w in new[] { new GridLength(1, GridUnitType.Star), new GridLength(190), GridLength.Auto }) row.ColumnDefinitions.Add(new ColumnDefinition(w));
            var key = new Button { Content = KeyName(k), Focusable = false, Padding = new Thickness(8, 4, 8, 4), Foreground = Of(same ? "Accent" : "Text"), HorizontalAlignment = HorizontalAlignment.Stretch };
            ToolTip.SetTip(key, T("Click, then press the new key"));
            key.Click += (_, _) => { ShowRows(); Wait(k); };
            var none = new Button { Content = "✕", Focusable = false, Padding = new Thickness(8, 4, 8, 4), Margin = new Thickness(0), IsEnabled = k.Key != 0 };
            ToolTip.SetTip(none, T("Remove this hotkey")); AutomationProperties.SetName(none, T("Remove this hotkey"));
            none.Click += (_, _) => Set(k, 0, KeyModifiers.None);
            Grid.SetColumn(key, 1); Grid.SetColumn(none, 2);
            row.Children.Add(new TextBlock { Text = name, VerticalAlignment = VerticalAlignment.Center, TextTrimming = TextTrimming.CharacterEllipsis });
            row.Children.Add(key); row.Children.Add(none);
            row.Tag = k;
            _rows.Children.Add(row);
        }
        Note(twice ? T("The highlighted keys are used more than once in this group. Only one of the commands will work.") : T("Click a key to change it. The game reads the hotkeys when it starts."), twice);
    }

    private void Note(string text, bool important = false) { _note.Text = text; _note.Foreground = Of(important ? "Accent" : "Muted"); }

    private void Wait(Hotkey k)
    {
        _waiting = k;
        foreach (var row in _rows.Children.OfType<Grid>()) if (row.Tag == k) ((Button)row.Children[1]).Content = T("Press a key...");
        Note(T("Press the new key, alone or with Ctrl, Alt or Shift. The middle and side mouse buttons work too. Esc cancels."));
        Focus();
    }

    private void Set(Hotkey k, int key, KeyModifiers with)
    {
        k.Take(new Hotkey { Key = key, Ctrl = with.HasFlag(KeyModifiers.Control), Alt = with.HasFlag(KeyModifiers.Alt), Shift = with.HasFlag(KeyModifiers.Shift) });
        _changed = true;
        ShowRows();
    }

    private void KeyDownFirst(object? sender, KeyEventArgs e)
    {
        if (_waiting is not { } k) return;
        e.Handled = true;
        var key = Keys.Of(e);
        if (key == Key.Escape) { ShowRows(); return; }
        if (key is Key.LeftCtrl or Key.RightCtrl or Key.LeftAlt or Key.RightAlt or Key.LeftShift or Key.RightShift) return;     // with the next one
        var with = e.KeyModifiers;
        // The game keeps these for itself: control groups, its menu; and Windows for the others.
        if (key is >= Key.D0 and <= Key.D9 || key is Key.F10 or Key.LWin or Key.RWin or Key.None || (key == Key.F4 && with == KeyModifiers.Alt) || (key == Key.Tab && with == KeyModifiers.Alt) || Keys.Code(key) == 0)
        {
            Note(T("The game or Windows uses this key for something else. Press another one, or Esc to cancel."), true);
            return;
        }
        Set(k, Keys.Code(key), with);
    }

    private void MouseDownFirst(object? sender, PointerPressedEventArgs e)
    {
        int button = e.GetCurrentPoint(this).Properties.PointerUpdateKind switch { PointerUpdateKind.MiddleButtonPressed => 253, PointerUpdateKind.XButton1Pressed => 252, PointerUpdateKind.XButton2Pressed => 251, _ => 0 };
        if (_waiting is not { } k || button == 0) return;
        e.Handled = true;
        Set(k, button, e.KeyModifiers);
    }

    public static string KeyName(Hotkey k)
    {
        if (k.Key == 0) return T("None");
        var name = k.Key switch
        {
            251 => T("Mouse button 5"), 252 => T("Mouse button 4"), 253 => T("Middle mouse button"), 254 => T("Mouse wheel down"), 255 => T("Mouse wheel up"),
            8 => T("Backspace"), 13 => T("Enter"), 19 => T("Pause"), 20 => T("Caps Lock"), 32 => T("Space"), 33 => T("Page Up"), 34 => T("Page Down"), 37 => T("Left arrow"), 38 => T("Up arrow"), 39 => T("Right arrow"), 40 => T("Down arrow"),
            >= 48 and <= 90 => ((char)k.Key).ToString(), >= 96 and <= 105 => $"Numpad {k.Key - 96}",
            106 => "Numpad *", 107 => "Numpad +", 109 => "Numpad -", 110 => "Numpad .", 111 => "Numpad /",
            186 => ";", 187 => "=", 188 => ",", 189 => "-", 190 => ".", 191 => "/", 192 => "`", 219 => "[", 220 => "\\", 221 => "]", 222 => "'",
            _ => Keys.Name(k.Key),
        };
        return (k.Ctrl ? "Ctrl+" : "") + (k.Alt ? "Alt+" : "") + (k.Shift ? "Shift+" : "") + name;
    }
}

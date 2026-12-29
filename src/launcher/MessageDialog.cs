using Avalonia;
using Avalonia.Automation;
using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Layout;
using Avalonia.Media;

namespace SWGBModern;

public enum Answer { Cancel, No, Yes, Ok }
public enum Buttons { Ok, OkCancel, YesNo, YesNoCancel }

/// <summary>A window in the launcher's colors.</summary>
public abstract class LauncherDialog : Window
{
    protected static IBrush Of(string key) => (IBrush)Application.Current!.FindResource(key)!;
    protected static TextBlock Line(string s, string brush = "Text", double above = 0, bool bold = false) =>
        new() { Text = s, TextWrapping = TextWrapping.Wrap, LineHeight = 19, Foreground = Of(brush), Margin = new Thickness(0, above, 0, 0), FontWeight = bold ? FontWeight.SemiBold : FontWeight.Normal };

    protected LauncherDialog(string title, double width)
    {
        Title = title; Width = width; SizeToContent = SizeToContent.Height; CanResize = false; CanMinimize = false;
        WindowStartupLocation = WindowStartupLocation.CenterOwner; ShowInTaskbar = false;
        KeyDown += (_, e) => { if (e.Key == Key.Escape && !e.Handled) { e.Handled = true; Close(); } };
    }

    /// <summary>The row of buttons at the bottom. The first one reacts to Enter.</summary>
    protected static StackPanel Row(params Button[] buttons)
    {
        var row = new StackPanel { Orientation = Orientation.Horizontal, HorizontalAlignment = HorizontalAlignment.Right, Margin = new Thickness(0, 16, -8, 0) };
        row.Children.AddRange(buttons);
        return row;
    }

    protected static Button Button(string text, Action click, bool main = false)
    {
        var b = new Button { Content = text, IsDefault = main };
        b.Click += (_, _) => click();
        return b;
    }
}

/// <summary>A message or a question. Closing it is the most careful answer it offers.</summary>
public sealed class MessageDialog : LauncherDialog
{
    private MessageDialog(string text, string title, Buttons buttons) : base(title, 500)
    {
        var p = new StackPanel { Margin = new Thickness(20) };
        var message = new SelectableTextBlock { Text = text, TextWrapping = TextWrapping.Wrap };
        AutomationProperties.SetName(message, text);
        p.Children.Add(new ScrollViewer { Content = message, MaxHeight = 480, HorizontalScrollBarVisibility = Avalonia.Controls.Primitives.ScrollBarVisibility.Disabled });
        Button B(string t, Answer a, bool main = false) { var b = Button(t, () => Close(a), main); b.MinWidth = 84; return b; }
        p.Children.Add(Row(buttons switch
        {
            Buttons.Ok => [B(T("OK"), Answer.Ok, true)],
            Buttons.OkCancel => [B(T("OK"), Answer.Ok, true), B(T("Cancel"), Answer.Cancel)],
            Buttons.YesNo => [B(T("Yes"), Answer.Yes, true), B(T("No"), Answer.No)],
            _ => [B(T("Yes"), Answer.Yes, true), B(T("No"), Answer.No), B(T("Cancel"), Answer.Cancel)],
        }));
        Content = p;
    }

    public static async Task<Answer> Show(Window owner, string text, string title = "SWGB Modern", Buttons buttons = Buttons.Ok)
    {
        var a = await new MessageDialog(text, title, buttons).ShowDialog<Answer?>(owner);
        return a ?? (buttons == Buttons.YesNo ? Answer.No : Answer.Cancel);
    }
}

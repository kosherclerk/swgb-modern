using Avalonia;
using Avalonia.Automation;
using Avalonia.Controls;
using Avalonia.Controls.Documents;
using Avalonia.Controls.Primitives;
using Avalonia.Data;
using SWGBModern.Core;

namespace SWGBModern;

/// <summary>Translates the fixed texts of a window made in XAML. Bound texts come translated already.</summary>
internal static class WindowTexts
{
    public static void Translate(AvaloniaObject at)
    {
        void Fixed(AvaloniaProperty p)
        {
            if (at.GetValue(p) is string { Length: > 0 } s && BindingOperations.GetBindingExpressionBase(at, p) == null) at.SetValue(p, Lang.T(s));
        }
        if (at is Control) Fixed(ToolTip.TipProperty);
        switch (at)
        {
            case TextBlock { Inlines: { Count: > 0 } runs }: foreach (var r in runs) Translate(r); break;
            case TextBlock: Fixed(TextBlock.TextProperty); break;
            case Run: Fixed(Run.TextProperty); break;
            case ContentControl c:
                if (c is HeaderedContentControl) Fixed(HeaderedContentControl.HeaderProperty);
                if (c.Content is Control inside) Translate(inside); else Fixed(ContentControl.ContentProperty);
                break;
            case Decorator { Child: { } child }: Translate(child); break;
            case Panel p: foreach (var x in p.Children) Translate(x); break;
            case TabControl t: foreach (var x in t.Items.OfType<TabItem>()) Translate(x); break;
        }
    }
}

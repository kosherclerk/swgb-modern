using System.Windows;
using System.Windows.Controls;
using System.Windows.Data;
using System.Windows.Documents;
using SWGBModern.Core;

namespace SWGBModern;

/// <summary>Translates the fixed texts of a window made in XAML. Bound texts come translated already.</summary>
internal static class WindowTexts
{
    public static void Translate(DependencyObject at)
    {
        void Fixed(DependencyProperty p)
        {
            if (at.GetValue(p) is string { Length: > 0 } s && !BindingOperations.IsDataBound(at, p)) at.SetValue(p, Lang.T(s));
        }
        if (at is FrameworkElement) Fixed(FrameworkElement.ToolTipProperty);
        if (at is ContentControl) Fixed(ContentControl.ContentProperty);
        if (at is HeaderedContentControl) Fixed(HeaderedContentControl.HeaderProperty);
        if (at is Run) Fixed(Run.TextProperty);
        // a plain text is not among the logical children, texts made of Runs are
        if (at is TextBlock t && (BindingOperations.IsDataBound(t, TextBlock.TextProperty) || t.Inlines.Count <= 1))
        {
            Fixed(TextBlock.TextProperty);
            return;
        }
        foreach (var child in LogicalTreeHelper.GetChildren(at).OfType<DependencyObject>().ToList()) Translate(child);
    }
}

using System.Globalization;
using System.IO;
using System.Reflection;
using System.Text.Json;

namespace SWGBModern.Core;

/// <summary>
/// The launcher's texts in the player's language. The English text itself is the key, so a
/// text without a translation simply stays English. Lang\*.json hold the others;
/// tools/check_lang.py finds texts that are missing there.
/// </summary>
public static class Lang
{
    public static readonly (string Code, string Name)[] All = [("en", "English"), ("de", "Deutsch"), ("es", "Español"), ("fr", "Français"), ("pl", "Polski"), ("pt", "Português (Brasil)"), ("uk", "Українська")];
    public static string Current { get; private set; } = "en";
    private static Dictionary<string, string> _texts = [];
    private static readonly Dictionary<string, string> Shown = [];      // back to English, for the log
    private static readonly Lock Door = new();

    /// <summary>code: null or empty (nothing chosen yet) for the language of the system, or English if there is no translation.</summary>
    public static void Use(string? code)
    {
        if (string.IsNullOrEmpty(code)) code = CultureInfo.CurrentUICulture.TwoLetterISOLanguageName;
        Current = All.Any(l => l.Code == code) ? code : "en";
        _texts = [];
        using var s = Assembly.GetExecutingAssembly().GetManifestResourceStream($"lang/{Current}.json");
        if (s != null) _texts = JsonSerializer.Deserialize<Dictionary<string, string>>(s) ?? [];
    }

    /// <summary>A fixed text.</summary>
    public static string T(string english) => Keep(_texts.GetValueOrDefault(english, english), english);

    /// <summary>A text with values in it: F($"Started {name}."), in the files "Started {0}."</summary>
    public static string F(FormattableString english) =>
        Keep(string.Format(CultureInfo.CurrentCulture, _texts.GetValueOrDefault(english.Format, english.Format), english.GetArguments()), english.ToString());

    private static string Keep(string text, string english)
    {
        if (text == english) return text;
        lock (Door)
        {
            if (Shown.Count > 2000) Shown.Clear();
            Shown[text] = english;
        }
        return text;
    }

    /// <summary>What a shown text is in English: the log is read by others.</summary>
    public static string English(string shown) { lock (Door) return Shown.GetValueOrDefault(shown, shown); }
}

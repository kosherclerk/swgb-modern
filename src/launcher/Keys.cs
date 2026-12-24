using Avalonia.Input;

namespace SWGBModern;

/// <summary>The window's keys and the Windows key codes in the game's hotkey file.</summary>
public static class Keys
{
    private static readonly (Key First, int Code, int Count)[] Runs =
    [
        (Key.Back, 0x08, 2), (Key.Clear, 0x0C, 2), (Key.Pause, 0x13, 2), (Key.Space, 0x20, 1), (Key.PageUp, 0x21, 15),       // to Help: in the same order
        (Key.D0, '0', 10), (Key.A, 'A', 26), (Key.Apps, 0x5D, 1), (Key.Sleep, 0x5F, 1), (Key.NumPad0, 0x60, 16), (Key.F1, 0x70, 24),
        (Key.NumLock, 0x90, 2), (Key.BrowserBack, 0xA6, 18), (Key.OemSemicolon, 0xBA, 7), (Key.OemOpenBrackets, 0xDB, 5), (Key.OemBackslash, 0xE2, 1),
    ];
    private static readonly Dictionary<Key, int> Codes = Runs.SelectMany(r => Enumerable.Range(0, r.Count).Select(i => (Key: r.First + i, Code: r.Code + i))).ToDictionary(x => x.Key, x => x.Code);

    /// <summary>0 for a key Windows has no code for.</summary>
    public static int Code(Key key) => Codes.GetValueOrDefault(key);
    public static string Name(int code) => Codes.FirstOrDefault(c => c.Value == code) is { Value: > 0 } c ? c.Key.ToString() : "#" + code;

    /// <summary>The pressed key; for a letter of another alphabet the one at that place on an English keyboard.</summary>
    public static Key Of(KeyEventArgs e) => e.Key != Key.None ? e.Key : e.PhysicalKey.ToQwertyKey();
}

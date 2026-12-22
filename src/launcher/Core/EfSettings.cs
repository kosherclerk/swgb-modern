using System.IO;
using Microsoft.Win32;

namespace SWGBModern.Core;

/// <summary>Something in Expanding Fronts' own set-up that does not work together with this mod.</summary>
public sealed record EfConflict(string Title, string Why, bool Stops);

public enum EfPreset
{
    Fix,          // only what clashes
    Widescreen,   // also EF's resolution as chosen in this launcher, and 60 FPS
    EfText,       // EF's own text drawing instead of this mod's HD text
}

/// <summary>
/// The settings of EF's Configurator (registry, one set for every copy of EF on
/// this PC) and the data files EF makes itself. EF 1.5.5.
/// </summary>
public sealed class EfSettings
{
    public const string DefaultKey = @"Software\LucasArts Entertainment Company LLC\Star Wars Galactic Battlegrounds: Expanding Fronts\Configurator";
    private const string WindowMode = "Window Mode", OwnText = "Alternative Text Rendering", Patch = "Resolution Patch Enabled",
                         SizeX = "Screen Size X", SizeY = "Screen Size Y", AutoSize = "Auto Screen Size", Fps = "Enable FPS";
    // On its first run (game or Configurator) EF makes these from the game's own
    // files, with its colours, and then writes "5" into Data\palette. With that
    // marker it never looks at them again, and without them it cannot start.
    private static readonly string[] Made = { "interfac_p1.drs", "interfac_x1_p1.drs", "graphics_p1.drs", "graphics_x1_p1.drs", "terrain_p1.drs", "terrain_x1_p1.drs" };

    private readonly string _dir, _key;
    public EfSettings(string gameDir, string key = DefaultKey) { _dir = gameDir; _key = key; }

    private int? Get(string name) { using var k = Registry.CurrentUser.OpenSubKey(_key); return k?.GetValue(name) as int?; }

    private string Marker => Path.Combine(_dir, "Data", "palette");
    private bool FilesBroken => File.Exists(Marker) && Made.Any(f => !(new FileInfo(Path.Combine(_dir, "Data", f)) is { Exists: true, Length: > 0 }));

    public List<EfConflict> Conflicts(bool hdText)
    {
        var l = new List<EfConflict>();
        if (Get(WindowMode) is > 0)
            l.Add(new("Window Mode is on", "The game closes again while starting: both EF and SWGB Modern would replace its display. For a window, use this launcher's Display tab.", true));
        if (FilesBroken)
            l.Add(new("EF's converted picture files are missing or empty", "The game stops with an error about graphics. EF can make them again, which takes about 10 seconds at the next start.", true));
        if (hdText && Get(OwnText) is > 0)
            l.Add(new("Alternative Text Rendering is on", "It takes the place of SWGB Modern's HD text, which then does nothing.", false));
        return l;
    }

    /// <summary>Applies a preset; returns the values it replaced (null: was not set).</summary>
    public Dictionary<string, int?> Apply(EfPreset preset, bool hdText, int width, int height)
    {
        var want = new Dictionary<string, int> { [WindowMode] = 0 };
        if (preset == EfPreset.EfText) want[OwnText] = 1;
        else if (hdText) want[OwnText] = 0;
        if (preset == EfPreset.Widescreen)
        {
            want[Patch] = 1; want[AutoSize] = 0; want[Fps] = 1;
            want[SizeX] = Math.Max(1024, width); want[SizeY] = Math.Max(768, height);   // EF accepts nothing smaller
        }
        var old = new Dictionary<string, int?>();
        foreach (var (n, v) in want)
            if (Get(n) is var was && was != v && (was != null || v != 0)) old[n] = was;
        Write(old.Keys.ToDictionary(n => n, n => (int?)want[n]));
        if (FilesBroken) File.Delete(Marker);
        return old;
    }

    public void Write(Dictionary<string, int?> values)
    {
        if (values.Count == 0) return;
        using var k = Registry.CurrentUser.CreateSubKey(_key);
        foreach (var (n, v) in values)
            if (v is { } x) k.SetValue(n, x, RegistryValueKind.DWord); else k.DeleteValue(n, false);
    }
}

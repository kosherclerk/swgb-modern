using System.IO;
using Microsoft.Win32;

namespace SWGBModern.Core;

/// <summary>Something in Expanding Fronts' own set-up that does not work together with this mod.</summary>
public sealed record EfConflict(string Title, string Why, bool Stops);

public enum EfPreset
{
    Fix,          // only what clashes
    Widescreen,   // also this mod's widescreen and zoom instead of EF's resolution patch, and 60 FPS
    EfText,       // EF's own text drawing instead of this mod's HD text
}

/// <summary>
/// The settings of EF's Configurator (registry, one set for every copy of EF on
/// this PC) and the data files EF makes itself. EF 1.5.5.
/// </summary>
public sealed class EfSettings
{
    public const string DefaultKey = @"Software\LucasArts Entertainment Company LLC\Star Wars Galactic Battlegrounds: Expanding Fronts\Configurator";
    public const string WindowMode = "Window Mode";
    private const string OwnText = "Alternative Text Rendering", Patch = "Resolution Patch Enabled", Fps = "Enable FPS";
    // On its first run (game or Configurator) EF makes these from the game's own
    // files, with its colours, and then writes "5" into Data\palette. With that
    // marker it never looks at them again, and without them it cannot start.
    private static readonly string[] Made = { "interfac_p1.drs", "interfac_x1_p1.drs", "graphics_p1.drs", "graphics_x1_p1.drs", "terrain_p1.drs", "terrain_x1_p1.drs" };

    private readonly string _dir, _key;
    public EfSettings(string gameDir, string key = DefaultKey) { _dir = gameDir; _key = key; }

    private int? Get(string name) { if (!OperatingSystem.IsWindows()) return Wine.ReadNumber(_key, name); using var k = Registry.CurrentUser.OpenSubKey(_key); return k?.GetValue(name) as int?; }

    private string Marker => GamePath.Of(_dir, "Data", "palette");
    private bool FilesBroken => File.Exists(Marker) && Made.Any(f => !(new FileInfo(GamePath.Of(_dir, "Data", f)) is { Exists: true, Length: > 0 }));

    /// <summary>EF sets the size of the picture itself, as it does unless told otherwise: this mod's resolution isn't used and the zoom only goes closer.</summary>
    public bool OwnResolution => Get(Patch) is not 0;

    /// <summary>For a bug report.</summary>
    public string Describe() => string.Join(", ", new[] { WindowMode, OwnText, Patch, Fps }.Select(n => $"{n}: {Get(n)?.ToString() ?? "not set"}")) + (FilesBroken ? ", converted files incomplete" : "");

    public List<EfConflict> Conflicts(bool hdText)
    {
        var l = new List<EfConflict>();
        if (Get(WindowMode) is > 0)
            l.Add(new(T("Window Mode is on"), T("The game will close on startup. To play in a window, use the Display tab in this launcher instead."), true));
        if (FilesBroken)
            l.Add(new(T("Some of EF's converted graphics files are missing or empty"), T("The game will show a graphics error. EF can create the files again, which takes about 10 seconds on the next launch."), true));
        if (hdText && Get(OwnText) is > 0)
            l.Add(new(T("Alternative Text Rendering is on"), T("HD text in SWGB Modern has no effect while this is on."), false));
        return l;
    }

    /// <summary>Applies a preset; returns the values it replaced (null: was not set).</summary>
    public Dictionary<string, int?> Apply(EfPreset preset, bool hdText)
    {
        var want = new Dictionary<string, int> { [WindowMode] = 0 };
        if (preset == EfPreset.EfText) want[OwnText] = 1;
        else if (hdText) want[OwnText] = 0;
        if (preset == EfPreset.Widescreen)
        {
            want[Patch] = 0;    // both write to the same places in the game: with EF's on, ddraw.dll leaves the size to EF
            want[Fps] = 1;
        }
        var old = new Dictionary<string, int?>();
        foreach (var (n, v) in want)
            if (Get(n) is var was && was != v && (was != null || v != 0 || n == Patch)) old[n] = was;
        Write(old.Keys.ToDictionary(n => n, n => (int?)want[n]));
        if (FilesBroken) File.Delete(Marker);
        return old;
    }

    public void Write(Dictionary<string, int?> values)
    {
        if (values.Count == 0) return;
        if (!OperatingSystem.IsWindows()) { Wine.WriteNumbers(_key, values); return; }
        using var k = Registry.CurrentUser.CreateSubKey(_key);
        foreach (var (n, v) in values)
            if (v is { } x) k.SetValue(n, x, RegistryValueKind.DWord); else k.DeleteValue(n, false);
    }
}

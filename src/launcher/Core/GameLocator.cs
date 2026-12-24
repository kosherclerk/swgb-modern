using System.IO;
using Microsoft.Win32;

namespace SWGBModern.Core;

public enum GameVariant { CloneCampaigns, BaseGame, ExpandingFronts }

public sealed record GameExecutable(GameVariant Variant, string Name, string ExePath, Mod? Mod = null)
{
    public string Dir => Path.GetDirectoryName(ExePath)!;
    /// <summary>How the launcher remembers the choice.</summary>
    public string Key => Mod == null ? Variant.ToString() : "mod:" + Mod.Name;
    public string Kind => Mod == null ? T("Original game folder") : F($"Mod, runs {VariantName(Variant)}");
    public static string VariantName(GameVariant v) => v switch
    {
        GameVariant.CloneCampaigns => "Clone Campaigns", GameVariant.BaseGame => "Galactic Battlegrounds", _ => "Expanding Fronts",
    };
    public override string ToString() => Name;
}

/// <summary>One installation of the game on this PC.</summary>
public sealed record GameInstall(string Dir)
{
    public string Kind => GameLocator.KindOf(Dir);
    /// <summary>In the launcher's list.</summary>
    public override string ToString() => Kind + ": " + Dir;
}

/// <summary>Finds the Galactic Battlegrounds installations (GOG, Steam, retail CD).</summary>
public static class GameLocator
{
    /// <summary>All installations, the preferred one first. known: folders the player chose before.</summary>
    public static List<GameInstall> FindAll(string? preferred, IEnumerable<string> known) =>
        Installs(Candidates(preferred, Path.GetDirectoryName(Environment.ProcessPath) ?? "").Concat(known));      // not BaseDirectory, where the launcher is unpacked

    /// <summary>Those of the folders that hold the game, each once.</summary>
    public static List<GameInstall> Installs(IEnumerable<string?> folders) =>
        folders.Select(Normalize).OfType<string>().Select(Path.TrimEndingDirectorySeparator).Distinct(StringComparer.OrdinalIgnoreCase).Select(d => new GameInstall(d)).ToList();

    public static string KindOf(string gameDir)
    {
        if (new[] { "battlegrounds_x1.exe", "Battlegrounds.exe" }.Any(f => Installer.IsSteam(Path.Combine(gameDir, f)))) return "Steam";
        try { if (new[] { gameDir, Path.GetDirectoryName(gameDir) }.Any(d => d != null && Directory.EnumerateFiles(d, "goggame-*").Any())) return "GOG"; }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException) { }
        return "Other";
    }

    /// <summary>Steam can start the launcher in place of the game (launch options "...SWGBModern.exe" %command%): the installation it means.</summary>
    public static string? FromArguments(IEnumerable<string> args)
    {
        foreach (var a in args)
            if (a.EndsWith(".exe", StringComparison.OrdinalIgnoreCase) && Path.IsPathFullyQualified(a) && Normalize(Path.GetDirectoryName(a)) is { } dir) return dir;
        return null;
    }

    /// <summary>Accepts either the install root or its Game subfolder.</summary>
    public static string? Normalize(string? dir)
    {
        if (string.IsNullOrWhiteSpace(dir) || !Directory.Exists(dir)) return null;
        if (IsGameDir(dir)) return Path.GetFullPath(dir);
        var sub = Path.Combine(dir, "Game");
        if (IsGameDir(sub)) return Path.GetFullPath(sub);
        return null;
    }

    public static bool IsGameDir(string dir) =>
        File.Exists(Path.Combine(dir, "battlegrounds_x1.exe")) || File.Exists(Path.Combine(dir, "Battlegrounds.exe"));

    /// <summary>Where to look. self: the launcher's own folder; it can lie in the game's or beside it.</summary>
    public static IEnumerable<string?> Candidates(string? preferred, string self)
    {
        yield return preferred;
        yield return self;
        yield return Path.GetDirectoryName(self.TrimEnd('\\'));
        foreach (var key in new[]
                 {
                     @"SOFTWARE\WOW6432Node\GOG.com\Games\1421404646",
                     @"SOFTWARE\GOG.com\Games\1421404646",
                 })
        {
            yield return Read(Registry.LocalMachine, key, "path");
        }
        foreach (var key in new[]
                 {
                     @"SOFTWARE\WOW6432Node\LucasArts Entertainment Company LLC\Star Wars Galactic Battlegrounds: Clone Campaigns\1.0",
                     @"SOFTWARE\WOW6432Node\LucasArts Entertainment Company LLC\Star Wars Galactic Battlegrounds\1.0",
                     @"SOFTWARE\LucasArts Entertainment Company LLC\Star Wars Galactic Battlegrounds: Clone Campaigns\1.0",
                     @"SOFTWARE\LucasArts Entertainment Company LLC\Star Wars Galactic Battlegrounds\1.0",
                 })
        {
            var p = Read(Registry.LocalMachine, key, "Install Path");
            yield return p;
            if (p != null) yield return Path.GetDirectoryName(p);
        }
        // Steam (app 356500): library folders
        var steam = Read(Registry.CurrentUser, @"Software\Valve\Steam", "SteamPath");
        if (steam != null) foreach (var folder in SteamFolders(steam)) yield return folder;
    }

    /// <summary>Where the game is in each of Steam's libraries, whether it is there or not.</summary>
    public static List<string> SteamFolders(string steam)
    {
        var libs = new List<string>();
        var vdf = Path.Combine(steam, "steamapps", "libraryfolders.vdf");
        string[] lines = [];
        try { if (File.Exists(vdf)) lines = File.ReadAllLines(vdf); }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException) { }   // Steam is writing it
        foreach (var line in lines)
        {
            var t = line.Trim();
            if (!t.StartsWith("\"path\"", StringComparison.OrdinalIgnoreCase)) continue;
            var parts = t.Split('"', StringSplitOptions.RemoveEmptyEntries);
            if (parts.Length >= 3) libs.Add(parts[^1].Replace(@"\\", @"\"));
        }
        libs.Add(steam);        // usually in the list already, there with its proper spelling
        return libs.Select(lib => Path.Combine(lib, "steamapps", "common", "STAR WARS - Galactic Battlegrounds Saga")).Distinct(StringComparer.OrdinalIgnoreCase).ToList();
    }

    private static string? Read(RegistryKey root, string key, string value)
    {
        try
        {
            using var k = root.OpenSubKey(key);
            return k?.GetValue(value) as string;
        }
        catch
        {
            return null;
        }
    }

    public static List<GameExecutable> Executables(string gameDir)
    {
        var list = new List<GameExecutable>();
        void Add(GameVariant v, string name, string file)
        {
            var p = Path.Combine(gameDir, file);
            if (File.Exists(p)) list.Add(new GameExecutable(v, name, p));
        }
        Add(GameVariant.CloneCampaigns, T("Clone Campaigns (original)"), "battlegrounds_x1.exe");
        Add(GameVariant.BaseGame, T("Galactic Battlegrounds (original base game)"), "Battlegrounds.exe");
        Add(GameVariant.ExpandingFronts, T("Expanding Fronts (community mod)"), "battlegrounds_x2.exe");
        return list;
    }
}

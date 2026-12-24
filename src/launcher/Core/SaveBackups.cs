using System.Globalization;
using System.IO;
using System.Text.RegularExpressions;

namespace SWGBModern.Core;

/// <summary>An older version of a saved game, kept when the game overwrote it (savebackup.cpp).</summary>
public sealed record SaveVersion(string Name, DateTime Saved, string File, string Target, long Size)
{
    public bool Multiplayer => Path.GetFileName(Path.GetDirectoryName(File)) == "Multi";
}

public static partial class SaveBackups
{
    private const string Time = "yyyy-MM-dd HH.mm.ss";
    [GeneratedRegex(@"^(.+) \((\d{4}-\d\d-\d\d \d\d\.\d\d\.\d\d)\)$")] private static partial Regex Named { get; }

    public static string Folder(string gameDir) => Path.Combine(gameDir, "SWGBModern", "save backups");

    /// <summary>All of them, the latest first.</summary>
    public static List<SaveVersion> List(string gameDir)
    {
        var all = new List<SaveVersion>();
        foreach (var sub in new[] { "", "Multi" })
        {
            var from = new DirectoryInfo(Path.Combine(Folder(gameDir), sub));
            if (!from.Exists) continue;
            foreach (var f in from.EnumerateFiles())
                if (Named.Match(Path.GetFileNameWithoutExtension(f.Name)) is { Success: true } m &&
                    DateTime.TryParseExact(m.Groups[2].Value, Time, CultureInfo.InvariantCulture, DateTimeStyles.None, out var when))
                    all.Add(new(m.Groups[1].Value, when, f.FullName, Path.Combine(gameDir, "SaveGame", sub, m.Groups[1].Value + f.Extension), f.Length));
        }
        return [.. all.OrderByDescending(v => v.Saved)];
    }

    /// <summary>Puts a version back. The saved game that is there now becomes a backup itself.</summary>
    public static void Restore(SaveVersion v)
    {
        if (File.Exists(v.Target))
        {
            var now = File.GetLastWriteTime(v.Target);
            var kept = Path.Combine(Path.GetDirectoryName(v.File)!, $"{v.Name} ({now.ToString(Time, CultureInfo.InvariantCulture)}){Path.GetExtension(v.Target)}");
            if (!File.Exists(kept)) File.Copy(v.Target, kept);
        }
        Directory.CreateDirectory(Path.GetDirectoryName(v.Target)!);
        SafeFile.WriteBytes(v.Target, File.ReadAllBytes(v.File));
        File.SetLastWriteTime(v.Target, v.Saved);
    }
}

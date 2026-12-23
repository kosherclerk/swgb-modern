using System.IO;

namespace SWGBModern.Core;

/// <summary>Everything a bug report needs, in one place: logs, crash dumps and captures.</summary>
public static class LogFolder
{
    public const string Captures = "captures", Dumps = "crash dumps";
    public static string Of(string gameDir) => Path.Combine(gameDir, "SWGBModern", "logs");

    /// <summary>Brings the files of versions before 2.0.4 here. What cannot be moved stays where it is.</summary>
    public static void Collect(string gameDir)
    {
        var to = Of(gameDir);
        foreach (var f in new[] { "SWGBModern.log", "SWGBModern.previous.log", "SWGBModern_frame.bmp" }) Move(Path.Combine(gameDir, f), Path.Combine(to, f), true);     // there again after going back to an old version: newer
        var dumps = Path.Combine(gameDir, "CrashDumps");
        if (Directory.Exists(dumps))
        {
            foreach (var f in Directory.GetFiles(dumps, "swgb-*.dmp")) Move(f, Path.Combine(to, Dumps, Path.GetFileName(f)));
            RemoveEmpty(dumps);
        }
        var captures = Path.Combine(gameDir, "SWGBModern", Captures);
        if (!Directory.Exists(captures)) return;
        foreach (var d in Directory.GetDirectories(captures)) Move(d, Path.Combine(to, Captures, Path.GetFileName(d)));
        RemoveEmpty(captures);
    }

    private static void Move(string from, string to, bool replace = false)
    {
        try
        {
            if (!File.Exists(from) && !Directory.Exists(from)) return;
            if (!replace && (File.Exists(to) || Directory.Exists(to))) return;
            Directory.CreateDirectory(Path.GetDirectoryName(to)!);
            if (Directory.Exists(from)) Directory.Move(from, to); else File.Move(from, to, replace);
        }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException) { }
    }

    private static void RemoveEmpty(string dir)
    {
        try { if (!Directory.EnumerateFileSystemEntries(dir).Any()) Directory.Delete(dir); }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException) { }
    }
}

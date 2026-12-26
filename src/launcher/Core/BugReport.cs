using System.IO;
using System.IO.Compression;
using System.Text;
using System.Text.RegularExpressions;

namespace SWGBModern.Core;

/// <summary>One file with what a bug report needs: logs, settings and facts about the PC and the game.
/// It is only saved on this PC. Names of people and PCs are taken out of every text.</summary>
public static partial class BugReport
{
    private const long MostOfALog = 4 << 20;
    [GeneratedRegex(@"([\\/](?:Users|home)[\\/])[^\\/""<>|\r\n]+", RegexOptions.IgnoreCase)] private static partial Regex Users { get; }
    [GeneratedRegex(@"[\w.+-]+@[\w-]+(\.[\w-]+)+")] private static partial Regex Mail { get; }

    /// <summary>More than LauncherLog.Clean, which every line has been through already: the game's own log has not.</summary>
    public static string Clean(string text)
    {
        text = Users.Replace(LauncherLog.Clean(text), "$1%USERNAME%");
        text = Mail.Replace(text, "(e-mail)");
        foreach (var (name, by) in new[] { (Environment.UserName, "%USERNAME%"), (Environment.MachineName, "(this PC)") })
            if (name.Length > 2) text = Regex.Replace(text, $@"(?<!\w){Regex.Escape(name)}(?!\w)", by, RegexOptions.IgnoreCase);
        return text;
    }

    public static FileInfo? LatestDump(string gameDir) => Latest(Path.Combine(LogFolder.Of(gameDir), LogFolder.Dumps), d => d.EnumerateFiles("*.dmp"));
    public static DirectoryInfo? LatestCapture(string gameDir) => Latest(Path.Combine(LogFolder.Of(gameDir), LogFolder.Captures), d => d.EnumerateDirectories());
    private static TInfo? Latest<TInfo>(string folder, Func<DirectoryInfo, IEnumerable<TInfo>> what) where TInfo : FileSystemInfo =>
        Directory.Exists(folder) ? what(new(folder)).MaxBy(f => f.LastWriteTimeUtc) : null;

    /// <summary>facts: what only the launcher knows. dump and capture: only when the player wants them in it.</summary>
    public static void Create(string file, string gameDir, string? exe, string facts, FileInfo? dump, DirectoryInfo? capture)
    {
        var temp = file + ".new";
        try
        {
            using (var zip = ZipFile.Open(temp, ZipArchiveMode.Create))
            {
                void Add(string name, string text)
                {
                    using var w = new StreamWriter(zip.CreateEntry(name, CompressionLevel.Optimal).Open(), new UTF8Encoding(false));
                    w.Write(Clean(text));
                }
                Add("report.txt", $"SWGB Modern {Installer.Version}\r\n{facts}\r\n{(exe != null ? GameProcess.Facts(exe) : "no game")}\r\n");
                var logs = new DirectoryInfo(LogFolder.Of(gameDir));
                if (logs.Exists) foreach (var f in logs.EnumerateFiles("*.log")) Add(f.Name, Read(f.FullName));
                foreach (var f in new[] { Path.Combine(gameDir, Installer.IniName), Path.Combine(LauncherLog.Home, "launcher.json") })
                    if (File.Exists(f)) Add(Path.GetFileName(f), Read(f).Replace(@"\\", @"\"));      // JSON writes \\, which hides a path
                if (dump != null) zip.CreateEntryFromFile(dump.FullName, "crash dump/" + dump.Name);
                if (capture != null)
                    foreach (var f in capture.EnumerateFiles("*", SearchOption.AllDirectories))
                    {
                        var name = "capture/" + Path.GetRelativePath(capture.FullName, f.FullName).Replace('\\', '/');
                        if (f.Extension.ToLowerInvariant() is ".txt" or ".log" or ".ini") Add(name, Read(f.FullName)); else zip.CreateEntryFromFile(f.FullName, name);
                    }
            }
            File.Move(temp, file, true);
        }
        catch { try { File.Delete(temp); } catch { } throw; }
    }

    /// <summary>The end of a log, also while the game writes it.</summary>
    private static string Read(string path)
    {
        using var s = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete);
        if (s.Length > MostOfALog) s.Seek(-MostOfALog, SeekOrigin.End);
        using var r = new StreamReader(s);
        return r.ReadToEnd();
    }
}

using System.IO;
using System.Text;

namespace SWGBModern.Core;

/// <summary>What the launcher did, for bug reports. Stays on this PC; the Windows user name is left out.</summary>
public static class LauncherLog
{
    /// <summary>The launcher's own settings. Its log too until a game is found, and if the game's folder can't be written to. SWGBM_SETTINGS: another folder, for tests.</summary>
    public static string Home { get; set; } = Environment.GetEnvironmentVariable("SWGBM_SETTINGS") ?? Own(Environment.SpecialFolder.ApplicationData);
    public static string Folder { get; set; } = Home;
    /// <summary>The launcher's folder in one of the system's. It may not be there yet: without DoNotVerify a missing ~/.local/share gives "", and the path would start wherever the launcher does.</summary>
    public static string Own(Environment.SpecialFolder of) => Path.Combine(Environment.GetFolderPath(of, Environment.SpecialFolderOption.DoNotVerify), "SWGBModern");
    public static string FilePath => Path.Combine(Folder, "launcher.log");
    private const long Limit = 1 << 20;
    private static readonly Lock Door = new();

    public static void Write(string text)
    {
        // a log that cannot be written must never stop the launcher
        try
        {
            lock (Door)
            {
                Directory.CreateDirectory(Folder);
                if (File.Exists(FilePath) && new FileInfo(FilePath).Length > Limit) File.Move(FilePath, Path.Combine(Folder, "launcher.previous.log"), true);
                File.AppendAllText(FilePath, $"{DateTime.Now:yyyy-MM-dd HH:mm:ss.fff}  {Clean(text).ReplaceLineEndings("\r\n    ")}\r\n", new UTF8Encoding(false));
            }
        }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException) { }
    }

    /// <summary>Goes on in another folder and takes the lines written so far along.</summary>
    public static void MoveTo(string folder)
    {
        lock (Door)
        {
            if (string.Equals(folder, Folder, StringComparison.OrdinalIgnoreCase)) return;
            var old = FilePath;
            try
            {
                Directory.CreateDirectory(folder);
                File.AppendAllText(Path.Combine(folder, "launcher.log"), File.Exists(old) ? File.ReadAllText(old) : "", new UTF8Encoding(false));
                Folder = folder;
                File.Delete(old);
            }
            catch (Exception e) when (e is IOException or UnauthorizedAccessException) { }
        }
    }

    /// <summary>Without the name of the Windows user, which is in most paths.</summary>
    public static string Clean(string text)
    {
        string home = Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), homeName = OperatingSystem.IsWindows() ? "%USERPROFILE%" : "~";
        if (home.Length > 3) text = text.Replace(home, homeName, StringComparison.OrdinalIgnoreCase);
        if (home.Length > 3) text = text.Replace(home.Replace('/', '\\'), homeName, StringComparison.OrdinalIgnoreCase);     // as programs under Wine write it
        return text.Replace("\\" + Environment.UserName + "\\", "\\%USERNAME%\\", StringComparison.OrdinalIgnoreCase)
                   .Replace("/" + Environment.UserName + "/", "/%USERNAME%/", StringComparison.OrdinalIgnoreCase);
    }
}

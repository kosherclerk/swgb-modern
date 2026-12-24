using System.Diagnostics;
using System.IO;
using Microsoft.Win32;

namespace SWGBModern.Core;

/// <summary>The Steam version only runs while Steam does, and Steam checks that the player owns it.</summary>
public static class Steam
{
    internal const string App = "356500";
    private const string Key = @"Software\Valve\Steam";

    /// <summary>
    /// On Linux only Steam itself can run its version, with Proton. With the launch options
    /// "...SWGBModern" %command% it starts the launcher and passes everything it would have run.
    /// </summary>
    public static (string[] Before, string Program)? Command { get; private set; }
    public static void Take(string[] arguments)
    {
        int at = Array.FindLastIndex(arguments, a => a.EndsWith(".exe", StringComparison.OrdinalIgnoreCase));
        if (!OperatingSystem.IsWindows() && at > 0) Command = (arguments[..at], arguments[at]);
    }

    /// <summary>Running, and someone is signed in.</summary>
    public static bool Ready()
    {
        if (!OperatingSystem.IsWindows()) return Command != null;
        using var k = Registry.CurrentUser.OpenSubKey(Key + @"\ActiveProcess");
        if (k?.GetValue("pid") is not int pid || pid == 0 || k.GetValue("ActiveUser") is not int user || user == 0) return false;
        try { using var p = Process.GetProcessById(pid); return p.ProcessName.Equals("steam", StringComparison.OrdinalIgnoreCase); }
        catch (Exception e) when (e is ArgumentException or InvalidOperationException) { return false; }
    }

    /// <summary>False if there is no Steam on this PC.</summary>
    public static bool Start()
    {
        if (!OperatingSystem.IsWindows()) return false;
        using var k = Registry.CurrentUser.OpenSubKey(Key);
        if (k?.GetValue("SteamExe") is not string exe || !File.Exists(exe)) return false;
        using var p = Process.Start(new ProcessStartInfo(exe) { UseShellExecute = true });
        return true;
    }

    /// <summary>Names the app, as Steam does for a game it starts. Otherwise the game ends and has Steam start its own copy.</summary>
    public static void Name(ProcessStartInfo start) { start.Environment["SteamAppId"] = App; start.Environment["SteamGameId"] = App; }
}

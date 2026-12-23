using System.Diagnostics;
using Microsoft.Win32;

namespace SWGBModern.Core;

/// <summary>The Steam version only runs while Steam does, and Steam checks that the player owns it.</summary>
public static class Steam
{
    private const string App = "356500", Key = @"Software\Valve\Steam";

    /// <summary>Running, and someone is signed in.</summary>
    public static bool Ready()
    {
        using var k = Registry.CurrentUser.OpenSubKey(Key + @"\ActiveProcess");
        if (k?.GetValue("pid") is not int pid || pid == 0 || k.GetValue("ActiveUser") is not int user || user == 0) return false;
        try { using var p = Process.GetProcessById(pid); return p.ProcessName.Equals("steam", StringComparison.OrdinalIgnoreCase); }
        catch (Exception e) when (e is ArgumentException or InvalidOperationException) { return false; }
    }

    /// <summary>False if there is no Steam on this PC.</summary>
    public static bool Start()
    {
        using var k = Registry.CurrentUser.OpenSubKey(Key);
        if (k?.GetValue("SteamExe") is not string exe || !System.IO.File.Exists(exe)) return false;
        using var p = Process.Start(new ProcessStartInfo(exe) { UseShellExecute = true });
        return true;
    }

    /// <summary>Names the app, as Steam does for a game it starts. Otherwise the game ends and has Steam start its own copy.</summary>
    public static void Name(ProcessStartInfo start) { start.Environment["SteamAppId"] = App; start.Environment["SteamGameId"] = App; }
}

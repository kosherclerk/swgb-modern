using System.ComponentModel;
using System.Diagnostics;
using System.IO;

namespace SWGBModern.Core;

/// <summary>What happens between Play and the running program, for every version of the game.</summary>
public static class GameStart
{
    private const int NeedsAdministrator = 740;     // ERROR_ELEVATION_REQUIRED

    /// <summary>Linux: the last game was started for Wayland.</summary>
    public static bool OnWayland { get; private set; }

    /// <summary>Starts the game. If it ends on Wayland before its window opens, it gets a second try on X11.</summary>
    public static async Task<Process> StartWithFallback(string exePath, bool fourGb)
    {
        var game = await Task.Run(() => Start(exePath, fourGb));
        if (!OnWayland || await GameProcess.WaitForWindow(game, exePath, TimeSpan.FromSeconds(8)) != StartResult.Ended) return game;
        LauncherLog.Write("the game ended before its window opened: once more on X11");
        game.Dispose();
        return await Task.Run(() => { Wine.WaitUntilIdle(); return Start(exePath, fourGb, x11: true); });
    }

    /// <summary>x11: on Linux not for Wayland, even if that is there.</summary>
    public static Process Start(string exePath, bool fourGb, bool x11 = false)
    {
        bool steam = Installer.IsSteam(exePath);
        var installer = new Installer(Path.GetDirectoryName(exePath)!);
        var program = installer.Program(exePath, fourGb);
        LauncherLog.Write((steam ? "Steam version\n" : "") + GameProcess.Facts(program));
        Process game;
        try { game = Run(program, steam, x11); }
        catch (Win32Exception e) when (OperatingSystem.IsWindows() && e.NativeErrorCode == NeedsAdministrator && program == exePath)
        {
            // "Run as administrator" in the program's properties, an old piece of advice for this
            // game. The game does not need it, and Windows ties it to the original's name.
            LauncherLog.Write("Windows wants administrator rights for the original program: starting a copy");
            game = Run(installer.Program(exePath, false, otherName: true), steam, x11);
        }
        LauncherLog.Write($"started, process {game.Id}");
        return game;
    }

    private static Process Run(string program, bool steam, bool x11)
    {
        if (!OperatingSystem.IsWindows()) return RunOnLinux(program, x11);
        var start = new ProcessStartInfo(program)
        {
            WorkingDirectory = Path.GetDirectoryName(program)!,
            UseShellExecute = false,
            // The game's own intro player does not work on modern Windows;
            // the mod plays the intros itself ([Video] PlayIntro).
            Arguments = "NOSTARTUP",
        };
        if (steam) Steam.Name(start);
        return Process.Start(start) ?? throw new InvalidOperationException(T("Windows did not start the program."));
    }

    private static Process RunOnLinux(string program, bool x11)
    {
        OnWayland = false;
        var log = Path.Combine(LogFolder.Of(Path.GetDirectoryName(program)!), "wine.log");
        ProcessStartInfo start;
        if (Steam.Command is { } command)       // Steam started the launcher in place of the game: its Proton runs the program
            start = Wine.Command(log, command.Before[0], [.. command.Before.Skip(1), program, "NOSTARTUP"], false);
        else
        {
            var wine = Wine.Program ?? throw new InvalidOperationException(T("Wine wasn't found. Install it with your package manager."));
            if (!Wine.PrefixMade) Wine.MakePrefix();
            // On Wayland the desktop decides where a window opens: only on X11 the mod can choose the monitor
            bool monitor = new IniFile(Path.Combine(Path.GetDirectoryName(program)!, Installer.IniName)).GetString("Display", "Monitor", "") != "";
            OnWayland = !x11 && !monitor && Wine.Wayland;
            start = Wine.Command(log, wine, [program, "NOSTARTUP"], OnWayland);
            LauncherLog.Write("the game's window: " + (OnWayland ? "Wayland" : "X11"));
        }
        // the mod draws at another pace then, and Wine doesn't tell it
        start.Environment["SWGBM_XWAYLAND"] = !OnWayland && Wine.WaylandDesktop ? "1" : "0";
        start.Environment["SWGBM_READY"] = Wine.PathOf(GameProcess.ExpectWindow());
        start.WorkingDirectory = Path.GetDirectoryName(program)!;
        return Process.Start(start) ?? throw new InvalidOperationException(T("The game did not start."));
    }
}

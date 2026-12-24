using System.ComponentModel;
using System.Diagnostics;
using System.IO;

namespace SWGBModern.Core;

/// <summary>What happens between Play and the running program, for every version of the game.</summary>
public static class GameStart
{
    private const int NeedsAdministrator = 740;     // ERROR_ELEVATION_REQUIRED

    public static Process Start(string exePath, bool fourGb)
    {
        bool steam = Installer.IsSteam(exePath);
        var installer = new Installer(Path.GetDirectoryName(exePath)!);
        var program = installer.Program(exePath, fourGb);
        LauncherLog.Write((steam ? "Steam version\n" : "") + GameProcess.Facts(program));
        Process game;
        try { game = Run(program, steam); }
        catch (Win32Exception e) when (e.NativeErrorCode == NeedsAdministrator && program == exePath)
        {
            // "Run as administrator" in the program's properties, an old piece of advice for this
            // game. The game does not need it, and Windows ties it to the original's name.
            LauncherLog.Write("Windows wants administrator rights for the original program: starting a copy");
            game = Run(installer.Program(exePath, false, otherName: true), steam);
        }
        LauncherLog.Write($"started, process {game.Id}");
        return game;
    }

    private static Process Run(string program, bool steam)
    {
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
}

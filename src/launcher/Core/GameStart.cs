using System.Diagnostics;
using System.IO;

namespace SWGBModern.Core;

/// <summary>What happens between Play and the running program, for every version of the game.</summary>
public static class GameStart
{
    public static Process Start(string exePath, bool fourGb)
    {
        bool steam = Installer.IsSteam(exePath);
        var program = new Installer(Path.GetDirectoryName(exePath)!).Program(exePath, fourGb);
        LauncherLog.Write((steam ? "Steam version\n" : "") + GameProcess.Facts(program));
        var start = new ProcessStartInfo(program)
        {
            WorkingDirectory = Path.GetDirectoryName(program)!,
            UseShellExecute = false,
            // The game's own intro player does not work on modern Windows;
            // the mod plays the intros itself ([Video] PlayIntro).
            Arguments = "NOSTARTUP",
        };
        if (steam) Steam.Name(start);
        var game = Process.Start(start) ?? throw new InvalidOperationException("Windows did not start the program.");
        LauncherLog.Write($"started, process {game.Id}");
        return game;
    }
}

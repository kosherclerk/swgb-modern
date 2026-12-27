// The launcher's own Linux setup, one step at a time and without its window. tools/test/distro.sh calls it in
// clean systems. Never used on a player's PC: "install" really installs packages.
using System.Diagnostics;
using SWGBModern.Core;

public static class DistroTest
{
    public static int Run(string[] args)
    {
        var system = Distro.This();
        switch (args[0])
        {
            case "info": Console.WriteLine($"{system.Name}|{system.Manager}|{system.Needs32}|{system.NoWinetricks}"); return 0;
            // the lines for a terminal: Wine without and with the 32-bit package, winetricks
            case "wine": Console.WriteLine((system with { Needs32 = args[1] == "32" }).Command(true, false)); return 0;
            case "winetricks": Console.WriteLine(system.Command(false, true)); return 0;
            case "winetricks run": Console.WriteLine(LinuxSetup.DirectPlayCommand); return 0;
            // the button in the window
            case "install":
                if (args.Length > 1) system = system with { Needs32 = true };
                if (system.Script(LinuxSetup.NeedsWine || args.Length > 1, !LinuxSetup.HasWinetricks) is not { } script) { Console.WriteLine("nothing to install"); return 3; }
                Console.WriteLine(script);
                try { return LinuxSetup.Install(script).Result ? 0 : 1; } catch (AggregateException e) { Console.WriteLine(e.InnerException!.Message); return 1; }
            case "works": var works = !LinuxSetup.NeedsWine && LinuxSetup.Works(); Console.WriteLine($"{Wine.VersionText()}, 32-bit programs: {works}");
                if (!works && !LinuxSetup.NeedsWine) Why();
                return works ? 0 : 1;
            case "has directplay": return LinuxSetup.NeedsDirectPlay ? 1 : 0;
            case "directplay":
                try { LinuxSetup.InstallDirectPlay(default).Wait(); } catch (AggregateException e) { Console.WriteLine(e.InnerException!.Message); return 1; }
                return LinuxSetup.NeedsDirectPlay ? 1 : 0;
            // a Windows program, started as the game is
            case "run":
                var log = Path.Combine(LauncherLog.Home, "run.log");
                using (var p = Process.Start(Wine.Command(log, Wine.Program!, [Wine.PathOf(args[1])], false))!)
                {
                    if (!p.WaitForExit(TimeSpan.FromMinutes(2))) { p.Kill(true); Console.WriteLine("did not end"); }
                    Console.Write(File.ReadAllText(log)); return p.HasExited ? p.ExitCode : 9;
                }
            default: return 2;
        }
    }

    /// <summary>After a failed check: the same with other ways to start it, and what Wine says.</summary>
    private static void Why()
    {
        var log = Path.Combine(LauncherLog.Home, "why.log");
        Environment.SetEnvironmentVariable("WINEPREFIX", Path.Combine(LauncherLog.Home, "why"));       // the launcher's own stays as it is
        foreach (var a in new string[][] { ["wineboot", "--init"], [@"C:\windows\syswow64\cmd.exe", "/c", "exit 42"], [@"C:\windows\syswow64\cmd.exe", "/c", "exit", "42"], ["cmd", "/c", "exit", "42"], [@"C:\windows\syswow64\cmd.exe", "/c", "echo %PROCESSOR_ARCHITECTURE% %PROCESSOR_ARCHITEW6432%"] })
        {
            using var p = Process.Start(Wine.Command(log, Wine.Program!, a, false))!;
            if (!p.WaitForExit(TimeSpan.FromMinutes(1))) p.Kill(true);
            Console.WriteLine($"      {string.Join(" | ", a)}: code {(p.HasExited ? p.ExitCode : -1)}");
            foreach (var line in File.ReadLines(log).Where(l => l.Trim() != "").Take(8)) Console.WriteLine("        " + line);
        }
    }
}

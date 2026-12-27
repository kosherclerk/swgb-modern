using System.Diagnostics;
using System.IO;

namespace SWGBModern.Core;

/// <summary>
/// Linux: installs what the game needs, only with the package manager of the player's Linux. The launcher downloads
/// no programs itself. Nothing starts before the player has agreed to it (LinuxDialog).
/// </summary>
public static class LinuxSetup
{
    private static string LogFile => Path.Combine(LauncherLog.Home, "wine setup.log");

    public static bool NeedsWine => Wine.Program == null;
    public static bool NeedsDirectPlay => !Wine.HasDirectPlay(Wine.Prefix);
    public static bool HasWinetricks => Wine.Find("winetricks") != null;

    /// <summary>Set by Works: there is a Wine, but it can't run the game.</summary>
    public static bool WineFails { get; private set; }

    /// <summary>
    /// Whether this Wine can run a 32-bit program, which is what the game is. In many Linux versions the 64-bit Wine
    /// can do that alone, others have a package of its own for it (Distro.Needs32). Tried instead of asking for a certain version, once for each Wine; makes the prefix.
    /// </summary>
    public static bool Works(CancellationToken stop = default)
    {
        WineFails = false;
        bool made = !Wine.PrefixMade;
        if (Wine.Chosen != null) { if (made) Wine.MakePrefix(stop); return true; }            // the player's own decision
        string version = Wine.VersionText() + " " + Wine.Program, done = Path.Combine(Wine.Prefix, "swgbmodern.txt");
        if (File.Exists(done) && File.ReadAllText(done) == version) return true;
        if (!(made ? InNewFolder(stop) : Runs32()))
        {
            // Wine doesn't add the 32-bit part to a folder made without it. So a new one, and the old one back if that is no better.
            if (made) { PutAside(); WineFails = true; }
            else
            {
                PutAside();
                if (!InNewFolder(stop)) { Wine.WaitUntilIdle(); Directory.Delete(Wine.Prefix, true); Directory.Move(Wine.Prefix + ".old", Wine.Prefix); WineFails = true; }
            }
        }
        LauncherLog.Write($"a 32-bit program with {version}: {(WineFails ? "does not run" : "runs")}");
        if (!WineFails) File.WriteAllText(done, version);
        return !WineFails;
    }

    /// <summary>With some versions, wineboot ends while the 32-bit part of the folder is still being made (seen with Debian's 10.0).</summary>
    private static bool InNewFolder(CancellationToken stop)
    {
        Wine.MakePrefix(stop);
        bool idle = Wine.WaitUntilIdle(60);
        for (int i = 0; ; i++)
        {
            if (Runs32()) return true;
            if (idle || i == 10) return false;
            if (stop.WaitHandle.WaitOne(3000)) stop.ThrowIfCancellationRequested();
        }
    }

    /// <summary>The program has to say itself that it is a 32-bit one: Wine 6 without its 32-bit part starts the 64-bit cmd.exe in its place.</summary>
    private static bool Runs32()
    {
        var registry = Path.Combine(Wine.Prefix, "system.reg");
        bool only32 = File.Exists(registry) && File.ReadLines(registry).Take(10).Contains("#arch=win32");
        using var p = Process.Start(Wine.Command(LogFile, Wine.Program!, [only32 ? "cmd" : @"C:\windows\syswow64\cmd.exe", "/c", "if %PROCESSOR_ARCHITECTURE%==x86 exit 42"], Wine.Wayland))!;
        if (!p.WaitForExit(TimeSpan.FromMinutes(1))) p.Kill(true);
        return p.HasExited && p.ExitCode == 42;
    }

    /// <summary>
    /// Runs the package manager as administrator. The system asks for the password, the launcher never sees it.
    /// False if the player closed that question. script: from Distro, never anything typed or read.
    /// </summary>
    public static async Task<bool> Install(string script)
    {
        LauncherLog.Write("installing: " + script);
        using var p = Process.Start(new ProcessStartInfo("pkexec", ["/bin/sh", "-c", script]) { UseShellExecute = false, RedirectStandardOutput = true, RedirectStandardError = true })!;
        Task<string> said = p.StandardOutput.ReadToEndAsync(), wrong = p.StandardError.ReadToEndAsync();
        await p.WaitForExitAsync();                 // never stopped halfway: that can leave the package manager broken
        await File.WriteAllTextAsync(LogFile, await said + await wrong);
        LauncherLog.Write($"the package manager ended with code {p.ExitCode}");
        if (p.ExitCode == 126) return false;        // pkexec: dismissed
        if (p.ExitCode != 0) throw new IOException(T("The packages couldn't be installed. To see the reason, enter the command in a terminal or open \"wine setup.log\" in the logs folder."));
        return true;
    }

    /// <summary>The same as InstallDirectPlay for a terminal.</summary>
    public static string DirectPlayCommand
    {
        get
        {
            var home = Environment.GetFolderPath(Environment.SpecialFolder.UserProfile);
            var folder = OperatingSystem.IsLinux() && home != "" && Wine.Prefix.StartsWith(home + "/") ? "$HOME" + Wine.Prefix[home.Length..] : Wine.Prefix;
            var server = Wine.Server is { } s && Wine.Find("wineserver") == null ? $"WINESERVER={s} " : "";
            return $"{server}WINEPREFIX=\"{folder}\" winetricks -q directplay";
        }
    }

    /// <summary>
    /// Microsoft's DirectPlay, with the winetricks of the player's Linux. The game can't create a network game with
    /// Wine's own. winetricks gets Microsoft's file itself, checks it and keeps it in its cache.
    /// </summary>
    public static async Task InstallDirectPlay(CancellationToken stop)
    {
        var start = Wine.Command(LogFile, Wine.Find("winetricks")!, ["-q", "directplay"], false);
        start.Environment["WINE"] = Wine.Program;
        if (Wine.Server is { } server) start.Environment["WINESERVER"] = server;        // winetricks stops if it can't find that itself
        using var p = Process.Start(start)!;
        try { await p.WaitForExitAsync(stop); }
        catch (OperationCanceledException) { p.Kill(true); throw; }
        LauncherLog.Write($"winetricks ended with code {p.ExitCode}, DirectPlay: {!NeedsDirectPlay}");
        if (NeedsDirectPlay) throw new IOException(T("DirectPlay couldn't be installed. Check your internet connection and try again. You can find details in \"wine setup.log\" in the logs folder."));
    }

    /// <summary>A new, empty Wine folder for the game. The old one stays beside it until the next time.</summary>
    public static void Reset()
    {
        PutAside();
        Wine.MakePrefix();
    }

    private static void PutAside()
    {
        Wine.WaitUntilIdle();
        var old = Wine.Prefix + ".old";
        if (Directory.Exists(old)) Directory.Delete(old, true);
        if (Directory.Exists(Wine.Prefix)) Directory.Move(Wine.Prefix, old);
    }
}

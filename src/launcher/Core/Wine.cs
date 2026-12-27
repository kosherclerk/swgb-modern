using System.Diagnostics;
using System.IO;
using System.Text;

namespace SWGBModern.Core;

/// <summary>
/// Runs the game on Linux. It gets a Wine folder ("prefix") of its own, so nothing in the player's
/// other ones changes. WINE and WINEPREFIX choose another Wine or prefix, as for other programs.
/// </summary>
public static class Wine
{
    // Wine 11 takes ddraw and dsound from the game's folder by itself. Said here too, because
    // the player's settings for a prefix can prefer Wine's own. The rest: no questions about installing .NET and a browser engine, no menu entries.
    private const string Overrides = "ddraw,dsound=n,b;mscoree,mshtml=;winemenubuilder.exe=";

    /// <summary>Proton has one for itself: each of the two would rebuild the folder of the other.</summary>
    public static string Prefix => Environment.GetEnvironmentVariable("WINEPREFIX") is { Length: > 0 } own ? own
        : Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "SWGBModern", UsesProton ? "wine-proton" : "wine");

    /// <summary>The wine program, or null if there is none. With Proton it is umu. That goes before the system's Wine: the player asked for it.</summary>
    public static string? Program => Chosen ?? (UsesProton ? Proton.Umu : Find("wine"));

    /// <summary>The one the player named with WINE=.</summary>
    public static string? Chosen => Environment.GetEnvironmentVariable("WINE") is { Length: > 0 } own ? Find(own) : null;
    public static bool UsesProton => Chosen == null && Proton.Current != null && Proton.Umu != null;

    /// <summary>A program in the PATH.</summary>
    public static string? Find(string name) => name.Contains('/') ? File.Exists(name) ? name : null
        : (Environment.GetEnvironmentVariable("PATH") ?? "").Split(':', StringSplitOptions.RemoveEmptyEntries).Select(d => Path.Combine(d, name)).FirstOrDefault(File.Exists);

    /// <summary>
    /// Whether the game can draw on the Wayland desktop itself. Otherwise it uses X11, which Wayland
    /// desktops have too (XWayland). Wine 11 is the oldest one this was tried with. Starting the
    /// launcher with WAYLAND_DISPLAY= (empty) means X11 for both.
    /// </summary>
    public static bool Wayland => Environment.GetEnvironmentVariable("WAYLAND_DISPLAY") is { Length: > 0 } && (UsesProton || Program is { } wine && HasWaylandDriver(wine) && Version(wine) >= 11);

    /// <summary>Whether the desktop is a Wayland one, also when the player asked for X11 with WAYLAND_DISPLAY= (empty).</summary>
    public static bool WaylandDesktop => Environment.GetEnvironmentVariable("WAYLAND_DISPLAY") is { Length: > 0 }
        || "wayland".Equals(Environment.GetEnvironmentVariable("XDG_SESSION_TYPE"), StringComparison.OrdinalIgnoreCase);

    private static bool HasWaylandDriver(string wine)
    {
        // wine is often a link: /usr/bin/wine -> /opt/wine-stable/bin/wine
        var real = File.ResolveLinkTarget(wine, true)?.FullName ?? wine;
        var top = Path.GetDirectoryName(Path.GetDirectoryName(real)) ?? "/usr";
        return new[] { "lib/wine", "lib64/wine", "lib/x86_64-linux-gnu/wine", "lib" }.Any(d => File.Exists(Path.Combine(top, d, "x86_64-unix", "winewayland.so")));
    }

    private static int Version(string wine) => Major(VersionText(wine));

    /// <summary>"wine-11.23 (Staging)", or nothing when it doesn't run.</summary>
    public static string VersionText(string? wine = null)
    {
        if (wine == null && UsesProton) return Proton.Version;
        wine ??= Program;
        if (wine == null) return "";
        try
        {
            using var p = Process.Start(new ProcessStartInfo(wine, "--version") { UseShellExecute = false, RedirectStandardOutput = true, RedirectStandardError = true })!;
            var text = p.StandardOutput.ReadToEndAsync();
            if (!p.WaitForExit(5000)) { p.Kill(true); return ""; }
            return text.Result.Trim();
        }
        catch (Exception e) when (e is System.ComponentModel.Win32Exception or InvalidOperationException or AggregateException) { return ""; }
    }

    /// <summary>11 of "wine-11.23 (Staging)".</summary>
    public static int Major(string version) => int.TryParse(new string([.. version.SkipWhile(c => !char.IsAsciiDigit(c)).TakeWhile(char.IsAsciiDigit)]), out var n) ? n : 0;

    /// <summary>What the game has to call a file: Wine shows the whole disk as drive Z.</summary>
    public static string PathOf(string path) => "Z:" + Path.GetFullPath(path).Replace('/', '\\');

    public static bool PrefixMade => File.Exists(Path.Combine(Prefix, "system.reg"));

    /// <summary>Makes the prefix, which takes half a minute. Wine would do it at the first start too, but then nobody knows what it waits for.</summary>
    public static void MakePrefix() => MakePrefix(default);

    /// <summary>With Proton, umu also gets Valve's runtime here if it is missing (about 200 MB), so this can take long.</summary>
    public static void MakePrefix(CancellationToken stop)
    {
        Directory.CreateDirectory(Prefix);
        LauncherLog.Write($"making the Wine prefix {Prefix}");
        using var p = Process.Start(Command(Path.Combine(LauncherLog.Home, "wine setup.log"), Program!, ["wineboot", "--init"], Wayland))!;
        for (var t = Stopwatch.StartNew(); !p.WaitForExit(500);)
        {
            if (stop.IsCancellationRequested) { p.Kill(true); stop.ThrowIfCancellationRequested(); }
            if (t.Elapsed < TimeSpan.FromMinutes(UsesProton ? 30 : 5)) continue;
            p.Kill(true);
            throw new InvalidOperationException(T("Wine didn't finish setting up. Try again, or start another Windows program with Wine to see whether it works."));
        }
        LauncherLog.Write($"wineboot ended with code {p.ExitCode}, prefix made: {PrefixMade}");
        if (UsesProton && !PrefixMade) throw new IOException(T("Proton couldn't be set up. Check your internet connection and try again. The file \"wine setup.log\" in the log folder says more."));
    }

    /// <summary>
    /// Waits, ten seconds at most, until nothing runs in the prefix any more. Wine chooses between
    /// Wayland and X11 when the first program starts there, for all that follow.
    /// </summary>
    public static void WaitUntilIdle()
    {
        if (Program is not { } wine || UsesProton) return;       // umu waits by itself
        var server = Path.Combine(Path.GetDirectoryName(File.ResolveLinkTarget(wine, true)?.FullName ?? wine)!, "wineserver");
        if ((File.Exists(server) ? server : Find("wineserver")) is not { } found) return;
        using var p = Process.Start(Command(Path.Combine(LauncherLog.Home, "wine setup.log"), found, ["-w"], false))!;
        if (!p.WaitForExit(TimeSpan.FromSeconds(10))) p.Kill(true);
    }

    /// <summary>A program with Wine's settings. What it prints goes to the log file, also after the launcher has closed.</summary>
    public static ProcessStartInfo Command(string log, string program, IEnumerable<string> arguments, bool wayland)
    {
        Directory.CreateDirectory(Path.GetDirectoryName(log)!);
        var start = new ProcessStartInfo("/bin/sh") { UseShellExecute = false };
        foreach (var a in new[] { "-c", "exec \"$@\" >\"$SWGBM_LOG\" 2>&1 </dev/null", "sh", program }.Concat(arguments)) start.ArgumentList.Add(a);
        var env = start.Environment;
        env["SWGBM_LOG"] = log;
        env["WINEPREFIX"] = Prefix;
        env["WINEDLLOVERRIDES"] = env.TryGetValue("WINEDLLOVERRIDES", out var more) && !string.IsNullOrEmpty(more) ? more + ";" + Overrides : Overrides;
        if (string.IsNullOrEmpty(env.TryGetValue("WINEDEBUG", out var debug) ? debug : null)) env["WINEDEBUG"] = "fixme-all";      // its errors are enough
        if (UsesProton && program == Program)
        {
            env["PROTONPATH"] = Proton.Current;
            env["GAMEID"] = "umu-default";
            env["PROTON_ENABLE_WAYLAND"] = wayland ? "1" : "0";
            env["UMU_RUNTIME_UPDATE"] = PrefixMade ? "0" : "1";       // Valve's runtime only changes together with Proton. A missing one is always downloaded.
        }
        else if (wayland) env.Remove("DISPLAY");      // Wine prefers X11 as long as there is one
        return start;
    }

    /// <summary>Version and place, for the logs.</summary>
    public static string Describe()
    {
        if (Program is not { } wine) return "Wine: not found";
        if (UsesProton) return $"Wine: {Proton.Version} with {wine}, prefix {Prefix}";
        try
        {
            var start = new ProcessStartInfo(wine, "--version") { UseShellExecute = false, RedirectStandardOutput = true, RedirectStandardError = true };
            using var p = Process.Start(start)!;
            var text = p.StandardOutput.ReadToEndAsync();
            if (!p.WaitForExit(5000)) { p.Kill(true); return $"Wine: {wine} doesn't answer"; }
            return $"Wine: {text.Result.Trim()}, {wine}, prefix {Prefix}";
        }
        catch (Exception e) when (e is System.ComponentModel.Win32Exception or InvalidOperationException or AggregateException) { return $"Wine: {wine}, {e.Message}"; }
    }

    /// <summary>
    /// Whether a prefix has Microsoft's DirectPlay. The game starts with Wine's own, but can't create a
    /// network game with it. Wine writes "Wine builtin DLL" (or "placeholder") behind the first header of its files.
    /// </summary>
    public static bool HasDirectPlay(string prefix)
    {
        string windows = Path.Combine(prefix, "drive_c", "windows"), wow = Path.Combine(windows, "syswow64");
        return new[] { "dplayx.dll", "dpwsockx.dll" }.All(f =>
        {
            var file = Path.Combine(Directory.Exists(wow) ? wow : Path.Combine(windows, "system32"), f);
            if (!File.Exists(file)) return false;
            using var s = File.OpenRead(file); var start = new byte[0x60];
            return s.ReadAtLeast(start, start.Length, false) == start.Length && !Encoding.ASCII.GetString(start, 0x40, 0x20).StartsWith("Wine ");
        });
    }

    // ------------------------------------------------------------ registry
    // Read from Wine's file, because starting Wine for it takes a second or more. Written by Wine's own
    // regedit: while a program runs, the registry is in memory and the file only follows later.
    private static readonly Dictionary<(string Key, string Name), int?> Written = [];
    private static DateTime _written;

    /// <summary>A number under HKEY_CURRENT_USER, or null.</summary>
    public static int? ReadNumber(string key, string name)
    {
        var file = Path.Combine(Prefix, "user.reg");
        if (!File.Exists(file)) return null;
        if (File.GetLastWriteTimeUtc(file) <= _written && Written.TryGetValue((key, name), out var fresh)) return fresh;
        return Number(File.ReadLines(file), key, name);
    }

    /// <summary>Finds a number in the text of user.reg: [Software\\Name] time, then "Value"=dword:0000002a.</summary>
    public static int? Number(IEnumerable<string> lines, string key, string name)
    {
        string head = "[" + key.Replace(@"\", @"\\") + "]", value = "\"" + name + "\"=dword:";
        bool inside = false;
        foreach (var line in lines)
        {
            if (line.StartsWith('[')) inside = line.StartsWith(head, StringComparison.OrdinalIgnoreCase);
            else if (inside && line.StartsWith(value, StringComparison.OrdinalIgnoreCase) && int.TryParse(line.AsSpan(value.Length), System.Globalization.NumberStyles.HexNumber, null, out var n)) return n;
        }
        return null;
    }

    /// <summary>null deletes the value.</summary>
    public static void WriteNumbers(string key, IReadOnlyDictionary<string, int?> values)
    {
        var text = new StringBuilder($"REGEDIT4\r\n\r\n[HKEY_CURRENT_USER\\{key}]\r\n");
        foreach (var (n, v) in values) text.Append($"\"{n}\"={(v is { } x ? $"dword:{x:x8}" : "-")}\r\n");
        Import(text.ToString());
        _written = DateTime.UtcNow.AddSeconds(1);
        foreach (var (n, v) in values) Written[(key, n)] = v;
    }

    /// <summary>text: a .reg file.</summary>
    public static void Import(string text)
    {
        if (Program is not { } wine) throw new IOException(T("Wine wasn't found. Install it with your package manager."));
        if (!PrefixMade) MakePrefix();
        var file = Path.Combine(Path.GetTempPath(), $"swgbm-{Guid.NewGuid():N}.reg");
        File.WriteAllText(file, text, Encoding.ASCII);
        try
        {
            using var p = Process.Start(Command(Path.Combine(LauncherLog.Home, "wine setup.log"), wine, ["regedit", "/S", PathOf(file)], Wayland))!;
            if (!p.WaitForExit(TimeSpan.FromMinutes(1)) || p.ExitCode != 0) throw new IOException(T("Wine couldn't change the settings."));
        }
        finally { File.Delete(file); }
    }
}

using System.ComponentModel;
using System.Diagnostics;
using System.IO;
using System.Runtime.InteropServices;
using System.Runtime.Versioning;
using System.Text;
using Microsoft.Win32;

namespace SWGBModern.Core;

public enum StartResult { Window, Ended, NoWindow }

/// <summary>Watches a started game, and finds out where one hangs that never opens its window.</summary>
public static class GameProcess
{
    private const uint QueryLimited = 0x1000;
    [DllImport("kernel32.dll", SetLastError = true)] private static extern IntPtr OpenProcess(uint access, bool inherit, int id);
    [DllImport("kernel32.dll", SetLastError = true)] private static extern IntPtr OpenThread(uint access, bool inherit, int id);
    [DllImport("kernel32.dll")] private static extern bool CloseHandle(IntPtr h);
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode)] private static extern bool QueryFullProcessImageNameW(IntPtr process, uint flags, StringBuilder name, ref int size);
    [DllImport("kernel32.dll")] private static extern uint Wow64SuspendThread(IntPtr thread);
    [DllImport("kernel32.dll")] private static extern uint ResumeThread(IntPtr thread);
    [DllImport("kernel32.dll")] private static extern bool Wow64GetThreadContext(IntPtr thread, byte[] context);
    [DllImport("kernel32.dll")] private static extern bool ReadProcessMemory(IntPtr process, IntPtr at, byte[] to, nint size, out nint read);
    [DllImport("dbghelp.dll", SetLastError = true)] private static extern bool MiniDumpWriteDump(IntPtr process, int id, SafeHandle file, uint type, IntPtr exception, IntPtr user, IntPtr callback);

    [SupportedOSPlatform("windows")]
    private static string PathOf(int id)
    {
        var h = OpenProcess(QueryLimited, false, id);
        if (h == IntPtr.Zero) return "";
        try { var s = new StringBuilder(1024); int n = s.Capacity; return QueryFullProcessImageNameW(h, 0, s, ref n) ? s.ToString() : ""; }
        finally { CloseHandle(h); }
    }

    /// <summary>The game if it runs already, also as a copy (Installer.Program).</summary>
    public static Process? Running(string exe)
    {
        var all = Installer.Copies.Select(c => Path.ChangeExtension(exe, c)).Append(exe).ToArray();
        if (!OperatingSystem.IsWindows()) { var them = OnLinux(all); foreach (var p in them.Skip(1)) p.Dispose(); return them.FirstOrDefault(); }
        Process? found = null;
        foreach (var p in Process.GetProcesses())
        {
            if (found == null && p.ProcessName.StartsWith(Path.GetFileNameWithoutExtension(exe), StringComparison.OrdinalIgnoreCase) && all.Contains(PathOf(p.Id), StringComparer.OrdinalIgnoreCase)) found = p;
            else p.Dispose();
        }
        return found;
    }

    /// <summary>
    /// The game first, then programs that have it as their argument. Wine runs a 32-bit program in a
    /// process of its own, so the one that was started is not the game, nor its parent.
    /// </summary>
    private static List<Process> OnLinux(string[] programs)
    {
        var them = new List<(Process P, bool Argument)>();
        foreach (var p in Process.GetProcesses())
        {
            var line = ReadProc(p.Id, "cmdline");
            if (IsGame(line, WorkingFolder(p.Id), programs)) them.Add((p, !IsGame(line.Split('\0')[0], WorkingFolder(p.Id), programs)));
            else p.Dispose();
        }
        return [.. them.OrderBy(t => t.Argument).Select(t => t.P)];
    }

    /// <summary>Whether a started game has ended. started: what GameStart returned.</summary>
    public static bool Ended(Process started, string exe)
    {
        if (!started.HasExited) return false;
        if (OperatingSystem.IsWindows()) return true;
        using var game = Running(exe);
        return game == null;
    }

    public static async Task End(Process started, string exe)
    {
        LauncherLog.Write($"ending process {started.Id}");
        var all = new List<Process>();
        if (!OperatingSystem.IsWindows()) all.AddRange(OnLinux([.. Installer.Copies.Select(c => Path.ChangeExtension(exe, c)), exe]));
        foreach (var p in all.Append(started))
            try { p.Kill(); await p.WaitForExitAsync(new CancellationTokenSource(5000).Token); }
            catch (Exception e) when (e is InvalidOperationException or OperationCanceledException or Win32Exception) { }   // ended by itself, or takes longer
        foreach (var p in all) p.Dispose();
    }

    // Under Wine the process has the program's Windows or Linux path as its name or first argument, and the game's folder as its own.
    public static bool IsGame(string commandLine, string? folder, string[] programs)
    {
        return commandLine.Split('\0').Take(2).Select(a => a.Replace('\\', '/')).Any(name => programs.Any(p => name.EndsWith(p, StringComparison.OrdinalIgnoreCase) ||
            name[(name.LastIndexOf('/') + 1)..].Equals(Path.GetFileName(p), StringComparison.OrdinalIgnoreCase) && folder == Path.GetDirectoryName(p)));
    }

    private static string? WorkingFolder(int id)
    {
        try { return new FileInfo($"/proc/{id}/cwd").LinkTarget; }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException) { return null; }
    }

    private static string ReadProc(int id, string file)
    {
        try { return File.ReadAllText($"/proc/{id}/{file}"); }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException) { return ""; }
    }

    // Linux: a file the mod makes when its window is there (window.cpp). Windows of a Wayland desktop can't be listed.
    private static string? _ready;
    internal static string ExpectWindow()
    {
        Directory.CreateDirectory(LauncherLog.Home);
        _ready = Path.Combine(LauncherLog.Home, "game.window");
        File.Delete(_ready);
        return _ready;
    }

    /// <summary>Null if nobody can tell: on Linux for a game on Wayland that this launcher didn't start.</summary>
    public static bool? HasWindow(Process game, string exe)
    {
        if (OperatingSystem.IsWindows()) return game.MainWindowHandle != IntPtr.Zero;
        if (_ready != null) return File.Exists(_ready);
        return X11.HasWindow([.. Installer.Copies.Select(c => Path.GetFileName(Path.ChangeExtension(exe, c))), Path.GetFileName(exe), "steam_app_" + Steam.App]) is true ? true : null;
    }

    public static async Task<StartResult> WaitForWindow(Process game, string exe, TimeSpan patience)
    {
        Stopwatch t = Stopwatch.StartNew(), gone = new();
        while (true)
        {
            // on Linux the game may need a moment to follow the program that starts it
            if (!Ended(game, exe)) gone.Reset();
            else if (OperatingSystem.IsWindows() || gone.Elapsed > TimeSpan.FromSeconds(3)) return StartResult.Ended;
            else gone.Start();
            if (!game.HasExited) game.Refresh();
            if (!gone.IsRunning && HasWindow(game, exe) == true) return StartResult.Window;
            if (OperatingSystem.IsWindows() && WindowsAsks()) t.Restart();      // the game waits for the player's answer
            if (t.Elapsed > patience) return StartResult.NoWindow;
            await Task.Delay(100);
        }
    }

    /// <summary>Windows offers to install a feature such as DirectPlay, or is installing it.</summary>
    private static bool WindowsAsks()
    {
        var all = Process.GetProcessesByName("fondue");
        foreach (var p in all) p.Dispose();
        return all.Length > 0;
    }

    /// <summary>The PC and the program about to start.</summary>
    public static string Facts(string exe)
    {
        var s = new StringBuilder(OperatingSystem.IsWindows() ? WindowsFacts(exe) : LinuxFacts());
        foreach (var f in new[] { exe }.Concat(Directory.EnumerateFiles(Path.GetDirectoryName(exe)!, "*.dll", GamePath.AnyCase)))
            s.Append($"\n{Path.GetFileName(f)}: {new FileInfo(f).Length} bytes, {File.GetLastWriteTime(f):yyyy-MM-dd}");
        return s.ToString();
    }

    private static string LinuxFacts()
    {
        static string Value(string file, string name) { try { return File.ReadLines(file).FirstOrDefault(l => l.StartsWith(name))?[name.Length..].Trim(' ', '\t', ':', '=', '"') ?? "?"; } catch (Exception e) when (e is IOException or UnauthorizedAccessException) { return "?"; } }
        var s = new StringBuilder($"{Value("/etc/os-release", "PRETTY_NAME")}, Linux {Environment.OSVersion.Version}, {Value("/proc/cpuinfo", "model name")}, {Environment.ProcessorCount} threads");
        s.Append($"\ndesktop: {Environment.GetEnvironmentVariable("XDG_CURRENT_DESKTOP")}, {Environment.GetEnvironmentVariable("XDG_SESSION_TYPE")}");
        if (Directory.Exists("/sys/class/drm"))
            foreach (var card in Directory.EnumerateDirectories("/sys/class/drm", "card?").Order())
                s.Append($"\ngraphics: {Value(card + "/device/uevent", "DRIVER")}, {Value(card + "/device/uevent", "PCI_ID")}");
        return s.Append('\n').Append(Wine.Describe()).ToString();
    }

    [SupportedOSPlatform("windows")]
    private static string WindowsFacts(string exe)
    {
        static object? Value(RegistryKey root, string key, string name) { try { using var k = root.OpenSubKey(key); return k?.GetValue(name); } catch { return null; } }
        var s = new StringBuilder();
        s.Append($"Windows {Environment.OSVersion.Version}, {Value(Registry.LocalMachine, @"HARDWARE\DESCRIPTION\System\CentralProcessor\0", "ProcessorNameString")}, {Environment.ProcessorCount} threads");
        for (int i = 0; i < 6; i++)
        {
            var key = $@"SYSTEM\CurrentControlSet\Control\Class\{{4d36e968-e325-11ce-bfc1-08002be10318}}\{i:0000}";
            if (Value(Registry.LocalMachine, key, "DriverDesc") is string gpu) s.Append($"\ngraphics: {gpu}, driver {Value(Registry.LocalMachine, key, "DriverVersion")}");
        }
        s.Append($"\nDirectPlay: {(SystemInfo.DirectPlayInstalled() ? "installed" : "missing")}");
        foreach (var root in new[] { Registry.CurrentUser, Registry.LocalMachine })
            if (Value(root, @"Software\Microsoft\Windows NT\CurrentVersion\AppCompatFlags\Layers", exe) is string layers) s.Append($"\ncompatibility settings: {layers}");
        return s.ToString();
    }

    private sealed record Module(string Name, string Path, long Base, long Size);

    /// <summary>CPU use, loaded files and what the busiest threads are doing. Takes about two seconds.</summary>
    public static string Report(Process game)
    {
        if (!OperatingSystem.IsWindows()) return $"process {game.Id}, command {ReadProc(game.Id, "cmdline").Replace('\0', ' ')}\n{ReadProc(game.Id, "status")}";
        var s = new StringBuilder();
        try
        {
            var modules = new List<Module>();
            try { foreach (ProcessModule m in game.Modules) modules.Add(new(m.ModuleName, m.FileName, m.BaseAddress, m.ModuleMemorySize)); }
            catch (Exception e) when (e is Win32Exception or InvalidOperationException) { s.Append($"modules: {e.Message}\n"); }
            var before = Times(game); var cpu = game.TotalProcessorTime; var t = Stopwatch.StartNew();
            Thread.Sleep(1000);
            game.Refresh();
            var after = Times(game);
            s.Append($"process {game.Id}: {(game.TotalProcessorTime - cpu).TotalSeconds / t.Elapsed.TotalSeconds:P0} of one core, {after.Count} threads, {game.WorkingSet64 >> 20} MB, started {game.StartTime:HH:mm:ss}");
            foreach (var (id, time) in after.OrderByDescending(x => x.Value - before.GetValueOrDefault(x.Key)).Take(3))
                s.Append($"\nthread {id}, {(time - before.GetValueOrDefault(id)).TotalMilliseconds:0} ms in that second{Where(game.Id, id, modules)}");
            var windows = Environment.GetFolderPath(Environment.SpecialFolder.Windows);
            s.Append("\nloaded: " + string.Join(", ", modules.Select(m => m.Path.StartsWith(windows, StringComparison.OrdinalIgnoreCase) ? m.Name : m.Path)));
        }
        catch (Exception e) when (e is Win32Exception or InvalidOperationException) { s.Append($"\nthe report ended early: {e.Message}"); }
        return s.ToString();
    }

    [SupportedOSPlatform("windows")]
    private static Dictionary<int, TimeSpan> Times(Process p)
    {
        var all = new Dictionary<int, TimeSpan>();
        foreach (ProcessThread t in p.Threads) { try { all[t.Id] = t.TotalProcessorTime; } catch (Exception e) when (e is Win32Exception or InvalidOperationException) { } }
        return all;
    }

    /// <summary>Where a thread of the 32-bit game is, eight times, and the calls that led there.</summary>
    [SupportedOSPlatform("windows")]
    private static string Where(int processId, int threadId, List<Module> modules)
    {
        const uint contextControl = 0x10001; const int eip = 0xB8, esp = 0xC4;     // WOW64_CONTEXT
        string Name(uint a) => modules.FirstOrDefault(m => a >= m.Base && a < m.Base + m.Size) is { } m ? $"{m.Name}+{a - m.Base:x}" : $"{a:x}";
        IntPtr process = OpenProcess(0x410, false, processId), thread = OpenThread(0x4A, false, threadId);
        try
        {
            if (process == IntPtr.Zero || thread == IntPtr.Zero) return ": no access";
            var places = new List<string>(); var stack = new byte[8192]; nint got = 0;
            for (int i = 0; i < 8; i++)
            {
                var c = new byte[716]; BitConverter.GetBytes(contextControl).CopyTo(c, 0);
                if (Wow64SuspendThread(thread) == uint.MaxValue) return ": no access";
                bool ok;
                try
                {
                    ok = Wow64GetThreadContext(thread, c);
                    if (ok) for (nint size = stack.Length; size >= 512; size /= 2) if (ReadProcessMemory(process, (IntPtr)BitConverter.ToUInt32(c, esp), stack, size, out got)) break;
                }
                finally { ResumeThread(thread); }
                if (ok) places.Add(Name(BitConverter.ToUInt32(c, eip)));
                Thread.Sleep(30);
            }
            // numbers on the stack that point right behind a call instruction
            var calls = new List<string>(); var code = new byte[7];
            for (int i = 0; i + 4 <= got && calls.Count < 24; i += 4)
            {
                uint a = BitConverter.ToUInt32(stack, i);
                if (!modules.Any(m => a >= m.Base + 0x1000 && a < m.Base + m.Size) || !ReadProcessMemory(process, (IntPtr)(a - 7), code, 7, out _)) continue;
                if (code[2] == 0xE8 || code[1] == 0xFF && (code[2] & 0x38) == 0x10 || code[4] == 0xFF && (code[5] & 0x38) == 0x10 || code[5] == 0xFF && (code[6] & 0x38) == 0x10) calls.Add(Name(a));
            }
            return $"\n  at {string.Join(", ", places)}\n  called from {string.Join(", ", calls)}";
        }
        finally { if (thread != IntPtr.Zero) CloseHandle(thread); if (process != IntPtr.Zero) CloseHandle(process); }
    }

    /// <summary>Saves a dump beside the crash dumps and returns its path; the ten newest are kept, as the game does.</summary>
    public static string? Dump(Process game, string logDir)
    {
        if (!OperatingSystem.IsWindows()) return null;
        var dir = Path.Combine(logDir, LogFolder.Dumps);
        var file = Path.Combine(dir, $"swgb-{DateTime.Now:yyyyMMdd-HHmmss}-stuck.dmp");
        try
        {
            Directory.CreateDirectory(dir);
            bool ok;
            using (var f = File.Create(file)) ok = MiniDumpWriteDump(game.Handle, game.Id, f.SafeFileHandle, 0x1041, 0, 0, 0);   // data of the modules, memory pointed to, thread times
            if (!ok) { File.Delete(file); return null; }
            foreach (var old in Directory.GetFiles(dir, "swgb-*.dmp").OrderDescending(StringComparer.OrdinalIgnoreCase).Skip(10)) File.Delete(old);
            return file;
        }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException or Win32Exception or InvalidOperationException) { LauncherLog.Write("dump: " + e.Message); return null; }
    }
}

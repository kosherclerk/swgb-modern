using System.Diagnostics;
using System.IO;
using System.Net.Http;
using System.Runtime.InteropServices;
using System.Text.Json;

namespace SWGBModern.Core;

/// <summary>What the automatic setup downloads. Umu is null when the player's Linux has it already.</summary>
public sealed record ProtonRelease(string Version, SetupFile File, SetupFile? Umu);

/// <summary>
/// Linux without a usable Wine: Proton, started by umu. Lutris and Heroic do the same. umu runs it in Valve's
/// container, which has the libraries it needs, so the Linux version hardly matters.
/// No version is written down here: setup takes the newest one. After that it only changes when the player asks for
/// it, and the one before is kept. GE-Proton, because it can use Wayland (PROTON_ENABLE_WAYLAND).
/// </summary>
public static class Proton
{
    private const string Builds = "GloriousEggroll/proton-ge-custom", Launcher = "Open-Wine-Components/umu-launcher";

    public static string Folder { get; set; } = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "SWGBModern", "proton");
    public static string Api { get; set; } = "https://api.github.com";
    private static string OwnUmu => Path.Combine(Folder, "umu-run");
    private static string Chosen => Path.Combine(Folder, "version.txt");      // the one in use, then the one before

    /// <summary>The program that starts Proton: the one of the player's Linux, or ours.</summary>
    public static string? Umu => Wine.Find("umu-run") ?? Wine.Find(OwnUmu);

    /// <summary>The folder of the Proton in use, or null.</summary>
    public static string? Current => At(0);
    public static string? Previous => At(1);
    public static string Version => Path.GetFileName(Current) ?? "";

    /// <summary>umu is a Python program. Nearly every Linux has Python, but not always one that is new enough.</summary>
    public static bool Possible => RuntimeInformation.OSArchitecture == Architecture.X64 && (Wine.Find("umu-run") != null || PythonIsNewEnough());

    private static string? At(int line)
    {
        if (!File.Exists(Chosen)) return null;
        var name = File.ReadLines(Chosen).Skip(line).FirstOrDefault();
        var folder = Path.Combine(Folder, name ?? "");
        return !string.IsNullOrEmpty(name) && File.Exists(Path.Combine(folder, "proton")) ? folder : null;
    }

    private static bool PythonIsNewEnough()
    {
        try
        {
            using var p = Process.Start(new ProcessStartInfo("python3", ["-c", "import sys; sys.exit(sys.version_info < (3, 10))"]) { UseShellExecute = false, RedirectStandardError = true })!;
            return p.WaitForExit(5000) && p.ExitCode == 0;
        }
        catch (Exception e) when (e is System.ComponentModel.Win32Exception or InvalidOperationException) { return false; }
    }

    /// <summary>The newest versions, as GitHub lists them, with the checksums GitHub states.</summary>
    public static Func<CancellationToken, Task<ProtonRelease>> Newest { get; set; } = async stop =>
    {
        try
        {
            using var http = new HttpClient { Timeout = TimeSpan.FromSeconds(30) };
            http.DefaultRequestHeaders.UserAgent.ParseAdd("SWGBModern-Launcher");
            var (version, proton) = Asset("Proton", Builds, await http.GetStringAsync($"{Api}/repos/{Builds}/releases/latest", stop), IsProton);
            var umu = Wine.Find("umu-run") != null ? null
                : Asset("umu", Launcher, await http.GetStringAsync($"{Api}/repos/{Launcher}/releases/latest", stop), n => n.EndsWith("-zipapp.tar", StringComparison.Ordinal)).File;
            return new ProtonRelease(version, proton with { Name = version }, umu);
        }
        catch (Exception e) when (e is HttpRequestException or JsonException or KeyNotFoundException || e is TaskCanceledException && !stop.IsCancellationRequested)
        {
            LauncherLog.Write("looking for Proton: " + e.Message);
            throw new IOException(T("The newest version couldn't be looked up on github.com. Check your internet connection and try again."), e);
        }
    };

    /// <summary>GE-Proton11-20-x86_64.tar.gz, before that GE-Proton10-1.tar.gz. The others are for ARM.</summary>
    public static bool IsProton(string file) => file.StartsWith("GE-Proton", StringComparison.Ordinal) && file.EndsWith(".tar.gz", StringComparison.Ordinal)
        && !file.Contains("aarch64", StringComparison.Ordinal) && !file.Contains("arm64", StringComparison.Ordinal);

    /// <summary>release: GitHub's description of one.</summary>
    public static (string Version, SetupFile File) Asset(string name, string repository, string release, Func<string, bool> wanted)
    {
        using var doc = JsonDocument.Parse(release);
        var version = doc.RootElement.GetProperty("tag_name").GetString() ?? "";
        foreach (var a in doc.RootElement.GetProperty("assets").EnumerateArray())
        {
            if (!wanted(a.GetProperty("name").GetString() ?? "")) continue;
            string url = a.GetProperty("browser_download_url").GetString() ?? "", digest = a.TryGetProperty("digest", out var g) ? g.GetString() ?? "" : "";
            // only this project's own file, and only one that can be checked. The version becomes the name of a folder.
            if (!url.StartsWith($"https://github.com/{repository}/releases/download/", StringComparison.Ordinal) && !Api.StartsWith("http://127.0.0.1", StringComparison.Ordinal)
                || !digest.StartsWith("sha256:", StringComparison.Ordinal) || version == "" || version.Any(c => !char.IsAsciiLetterOrDigit(c) && c is not ('-' or '.' or '_')) || version.StartsWith('.')) break;
            return (version, new($"{name} {version}", url, a.GetProperty("size").GetInt64(), digest[7..]));
        }
        throw new KeyNotFoundException($"no usable file in {repository} {version}");
    }

    /// <summary>Downloads and unpacks it. The one in use so far is kept, older ones are removed.</summary>
    public static async Task Get(ProtonRelease r, Action<double> progress, Action unpacking, CancellationToken stop)
    {
        Directory.CreateDirectory(Folder);
        if (new DriveInfo(Folder).AvailableFreeSpace < r.File.Size * 5) throw new IOException(F($"There isn't enough free space on the disk. About {r.File.Size * 5 / 1e9:0} GB are needed."));
        if (r.Umu != null)
        {
            var file = await LinuxSetup.Fetch(r.Umu, _ => { }, stop);
            var folder = Path.Combine(Folder, "umu.part");
            await Unpack(file, folder, 0, stop);                       // umu/umu-run
            File.Move(Path.Combine(folder, "umu", "umu-run"), OwnUmu, true);
            Directory.Delete(folder, true); File.Delete(file);
        }
        string to = Path.Combine(Folder, r.Version), part = to + ".part";
        if (!File.Exists(Path.Combine(to, "proton")))
        {
            var file = await LinuxSetup.Fetch(r.File, progress, stop);
            unpacking();
            try { await Unpack(file, part, 1, stop); Directory.Move(part, to); }
            finally { if (Directory.Exists(part)) Directory.Delete(part, true); }
            File.Delete(file);
        }
        Use(to, Current ?? Previous);
        foreach (var d in Directory.GetDirectories(Folder)) if (d != Current && d != Previous) Directory.Delete(d, true);
    }

    public static void GoBack() { if (Previous is { } before) Use(before, Current); }

    /// <summary>Back to the Wine of the player's Linux. Proton stays on the disk for the next time.</summary>
    public static void Stop() { if (Current is { } now) File.WriteAllLines(Chosen, ["", Path.GetFileName(now)]); }

    private static void Use(string folder, string? before)
    {
        File.WriteAllLines(Chosen, before == null || before == folder ? [Path.GetFileName(folder)] : [Path.GetFileName(folder), Path.GetFileName(before)]);
        LauncherLog.Write($"Proton: {Path.GetFileName(folder)}, before: {Path.GetFileName(before)}");
    }

    /// <summary>With tar, which every Linux has: it keeps the links and permissions in Proton as they are.</summary>
    private static async Task Unpack(string file, string folder, int strip, CancellationToken stop)
    {
        if (Directory.Exists(folder)) Directory.Delete(folder, true);
        Directory.CreateDirectory(folder);
        using var tar = Process.Start(new ProcessStartInfo("tar", ["-xf", file, "-C", folder, $"--strip-components={strip}"]) { UseShellExecute = false, RedirectStandardError = true })!;
        try
        {
            var said = await tar.StandardError.ReadToEndAsync(stop);
            await tar.WaitForExitAsync(stop);
            LauncherLog.Write($"unpacked {Path.GetFileName(file)}: code {tar.ExitCode} {said.Trim()}");
        }
        catch (OperationCanceledException) { tar.Kill(true); tar.WaitForExit(); throw; }
        if (tar.ExitCode != 0) throw new IOException(F($"{Path.GetFileName(file)} couldn't be unpacked. The launcher's log says why."));
    }
}

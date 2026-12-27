using System.Diagnostics;
using System.IO;
using System.Net.Http;
using System.Security.Cryptography;

namespace SWGBModern.Core;

/// <summary>A file of somebody else that the launcher can download: always this exact one.</summary>
public sealed record SetupFile(string Name, string Url, long Size, string Sha256)
{
    public string From => new Uri(Url).Host;
    public string Megabytes => $"{Size / 1e6:0} MB";
}

/// <summary>
/// Linux: gets what the game needs, without a terminal and without administrator rights. Everything goes
/// into the launcher's own folders. Nothing is downloaded before the player has agreed to it (LinuxDialog).
/// </summary>
public static class LinuxSetup
{
    /// <summary>The kind that needs no 32-bit libraries of the system. Its programs only need what a desktop has anyway.</summary>
    public static SetupFile WineFile { get; set; } = new("Wine 11.23",
        "https://github.com/Kron4ek/Wine-Builds/releases/download/11.23/wine-11.23-amd64-wow64.tar.xz", 98499932, "9f5cda8a0f5f8ca0e08337fd133952ae49f0eddf9f63a6879ccec47cdfcc294d");

    /// <summary>
    /// DirectX of February 2010, the last one with DirectPlay in it. Microsoft no longer offers it, so this is the
    /// Internet Archive's copy of Microsoft's download. winetricks takes the same one, with the same checksum.
    /// </summary>
    public static SetupFile DirectXFile { get; set; } = new("Microsoft DirectPlay",
        "https://web.archive.org/web/20100205000000id_/https://download.microsoft.com/download/E/E/1/EE17FF74-6C45-4575-9CF4-7FC2597ACD18/directx_feb2010_redist.exe", 109072752, "f6d191e89a963d7cca34f169d30f49eab99c1ed3bb92da73ec43617caaa1e93f");

    private static readonly string[] DirectPlay = ["dplaysvr.exe", "dplayx.dll", "dpmodemx.dll", "dpnet.dll", "dpnhpast.dll", "dpnhupnp.dll", "dpnsvr.exe", "dpwsockx.dll"];
    private static readonly string[] Registered = ["dplayx.dll", "dpnet.dll", "dpnhpast.dll", "dpnhupnp.dll"];

    /// <summary>The oldest Wine the game was tried with.</summary>
    public const int OldestWine = 11;

    public static bool CanGetWine => System.Runtime.InteropServices.RuntimeInformation.OSArchitecture == System.Runtime.InteropServices.Architecture.X64;
    public static bool NeedsWine => Wine.Program == null;
    /// <summary>The version of a Wine that is older than that, otherwise 0. One chosen with WINE= is the player's decision.</summary>
    public static int OldWine => !NeedsWine && string.IsNullOrEmpty(Environment.GetEnvironmentVariable("WINE")) && Wine.Major(Wine.VersionText()) is var v && v < OldestWine ? v : 0;
    public static bool NeedsDirectPlay => !Wine.HasDirectPlay(Wine.Prefix);

    /// <summary>Downloads Wine and unpacks it beside the prefix. An older one there is replaced.</summary>
    public static async Task GetWine(Action<double> progress, CancellationToken stop)
    {
        var file = await Fetch(WineFile, progress, stop);
        string part = Wine.OwnFolder + ".part", old = Wine.OwnFolder + ".old";
        foreach (var left in new[] { part, old }) if (Directory.Exists(left)) Directory.Delete(left, true);
        Directory.CreateDirectory(part);
        try
        {
            var start = new ProcessStartInfo("tar") { UseShellExecute = false, RedirectStandardError = true };
            foreach (var a in new[] { "-xJf", file, "-C", part, "--strip-components=1" }) start.ArgumentList.Add(a);
            using var tar = Process.Start(start)!;
            var said = await tar.StandardError.ReadToEndAsync(stop);
            await tar.WaitForExitAsync(stop);
            LauncherLog.Write($"unpacked Wine: code {tar.ExitCode} {said.Trim()}");
            if (tar.ExitCode != 0 || !File.Exists(Path.Combine(part, "bin", "wine"))) throw new IOException(T("Wine couldn't be unpacked. Install the packages \"tar\" and \"xz\", then try again."));
            if (Directory.Exists(Wine.OwnFolder)) Directory.Move(Wine.OwnFolder, old);
            Directory.Move(part, Wine.OwnFolder);
            if (Directory.Exists(old)) Directory.Delete(old, true);
            File.Delete(file);
        }
        finally { if (Directory.Exists(part)) Directory.Delete(part, true); }
        // It may miss a library that this Linux doesn't have: better said now than at the start of the game
        if (Wine.VersionText() is var says && Wine.Major(says) == 0) { LauncherLog.Write(says); Directory.Delete(Wine.OwnFolder, true); throw new IOException(T("The downloaded Wine doesn't run on this Linux. Install the package \"wine\" with your package manager instead.")); }
    }

    /// <summary>Puts Microsoft's DirectPlay into the prefix, as winetricks does.</summary>
    public static async Task GetDirectPlay(Action<double> progress, CancellationToken stop)
    {
        var file = await Fetch(DirectXFile, progress, stop);
        await Task.Run(() =>
        {
            InstallDirectPlay(File.ReadAllBytes(file));
            File.Delete(file);
        }, stop);
    }

    /// <summary>redist: the self-extracting program. A cabinet in it, dxnt.cab, has the files.</summary>
    public static void InstallDirectPlay(byte[] redist)
    {
        if (Wine.Program is not { } wine) throw new IOException(T("Wine wasn't found. Install it with your package manager."));
        if (!Wine.PrefixMade) Wine.MakePrefix();
        if (!Cabinet.Extract(redist, ["dxnt.cab"]).TryGetValue("dxnt.cab", out var inner)) throw new InvalidDataException(T("The download is corrupted. Nothing was changed. Please try again."));
        var files = Cabinet.Extract(inner, DirectPlay);
        if (files.Count != DirectPlay.Length) throw new InvalidDataException(T("The download is corrupted. Nothing was changed. Please try again."));

        string windows = Path.Combine(Wine.Prefix, "drive_c", "windows"), wow = Path.Combine(windows, "syswow64");
        var folder = Directory.Exists(wow) ? wow : Path.Combine(windows, "system32");
        foreach (var (name, data) in files)
        {
            var to = GamePath.Of(folder, name);
            if (File.Exists(to)) File.Delete(to);          // could be a link to Wine's own file, which must stay as it is
            File.WriteAllBytes(to, data);
        }
        // "native": Microsoft's. Without it Wine takes its own.
        Wine.Import($"REGEDIT4\r\n\r\n[HKEY_CURRENT_USER\\Software\\Wine\\DllOverrides]\r\n" +
            string.Concat(DirectPlay.Select(n => $"\"{(n.EndsWith(".dll") ? n[..^4] : n)}\"=\"native\"\r\n")));
        foreach (var name in Registered)
        {
            using var p = Process.Start(Wine.Command(Path.Combine(LauncherLog.Home, "wine setup.log"), wine, [Directory.Exists(wow) ? @"C:\windows\syswow64\regsvr32.exe" : "regsvr32", "/s", name], Wine.Wayland))!;
            if (!p.WaitForExit(TimeSpan.FromMinutes(1))) p.Kill(true); else LauncherLog.Write($"registered {name}: code {p.ExitCode}");
        }
        LauncherLog.Write($"DirectPlay in {folder}: {Wine.HasDirectPlay(Wine.Prefix)}");
    }

    /// <summary>A new, empty Wine folder for the game. The old one stays beside it until the next time.</summary>
    public static void Reset()
    {
        Wine.WaitUntilIdle();
        var old = Wine.Prefix + ".old";
        if (Directory.Exists(old)) Directory.Delete(old, true);
        if (Directory.Exists(Wine.Prefix)) Directory.Move(Wine.Prefix, old);
        Wine.MakePrefix();
    }

    /// <summary>The file on this disk, exactly the known one. One that is complete already isn't downloaded again.</summary>
    public static async Task<string> Fetch(SetupFile f, Action<double> progress, CancellationToken stop)
    {
        var folder = Path.Combine(LauncherLog.Home, "downloads"); Directory.CreateDirectory(folder);
        string file = Path.Combine(folder, Path.GetFileName(new Uri(f.Url).AbsolutePath)), part = file + ".part";
        if (File.Exists(file) && await Is(file, f)) return file;
        LauncherLog.Write($"downloading {f.Url}");
        try
        {
            using (var http = new HttpClient { Timeout = TimeSpan.FromSeconds(60) })
            {
                http.DefaultRequestHeaders.UserAgent.ParseAdd("SWGBModern-Launcher");
                using var r = await http.GetAsync(f.Url, HttpCompletionOption.ResponseHeadersRead, stop);
                r.EnsureSuccessStatusCode();
                await using var from = await r.Content.ReadAsStreamAsync(stop);
                await using var to = File.Create(part);
                await Download.Copy(from, to, done =>
                {
                    stop.ThrowIfCancellationRequested();
                    if (done > f.Size) throw new InvalidDataException(T("The download is corrupted. Nothing was changed. Please try again."));
                    progress((double)done / f.Size);
                });
            }
            if (!await Is(part, f)) throw new InvalidDataException(T("The download is corrupted. Nothing was changed. Please try again."));
            File.Move(part, file, true);
            return file;
        }
        catch (HttpRequestException e) { LauncherLog.Write(e.Message); throw new IOException(F($"{f.Name} couldn't be downloaded from {f.From}. Check your internet connection and try again."), e); }
        finally { File.Delete(part); }
    }

    private static async Task<bool> Is(string file, SetupFile f)
    {
        if (new FileInfo(file).Length != f.Size) return false;
        await using var s = File.OpenRead(file);
        return Convert.ToHexString(await SHA256.HashDataAsync(s)).Equals(f.Sha256, StringComparison.OrdinalIgnoreCase);
    }
}

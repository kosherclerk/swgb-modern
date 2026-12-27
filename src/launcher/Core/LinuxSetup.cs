using System.Diagnostics;
using System.IO;
using System.Net.Http;
using System.Security.Cryptography;

namespace SWGBModern.Core;

/// <summary>A file of somebody else that the launcher can download. Only one with this checksum is accepted.</summary>
public sealed record SetupFile(string Name, string Url, long Size, string Sha256)
{
    public string From => new Uri(Url).Host;
    public string FileName => Path.GetFileName(new Uri(Url).AbsolutePath);
    public string Megabytes => Size < 1e6 ? "1 MB" : $"{Size / 1e6:0} MB";
}

/// <summary>
/// Linux: gets what the game needs, without a terminal and without administrator rights. Everything goes
/// into the launcher's own folders. Nothing is downloaded before the player has agreed to it (LinuxDialog).
/// </summary>
public static class LinuxSetup
{
    /// <summary>
    /// DirectX of February 2010, the last one with DirectPlay in it. Microsoft no longer offers it, so this is the
    /// Internet Archive's copy of Microsoft's download. winetricks takes the same one, with the same checksum.
    /// The only fixed version here: it is a Windows program that never changes, and the same for every Linux.
    /// </summary>
    public static SetupFile DirectXFile { get; set; } = new("Microsoft DirectPlay",
        "https://web.archive.org/web/20100205000000id_/https://download.microsoft.com/download/E/E/1/EE17FF74-6C45-4575-9CF4-7FC2597ACD18/directx_feb2010_redist.exe", 109072752, "f6d191e89a963d7cca34f169d30f49eab99c1ed3bb92da73ec43617caaa1e93f");

    private static readonly string[] DirectPlay = ["dplaysvr.exe", "dplayx.dll", "dpmodemx.dll", "dpnet.dll", "dpnhpast.dll", "dpnhupnp.dll", "dpnsvr.exe", "dpwsockx.dll"];
    private static readonly string[] Registered = ["dplayx.dll", "dpnet.dll", "dpnhpast.dll", "dpnhupnp.dll"];

    public static bool NeedsWine => Wine.Program == null;
    public static bool NeedsDirectPlay => !Wine.HasDirectPlay(Wine.Prefix);

    /// <summary>Set by Works: there is a Wine, but it can't run the game.</summary>
    public static bool WineFails { get; private set; }

    /// <summary>
    /// Whether this Wine can run a 32-bit program, which is what the game is. Many Linux versions have that part of
    /// Wine in another package. Tried instead of asking for a certain version, once for each Wine; makes the prefix.
    /// </summary>
    public static bool Works(CancellationToken stop = default)
    {
        WineFails = false;
        bool made = !Wine.PrefixMade;
        if (made) Wine.MakePrefix(stop);
        if (Wine.UsesProton || Wine.Chosen != null) return true;            // has everything; the player's own decision
        string version = Wine.VersionText() + " " + Wine.Program, done = Path.Combine(Wine.Prefix, "swgbmodern.txt");
        if (File.Exists(done) && File.ReadAllText(done) == version) return true;
        bool only32 = File.Exists(Path.Combine(Wine.Prefix, "system.reg")) && File.ReadLines(Path.Combine(Wine.Prefix, "system.reg")).Take(10).Contains("#arch=win32");
        using var p = Process.Start(Wine.Command(Path.Combine(LauncherLog.Home, "wine setup.log"), Wine.Program!, [only32 ? "cmd" : @"C:\windows\syswow64\cmd.exe", "/c", "exit 42"], Wine.Wayland))!;
        if (!p.WaitForExit(TimeSpan.FromMinutes(1))) p.Kill(true);
        WineFails = !p.HasExited || p.ExitCode != 42;
        LauncherLog.Write($"a 32-bit program with {version}: {(WineFails ? "does not run" : "runs")}");
        if (!WineFails) { File.WriteAllText(done, version); return true; }
        if (made) PutAside();     // Wine doesn't add the 32-bit part to a folder made without it
        return false;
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

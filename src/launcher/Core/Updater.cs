using System.Diagnostics;
using System.IO;
using System.Net.Http;
using System.Security.Cryptography;
using System.Text.Json;

namespace SWGBModern.Core;

public sealed record ReleaseInfo(string Tag, Version Version, string Notes, string DownloadUrl, string PageUrl, DateTime Published = default, string Sha256 = "");

/// <summary>Checks GitHub Releases and replaces the launcher executable in place.</summary>
public static class Updater
{
    /// <summary>GitHub "owner/repo" the launcher updates from.</summary>
    public const string Repository = "kosherclerk/swgb-modern";
    public static string AssetName => OperatingSystem.IsWindows() ? "SWGBModern.exe" : "SWGBModern-linux-x64";

    private static HttpClient Http()
    {
        var c = new HttpClient { Timeout = TimeSpan.FromSeconds(30) };
        c.DefaultRequestHeaders.UserAgent.ParseAdd("SWGBModern-Launcher");
        c.DefaultRequestHeaders.Accept.ParseAdd("application/vnd.github+json");
        return c;
    }

    /// <summary>The first stable release. The list of versions starts here.</summary>
    public static readonly Version Baseline = new(2, 0, 0);

    public static Version Current => typeof(Updater).Assembly.GetName().Version ?? new Version(0, 0, 0);

    public static async Task<ReleaseInfo?> LatestAsync()
    {
        using var http = Http();
        var json = await http.GetStringAsync($"https://api.github.com/repos/{Repository}/releases/latest");
        using var doc = JsonDocument.Parse(json);
        var root = doc.RootElement;
        string tag = root.GetProperty("tag_name").GetString() ?? "";
        if (!Version.TryParse(tag.TrimStart('v', 'V'), out var ver)) return null;
        var (url, sha) = Asset(root);
        return new ReleaseInfo(tag, ver, root.TryGetProperty("body", out var b) ? b.GetString() ?? "" : "",
                               url, root.TryGetProperty("html_url", out var h) ? h.GetString() ?? "" : "", Sha256: sha);
    }

    /// <summary>The launcher download of a release and the SHA-256 GitHub states for it.</summary>
    private static (string Url, string Sha256) Asset(JsonElement release)
    {
        foreach (var a in release.GetProperty("assets").EnumerateArray())
        {
            if (!string.Equals(a.GetProperty("name").GetString(), AssetName, StringComparison.OrdinalIgnoreCase)) continue;
            string url = a.GetProperty("browser_download_url").GetString() ?? "";
            // only this repository's own releases
            if (!url.StartsWith($"https://github.com/{Repository}/releases/download/", StringComparison.OrdinalIgnoreCase)) return ("", "");
            string digest = a.TryGetProperty("digest", out var g) ? g.GetString() ?? "" : "";
            return (url, digest.StartsWith("sha256:", StringComparison.OrdinalIgnoreCase) ? digest[7..] : "");
        }
        return ("", "");
    }

    /// <summary>Every stable release (see Baseline) that has a launcher download, newest first.</summary>
    public static async Task<List<ReleaseInfo>> AllAsync()
    {
        using var http = Http();
        var json = await http.GetStringAsync($"https://api.github.com/repos/{Repository}/releases?per_page=100");
        using var doc = JsonDocument.Parse(json);
        var list = new List<ReleaseInfo>();
        foreach (var r in doc.RootElement.EnumerateArray())
        {
            if (r.TryGetProperty("draft", out var d) && d.GetBoolean()) continue;
            string tag = r.GetProperty("tag_name").GetString() ?? "";
            if (!Version.TryParse(tag.TrimStart('v', 'V'), out var ver) || ver < Baseline) continue;
            var (url, sha) = Asset(r);
            if (url.Length == 0) continue;
            DateTime.TryParse(r.TryGetProperty("published_at", out var p) ? p.GetString() : null, out var when);
            list.Add(new ReleaseInfo(tag, ver, r.TryGetProperty("body", out var b) ? b.GetString() ?? "" : "", url,
                                     r.TryGetProperty("html_url", out var h) ? h.GetString() ?? "" : "", when, sha));
        }
        return list.OrderByDescending(x => x.Version).ToList();
    }

    public static bool SameVersion(ReleaseInfo r) =>
        new Version(r.Version.Major, r.Version.Minor, Math.Max(0, r.Version.Build)) ==
        new Version(Current.Major, Current.Minor, Math.Max(0, Current.Build));

    public static bool IsNewer(ReleaseInfo r) =>
        new Version(r.Version.Major, r.Version.Minor, Math.Max(0, r.Version.Build)) >
        new Version(Current.Major, Current.Minor, Math.Max(0, Current.Build));

    /// <summary>
    /// Downloads the given launcher (newer or older) next to the current one,
    /// swaps the files and restarts. The started launcher then installs its own
    /// DLLs into the game.
    /// </summary>
    public static async Task DownloadAndRestartAsync(ReleaseInfo r, IProgress<double>? progress, Action quit)
    {
        if (string.IsNullOrEmpty(r.DownloadUrl)) throw new InvalidOperationException(F($"This release doesn't include {AssetName}."));
        if (r.Sha256.Length != 64) throw new InvalidDataException(T("GitHub didn't provide a checksum for this release, so the download can't be verified. Nothing was changed."));
        string self = Environment.ProcessPath ?? throw new InvalidOperationException(T("Could not find the launcher executable."));
        string dir = Path.GetDirectoryName(self)!;
        string tmp = Path.Combine(dir, "SWGBModern.update.tmp");
        try
        {
            await Download(r, tmp, progress);
            if (!OperatingSystem.IsWindows()) File.SetUnixFileMode(tmp, File.GetUnixFileMode(self));       // may be run
        }
        catch { try { File.Delete(tmp); } catch { } throw; }
        string old = self + ".old";
        if (File.Exists(old)) File.Delete(old);
        File.Move(self, old);          // a running exe can be renamed, not overwritten
        try { File.Move(tmp, self); }
        catch { File.Move(old, self); throw; }   // never leave the player without a launcher
        Process.Start(new ProcessStartInfo(self, "--updated") { UseShellExecute = false });
        quit();
    }

    private static async Task Download(ReleaseInfo r, string tmp, IProgress<double>? progress)
    {
        using (var http = Http())
        using (var resp = await http.GetAsync(r.DownloadUrl, HttpCompletionOption.ResponseHeadersRead))
        {
            resp.EnsureSuccessStatusCode();
            long total = resp.Content.Headers.ContentLength ?? -1;
            await using var src = await resp.Content.ReadAsStreamAsync();
            await using var dst = File.Create(tmp);
            var buf = new byte[81920];
            long done = 0;
            int n;
            // the client's own time limit ends with the headers: a dead connection would hang here for good
            async Task<int> Next() { using var quiet = new CancellationTokenSource(TimeSpan.FromSeconds(30)); return await src.ReadAsync(buf, quiet.Token); }
            while ((n = await Next()) > 0)
            {
                await dst.WriteAsync(buf.AsMemory(0, n));
                done += n;
                if (total > 0) progress?.Report((double)done / total);
            }
        }
        // never start a file that is not exactly the published one
        string got;
        await using (var f = File.OpenRead(tmp)) got = Convert.ToHexString(await SHA256.HashDataAsync(f));
        if (!got.Equals(r.Sha256, StringComparison.OrdinalIgnoreCase)) throw new InvalidDataException(T("The download is corrupted. Nothing was changed. Please try again."));
    }

    /// <summary>Removes the previous launcher left behind by an update.</summary>
    public static void CleanupAfterUpdate()
    {
        try
        {
            var old = (Environment.ProcessPath ?? "") + ".old";
            for (int i = 0; i < 20 && File.Exists(old); i++)
            {
                try { File.Delete(old); } catch { Thread.Sleep(250); }
            }
        }
        catch { }
        if (Unpacked.Own is { } own) Unpacked.DeleteOld(own);
    }
}

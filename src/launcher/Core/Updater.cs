using System.Diagnostics;
using System.IO;
using System.Net;
using System.Net.Http;
using System.Security.Cryptography;
using System.Text.Json;
using System.Text.RegularExpressions;

namespace SWGBModern.Core;

public sealed record ReleaseInfo(string Tag, Version Version, string Notes, string DownloadUrl, string PageUrl, DateTime Published = default, string Sha256 = "");

/// <summary>Checks GitHub Releases and replaces the launcher executable in place.</summary>
public static partial class Updater
{
    /// <summary>GitHub "owner/repo" the launcher updates from.</summary>
    public const string Repository = "kosherclerk/swgb-modern";
    public static string AssetName => OperatingSystem.IsWindows() ? "SWGBModern.exe" : "SWGBModern-linux-x64";

    /// <summary>For tests: answers in place of GitHub.</summary>
    public static HttpMessageHandler? Server { get; set; }

    private static HttpClient Http()
    {
        var c = new HttpClient(Server ?? new HttpClientHandler(), Server == null) { Timeout = TimeSpan.FromSeconds(30) };
        c.DefaultRequestHeaders.UserAgent.ParseAdd("SWGBModern-Launcher");
        c.DefaultRequestHeaders.Accept.ParseAdd("application/vnd.github+json");
        return c;
    }

    /// <summary>The first stable release. The list of versions starts here.</summary>
    public static readonly Version Baseline = new(2, 0, 0);

    /// <summary>
    /// GitHub's API answers only 60 requests per hour from one address, which everybody behind it shares: an office, a VPN,
    /// some internet providers. Its web pages have no such limit. So they say what the newest version is, and only for a
    /// newer one the API is asked. If it refuses, the same facts come from the web pages too.
    /// </summary>
    public static async Task<ReleaseInfo?> LatestAsync()
    {
        using var http = Http();
        string page;
        using (var r = await http.SendAsync(new HttpRequestMessage(HttpMethod.Head, $"{Site}/releases/latest")))
        {
            r.EnsureSuccessStatusCode();
            page = r.RequestMessage?.RequestUri?.ToString() ?? "";       // it leads to the page of the newest version
        }
        if (!page.StartsWith($"{Site}/releases/tag/", StringComparison.OrdinalIgnoreCase)) return null;
        string tag = page[(page.LastIndexOf('/') + 1)..];
        if (!Version.TryParse(tag.TrimStart('v', 'V'), out var ver)) return null;
        var found = new ReleaseInfo(tag, ver, "", "", page);
        if (!IsNewer(found)) return found;
        try
        {
            using var doc = JsonDocument.Parse(await Api(http, $"releases/tags/{tag}"));
            var (url, sha) = Asset(doc.RootElement);
            return found with { Notes = doc.RootElement.TryGetProperty("body", out var b) ? b.GetString() ?? "" : "", DownloadUrl = url, Sha256 = sha };
        }
        catch (Exception refused) when (refused is HttpRequestException or TaskCanceledException)
        {
            LauncherLog.Write($"update: GitHub's API didn't answer ({refused.Message}), using its web pages");
            string sums = "", feed = "";
            try { sums = await http.GetStringAsync($"{Site}/releases/download/{tag}/{SumsName}"); } catch (Exception e) when (e is HttpRequestException or TaskCanceledException) { }
            if (Sum(sums) is not { } sha) throw;                        // nothing is installed that can't be checked
            try { feed = await http.GetStringAsync($"{Site}/releases.atom"); } catch (Exception e) when (e is HttpRequestException or TaskCanceledException) { }
            return found with { Notes = FeedNotes(feed, tag) is { Length: > 0 } notes ? notes : page, DownloadUrl = $"{Site}/releases/download/{tag}/{AssetName}", Sha256 = sha };
        }
    }

    private const string Site = "https://github.com/" + Repository;
    /// <summary>A file of each release with the SHA-256 of its other files, as sha256sum writes it.</summary>
    private const string SumsName = "SHA256SUMS";

    private static string? Sum(string sums) => sums.Split('\n').Select(l => l.Trim().Split(' ', 2))
        .FirstOrDefault(l => l.Length == 2 && l[0].Length == 64 && l[1].TrimStart(' ', '*') == AssetName)?[0];

    [GeneratedRegex(@"<entry>.*?</entry>", RegexOptions.Singleline)] private static partial Regex Entry { get; }
    [GeneratedRegex(@"<content[^>]*>(.*?)</content>", RegexOptions.Singleline)] private static partial Regex Content { get; }
    [GeneratedRegex(@"<[^>]+>")] private static partial Regex Mark { get; }

    /// <summary>The notes of a version from the feed of all releases, as plain text.</summary>
    private static string FeedNotes(string feed, string tag)
    {
        var entry = Entry.Matches(feed).Select(m => m.Value).FirstOrDefault(e => e.Contains($"/releases/tag/{tag}\""));
        if (entry == null) return "";
        string html = WebUtility.HtmlDecode(Content.Match(entry).Groups[1].Value);
        return WebUtility.HtmlDecode(Mark.Replace(html.Replace("<li>", "- ").Replace("<h3>", "\n").Replace("<p>", "\n"), "")).Trim();
    }

    /// <summary>An answer of GitHub's API. When it refuses because of its limit, the error says so, and until when.</summary>
    private static async Task<string> Api(HttpClient http, string what)
    {
        using var r = await http.GetAsync($"https://api.github.com/repos/{Repository}/{what}");
        if (r.StatusCode is HttpStatusCode.Forbidden or HttpStatusCode.TooManyRequests)
        {
            string First(string name) => r.Headers.TryGetValues(name, out var v) ? v.First() : "";
            if (First("X-RateLimit-Remaining") == "0")
            {
                var until = long.TryParse(First("X-RateLimit-Reset"), out var t) ? DateTimeOffset.FromUnixTimeSeconds(t).LocalDateTime : DateTime.Now.AddHours(1);
                throw new HttpRequestException(F($"GitHub allows only a limited number of requests per hour from one network, and yours has reached that limit. Please try again after {until:t}, or download the file from the project page."), null, r.StatusCode);
            }
        }
        r.EnsureSuccessStatusCode();
        return await r.Content.ReadAsStringAsync();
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
        using var doc = JsonDocument.Parse(await Api(http, "releases?per_page=100"));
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

    public static bool SameVersion(ReleaseInfo r) => Order(r.Version, Installer.FullVersion) == 0;
    public static bool IsNewer(ReleaseInfo r) => Order(r.Version, Installer.FullVersion) > 0;

    /// <summary>
    /// Above 0 if the release is newer than the running launcher. All four numbers count: 2.1.5, then the hotfix 2.1.5.1,
    /// then 2.1.6. A test build like 2.1.5-test.3 comes before the release with its number. Up to 2.1.4, launchers
    /// compared three numbers only, so they don't see a hotfix of their own version.
    /// </summary>
    public static int Order(Version release, string running)
    {
        int test = running.IndexOf('-');
        if (!Version.TryParse(test < 0 ? running : running[..test], out var own)) return 1;
        int order = Four(release).CompareTo(Four(own));
        return order == 0 && test >= 0 ? 1 : order;
        static Version Four(Version v) => new(v.Major, v.Minor, Math.Max(0, v.Build), Math.Max(0, v.Revision));
    }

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
            string old = self + ".old";
            if (File.Exists(old)) File.Delete(old);
            File.Move(self, old);          // a running exe can be renamed, not overwritten
            try { File.Move(tmp, self); }
            catch { File.Move(old, self); throw; }   // never leave the player without a launcher
        }
        catch { try { File.Delete(tmp); } catch { } throw; }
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
            await Core.Download.Copy(src, dst, done => { if (total > 0) progress?.Report((double)done / total); });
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

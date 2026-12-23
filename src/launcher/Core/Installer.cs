using System.IO;
using System.Reflection;
using System.Security.Cryptography;
using System.Text.Json;

namespace SWGBModern.Core;

public enum InstallState { NotInstalled, Installed, Outdated, Damaged }

public sealed class Manifest
{
    public string Version { get; set; } = "";
    public DateTime InstalledAt { get; set; }
    /// <summary>Installed file name (relative to Game dir) -> SHA-256.</summary>
    public Dictionary<string, string> Files { get; set; } = new();
    /// <summary>Files that existed before installation and were moved to the backup folder.</summary>
    public List<string> BackedUp { get; set; } = new();
    /// <summary>Generated helper files (e.g. 4 GB executable copies).</summary>
    public List<string> Generated { get; set; } = new();
}

/// <summary>
/// Installs the embedded mod DLLs into the game folder. Nothing of the
/// original game is lost: files the mod replaces (e.g. another ddraw.dll
/// wrapper, or see CdMusicFile) are moved to SWGBModern\backup and restored on uninstall.
/// </summary>
public sealed class Installer
{
    public static readonly string[] PayloadFiles = { "ddraw.dll", "dsound.dll" };
    public const string IniName = "SWGBModern.ini";
    public string GameDir { get; }
    private string ModDir => Path.Combine(GameDir, "SWGBModern");
    private string ManifestPath => Path.Combine(ModDir, "manifest.json");
    private string BackupDir => Path.Combine(ModDir, "backup");

    public Installer(string gameDir) { GameDir = gameDir; }

    public static string Version =>
        Assembly.GetExecutingAssembly().GetName().Version is { } v ? $"{v.Major}.{v.Minor}.{v.Build}" + (v.Revision > 0 ? $" test {v.Revision}" : "") : "0.0.0";

    public static byte[]? Payload(string name)
    {
        using var s = Assembly.GetExecutingAssembly().GetManifestResourceStream("payload/" + name);
        if (s == null) return null;
        using var ms = new MemoryStream();
        s.CopyTo(ms);
        return ms.ToArray();
    }

    /// <summary>
    /// Whether a DLL is one of ours, of any version: they all hold the name of the
    /// settings file. The manifest can be missing or out of date, and taking our
    /// own DLL for the player's would "restore" it when uninstalling.
    /// </summary>
    public static bool IsOurs(string dll) =>
        File.Exists(dll) && File.ReadAllBytes(dll).AsSpan().IndexOf(System.Text.Encoding.Unicode.GetBytes(IniName)) >= 0;

    private static string Sha(byte[] data) => Convert.ToHexString(SHA256.HashData(data));
    private static string ShaFile(string path) => File.Exists(path) ? Sha(File.ReadAllBytes(path)) : "";

    public Manifest? LoadManifest()
    {
        try { return File.Exists(ManifestPath) ? JsonSerializer.Deserialize<Manifest>(File.ReadAllText(ManifestPath)) : null; }
        catch { return null; }
    }

    private void SaveManifest(Manifest m)
    {
        Directory.CreateDirectory(ModDir);
        SafeFile.WriteText(ManifestPath, JsonSerializer.Serialize(m, new JsonSerializerOptions { WriteIndented = true }));
    }

    public InstallState State()
    {
        var m = LoadManifest();
        if (m == null) return PayloadFiles.Any(f => IsOurs(Path.Combine(GameDir, f))) ? InstallState.Damaged : InstallState.NotInstalled;
        foreach (var (file, hash) in m.Files)
            if (ShaFile(Path.Combine(GameDir, file)) != hash) return InstallState.Damaged;
        foreach (var f in PayloadFiles)
        {
            var p = Payload(f);
            if (p != null && (!m.Files.TryGetValue(f, out var h) || h != Sha(p))) return InstallState.Outdated;
        }
        if (CdMusicFile.FixedIn(GameDir) != null) return InstallState.Outdated;
        return InstallState.Installed;
    }

    public void Install()
    {
        var m = LoadManifest() ?? new Manifest();
        Directory.CreateDirectory(BackupDir);
        foreach (var f in PayloadFiles)
        {
            var data = Payload(f) ?? throw new InvalidOperationException($"This launcher build does not contain {f}.");
            var target = Path.Combine(GameDir, f);
            // also another wrapper put there after ours was installed
            if (File.Exists(target) && !IsOurs(target) && ShaFile(target) != m.Files.GetValueOrDefault(f))
            {
                File.Copy(target, Path.Combine(BackupDir, f), true);
                if (!m.BackedUp.Contains(f)) m.BackedUp.Add(f);
                SaveManifest(m);                       // known even if the next step fails
            }
            WriteWithRetry(target, data);
            m.Files[f] = Sha(data);
        }
        if (CdMusicFile.FixedIn(GameDir) is { } music)
        {
            var target = Path.Combine(GameDir, CdMusicFile.Name);
            File.Copy(target, Path.Combine(BackupDir, CdMusicFile.Name), true);
            if (!m.BackedUp.Contains(CdMusicFile.Name)) m.BackedUp.Add(CdMusicFile.Name);
            SaveManifest(m);
            WriteWithRetry(target, music);
            m.Files[CdMusicFile.Name] = Sha(music);
            LauncherLog.Write("replaced GOG's old win32.dll, which can stop the game while it loads; the original is in SWGBModern\\backup");
        }
        else if (m.Files.TryGetValue(CdMusicFile.Name, out var was) && ShaFile(Path.Combine(GameDir, CdMusicFile.Name)) != was)
        {
            m.Files.Remove(CdMusicFile.Name); m.BackedUp.Remove(CdMusicFile.Name);     // the player has a newer one now: it stays
        }
        var ini = Path.Combine(GameDir, IniName);
        if (!File.Exists(ini) && Payload(IniName) is { } defIni) File.WriteAllBytes(ini, defIni);
        m.Version = Version;
        m.InstalledAt = DateTime.Now;
        SaveManifest(m);
    }

    public void Uninstall(bool keepSettings)
    {
        // The manifest can be lost: our own DLLs are recognised without it, and
        // whatever is in the backup folder is the player's.
        var m = LoadManifest() ?? new Manifest();
        foreach (var f in PayloadFiles.Union(m.Files.Keys))
        {
            var p = Path.Combine(GameDir, Path.GetFileName(f));   // names only: the manifest is a plain file
            // Not deleted quietly: with the game running it stays, and the backup would be lost below.
            if (File.Exists(p) && (IsOurs(p) || ShaFile(p) == m.Files.GetValueOrDefault(f))) File.Delete(p);
        }
        foreach (var g in m.Generated) TryDelete(Path.Combine(GameDir, Path.GetFileName(g)));
        foreach (var b in PayloadFiles.Union(m.BackedUp))
        {
            var src = Path.Combine(BackupDir, Path.GetFileName(b));
            var to = Path.Combine(GameDir, Path.GetFileName(b));
            if (File.Exists(src) && !IsOurs(src) && !File.Exists(to)) File.Copy(src, to);
        }
        foreach (var f in new[] { "SWGBModern.log", "SWGBModern.previous.log", "SWGBModern_frame.bmp", "SWGBModern.start" }) TryDelete(Path.Combine(GameDir, f));
        if (!keepSettings) TryDelete(Path.Combine(GameDir, IniName));
        try
        {
            if (Directory.Exists(ModDir))
            {
                foreach (var f in Directory.GetFiles(ModDir)) File.Delete(f);
                foreach (var d in Directory.GetDirectories(ModDir))
                    if (!keepSettings || !Path.GetFileName(d).Equals("captures", StringComparison.OrdinalIgnoreCase)) Directory.Delete(d, true);
                if (!Directory.EnumerateFileSystemEntries(ModDir).Any()) Directory.Delete(ModDir);
            }
        }
        catch { }
        try { var cd = Path.Combine(GameDir, "CrashDumps"); if (Directory.Exists(cd) && !keepSettings) Directory.Delete(cd, true); } catch { }
    }

    /// <summary>
    /// Creates "&lt;exe&gt;.4gb.exe": an identical copy with the Large Address Aware
    /// header flag, so the 32-bit game can use 4 GB instead of 2 GB on 64-bit
    /// Windows. The original executable is never modified.
    /// </summary>
    public string LargeAddressAwareCopy(string exePath)
    {
        string copy = Path.Combine(Path.GetDirectoryName(exePath)!, Path.GetFileNameWithoutExtension(exePath) + ".4gb.exe");
        bool stale = !File.Exists(copy) || File.GetLastWriteTimeUtc(copy) < File.GetLastWriteTimeUtc(exePath);
        if (stale)
        {
            var data = File.ReadAllBytes(exePath);
            int pe = BitConverter.ToInt32(data, 0x3c);
            ushort ch = BitConverter.ToUInt16(data, pe + 22);
            ch |= 0x20; // IMAGE_FILE_LARGE_ADDRESS_AWARE
            BitConverter.GetBytes(ch).CopyTo(data, pe + 22);
            WriteWithRetry(copy, data);
        }
        var m = LoadManifest() ?? new Manifest();
        var name = Path.GetFileName(copy);
        if (!m.Generated.Contains(name)) { m.Generated.Add(name); SaveManifest(m); }
        return copy;
    }

    private static void WriteWithRetry(string path, byte[] data)
    {
        for (int i = 0; ; i++)
        {
            try { File.WriteAllBytes(path, data); return; }
            catch (IOException) when (i < 10) { Thread.Sleep(300); }
        }
    }

    private static void TryDelete(string p) { try { if (File.Exists(p)) File.Delete(p); } catch { } }
}

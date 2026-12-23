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
/// Installs the embedded mod DLLs into the game folder. The game's own files are
/// never changed. Another ddraw.dll or dsound.dll (a wrapper the player installed)
/// is moved to SWGBModern\backup and restored on uninstall.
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
        if (m.Files.ContainsKey(CdMusicFile.Name)) return InstallState.Outdated;      // replaced by 2.0.4
        return InstallState.Installed;
    }

    public void Install()
    {
        LogFolder.Collect(GameDir);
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
        GiveBackMusicFile(m);
        var ini = Path.Combine(GameDir, IniName);
        if (!File.Exists(ini) && Payload(IniName) is { } defIni) File.WriteAllBytes(ini, defIni);
        m.Version = Version;
        m.InstalledAt = DateTime.Now;
        SaveManifest(m);
    }

    public void Uninstall(bool keepSettings)
    {
        LogFolder.Collect(GameDir);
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
        TryDelete(Path.Combine(GameDir, "SWGBModern.start"));
        if (!keepSettings) TryDelete(Path.Combine(GameDir, IniName));
        try
        {
            if (Directory.Exists(ModDir))
            {
                foreach (var f in Directory.GetFiles(ModDir)) File.Delete(f);
                foreach (var d in Directory.GetDirectories(ModDir))
                    if (!keepSettings || Path.GetFileName(d).ToLowerInvariant() is not ("logs" or LogFolder.Captures)) Directory.Delete(d, true);
                if (!Directory.EnumerateFileSystemEntries(ModDir).Any()) Directory.Delete(ModDir);
            }
        }
        catch { }
    }

    /// <summary>2.0.4 replaced GOG's old win32.dll. The original comes back, unless the player has a newer one by now.</summary>
    private void GiveBackMusicFile(Manifest m)
    {
        if (!m.Files.TryGetValue(CdMusicFile.Name, out var ours)) return;
        string file = Path.Combine(GameDir, CdMusicFile.Name), original = Path.Combine(BackupDir, CdMusicFile.Name);
        if (File.Exists(original))
        {
            if (!File.Exists(file) || ShaFile(file) == ours)
            {
                WriteWithRetry(file, File.ReadAllBytes(original));
                LauncherLog.Write("put GOG's original win32.dll back; the game now loads a corrected copy with another name");
            }
            File.Delete(original);
        }
        m.Files.Remove(CdMusicFile.Name); m.BackedUp.Remove(CdMusicFile.Name);
        SaveManifest(m);
    }

    /// <summary>A program of the Steam version: its last section restores the code when it starts.</summary>
    public static bool IsSteam(string exePath)
    {
        try
        {
            using var r = new BinaryReader(File.OpenRead(exePath));
            r.BaseStream.Position = 0x3C; int pe = r.ReadInt32();
            r.BaseStream.Position = pe + 6; int sections = r.ReadUInt16();
            r.BaseStream.Position = pe + 20; int optional = r.ReadUInt16();
            r.BaseStream.Position = pe + 24 + optional + 40 * (sections - 1);
            return r.ReadBytes(6).AsSpan().SequenceEqual(".bind\0"u8);
        }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException) { return false; }
    }

    /// <summary>
    /// The program to start: the game's own, or a copy beside it if something has to be
    /// different. The original is never changed.
    /// - fourGb: may use 4 GB of memory instead of 2 GB (a flag in the header).
    /// - GOG's old win32.dll: the copy loads a corrected one, see CdMusicFile.
    /// - Steam: its setup makes Windows ask for administrator rights for programs with the
    ///   original names, and Windows then does not let the launcher start them. The copy is
    ///   exact: with the 4 GB flag, Steam's protection ends the program.
    /// </summary>
    public string Program(string exePath, bool fourGb, bool otherName = false)
    {
        var data = File.ReadAllBytes(exePath);
        var m = LoadManifest() ?? new Manifest();
        void Add(string name, byte[] content)
        {
            var path = Path.Combine(GameDir, name);
            if (!m.Generated.Contains(name)) { m.Generated.Add(name); SaveManifest(m); }
            if (ShaFile(path) != Sha(content)) WriteWithRetry(path, content);
        }
        bool steam = IsSteam(exePath), copy = fourGb || otherName || steam;
        fourGb &= !steam;
        if (!steam && CdMusicFile.FixedIn(GameDir) is { } music && CdMusicFile.Rename(data)) { Add(CdMusicFile.OwnName, music); copy = true; }
        if (!copy) return exePath;
        if (fourGb)
        {
            int flags = BitConverter.ToInt32(data, 0x3C) + 22;
            BitConverter.GetBytes((ushort)(BitConverter.ToUInt16(data, flags) | 0x20)).CopyTo(data, flags);     // IMAGE_FILE_LARGE_ADDRESS_AWARE
        }
        var made = Path.ChangeExtension(exePath, fourGb ? Copies[0] : Copies[1]);
        Add(Path.GetFileName(made), data);
        return made;
    }

    /// <summary>The endings of the copies.</summary>
    public static readonly string[] Copies = { ".4gb.exe", ".swgbm.exe" };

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

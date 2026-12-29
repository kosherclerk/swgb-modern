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

    /// <summary>As it was built: 2.1.5, 2.1.5.1 (a hotfix) or 2.1.5-test.3 (a test build).</summary>
    public static string FullVersion { get; } =
        Assembly.GetExecutingAssembly().GetCustomAttribute<AssemblyInformationalVersionAttribute>()?.InformationalVersion.Split('+')[0] ?? "0.0.0";
    /// <summary>For people: "2.1.5 test 3".</summary>
    public static string Version => FullVersion.Replace("-test.", " test ");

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
        if (m == null) return PayloadFiles.Any(f => IsOurs(GamePath.Of(GameDir, f))) ? InstallState.Damaged : InstallState.NotInstalled;
        foreach (var (file, hash) in m.Files)
            if (ShaFile(GamePath.Of(GameDir, file)) != hash) return InstallState.Damaged;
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
            var data = Payload(f) ?? throw new InvalidOperationException(F($"This launcher build does not contain {f}."));
            var target = GamePath.Of(GameDir, f);
            // also another wrapper put there after ours was installed
            if (File.Exists(target) && !IsOurs(target) && ShaFile(target) != m.Files.GetValueOrDefault(f))
            {
                KeepOlderBackup(f, target);
                File.Copy(target, Path.Combine(BackupDir, f), true);
                if (!m.BackedUp.Contains(f)) m.BackedUp.Add(f);
                SaveManifest(m);                       // known even if the next step fails
            }
            WriteWithRetry(target, data);
            m.Files[f] = Sha(data);
        }
        GiveBackMusicFile(m);
        RedirectMusicFile(m);
        var ini = Path.Combine(GameDir, IniName);
        if (!File.Exists(ini) && Payload(IniName) is { } defIni) SafeFile.WriteBytes(ini, defIni);
        m.Version = Version;
        m.InstalledAt = DateTime.Now;
        SaveManifest(m);
    }

    /// <summary>The backup of a wrapper from before, when the player has put another one there since. It gets a number.</summary>
    private void KeepOlderBackup(string name, string replacing)
    {
        string kept = Path.Combine(BackupDir, name), next = ShaFile(replacing);
        foreach (var f in Directory.GetFiles(BackupDir)) if (f != kept && ShaFile(f) == next) File.Delete(f);       // it gets the name without a number again
        if (!File.Exists(kept) || IsOurs(kept) || ShaFile(kept) == next) return;
        for (int i = 2; ; i++)
        {
            var other = Path.Combine(BackupDir, $"{Path.GetFileNameWithoutExtension(name)}.{i}{Path.GetExtension(name)}");
            if (!File.Exists(other)) { File.Move(kept, other); return; }
        }
    }

    /// <summary>False if a file of the player's is still in the backup folder: there is another one in its place, or it is an older one.</summary>
    public bool Uninstall(bool keepSettings)
    {
        LogFolder.Collect(GameDir);
        // The manifest can be lost: our own DLLs are recognised without it, and
        // whatever is in the backup folder is the player's.
        var m = LoadManifest() ?? new Manifest();
        foreach (var f in PayloadFiles.Union(m.Files.Keys))
        {
            var p = GamePath.Of(GameDir, Path.GetFileName(f));   // names only: the manifest is a plain file
            // Not deleted quietly: with the game running it stays, and the backup would be lost below.
            if (File.Exists(p) && (IsOurs(p) || ShaFile(p) == m.Files.GetValueOrDefault(f))) File.Delete(p);
        }
        foreach (var g in m.Generated) TryDelete(Path.Combine(GameDir, Path.GetFileName(g)));
        RemoveRedirection(m);
        foreach (var b in PayloadFiles.Union(m.BackedUp))
        {
            var src = Path.Combine(BackupDir, Path.GetFileName(b));
            var to = GamePath.Of(GameDir, Path.GetFileName(b));
            if (!File.Exists(src)) continue;
            if (!IsOurs(src) && !File.Exists(to)) File.Copy(src, to);
            if (IsOurs(src) || ShaFile(src) == ShaFile(to)) File.Delete(src);
        }
        bool all = !Directory.Exists(BackupDir) || !Directory.EnumerateFileSystemEntries(BackupDir).Any();
        TryDelete(Path.Combine(GameDir, "SWGBModern.start"));
        if (!keepSettings) TryDelete(Path.Combine(GameDir, IniName));
        try
        {
            if (Directory.Exists(ModDir))
            {
                foreach (var f in Directory.GetFiles(ModDir)) File.Delete(f);
                foreach (var d in Directory.GetDirectories(ModDir))
                    if (!d.Equals(SaveBackups.Folder(GameDir), StringComparison.OrdinalIgnoreCase) &&      // the player's saved games
                        (all || !d.Equals(BackupDir, StringComparison.OrdinalIgnoreCase)) &&
                        (!keepSettings || Path.GetFileName(d).ToLowerInvariant() is not ("logs" or LogFolder.Captures))) Directory.Delete(d, true);
                if (!Directory.EnumerateFileSystemEntries(ModDir).Any()) Directory.Delete(ModDir);
            }
        }
        catch { }
        return all;
    }

    /// <summary>2.0.4 replaced GOG's old win32.dll. The original comes back, unless the player has a newer one by now.</summary>
    private void GiveBackMusicFile(Manifest m)
    {
        if (!m.Files.TryGetValue(CdMusicFile.Name, out var ours)) return;
        string file = GamePath.Of(GameDir, CdMusicFile.Name), original = Path.Combine(BackupDir, CdMusicFile.Name);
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

    /// <summary>
    /// For the game started without the launcher (GOG Galaxy, a shortcut): a manifest beside the
    /// original program makes Windows load the corrected win32.dll from a folder of its own.
    /// Windows remembers which programs have no manifest, so for one that was started before,
    /// this works after the next restart. That is why the launcher uses a copy instead.
    /// </summary>
    private void RedirectMusicFile(Manifest m)
    {
        string exe = GamePath.Of(GameDir, "battlegrounds_x1.exe"), manifest = exe + ".manifest", folder = Path.Combine(GameDir, CdMusicFile.Assembly);
        if (CdMusicFile.FixedIn(GameDir) is not { } music || !File.Exists(exe)) { RemoveRedirection(m); return; }
        var name = Path.GetFileName(manifest);
        if (File.Exists(manifest) && !IsOurManifest(manifest)) return;
        // The manifest last: without the folder it names, Windows would not start the program at all.
        Directory.CreateDirectory(folder);
        WriteWithRetry(Path.Combine(folder, CdMusicFile.Name), music);
        SafeFile.WriteText(Path.Combine(folder, CdMusicFile.Assembly + ".manifest"), CdMusicFile.AssemblyManifest);
        if (!m.Generated.Contains(name)) { m.Generated.Add(name); SaveManifest(m); }
        SafeFile.WriteText(manifest, CdMusicFile.ProgramManifest);
    }

    // Known by its content, as our list of files can be lost: left alone without its folder it would stop the game.
    private static bool IsOurManifest(string file) => File.ReadAllText(file).Contains(CdMusicFile.Assembly);

    private void RemoveRedirection(Manifest m)
    {
        var file = GamePath.Of(GameDir, "battlegrounds_x1.exe.manifest");
        if (File.Exists(file) && IsOurManifest(file)) File.Delete(file);         // first; if that fails, the folder stays too
        m.Generated.Remove(Path.GetFileName(file));
        var folder = Path.Combine(GameDir, CdMusicFile.Assembly);
        if (Directory.Exists(folder)) Directory.Delete(folder, true);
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
        catch (Exception e) when (e is IOException or UnauthorizedAccessException or ArgumentException /* damaged file */) { return false; }
    }

    /// <summary>
    /// The program to start: the game's own, or a copy beside it if something has to be
    /// different. The original is never changed.
    /// - fourGb: may use 4 GB of memory instead of 2 GB (a flag in the header).
    /// - GOG's old win32.dll: the copy loads a corrected one, see CdMusicFile.
    /// - Steam: its setup makes Windows ask for administrator rights for its programs under
    ///   their original names, so the launcher cannot start those. The copy is
    ///   exact: with the 4 GB flag, Steam's protection ends the program.
    /// - otherName: Windows does not let the launcher start the original, see GameStart.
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
        bool steam = IsSteam(exePath), copy = fourGb || steam || otherName;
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

    private static void WriteWithRetry(string path, byte[] data) => SafeFile.WriteBytes(path, data, 10);

    private static void TryDelete(string p) { try { if (File.Exists(p)) File.Delete(p); } catch { } }
}

using System.IO;
using System.Text.Json;

namespace SWGBModern.Core;

/// <summary>A mod with its own complete copy of the game, in its own folder.</summary>
public sealed class Mod
{
    public string Name { get; set; } = "";
    public GameVariant Runs { get; set; }
    public DateTime Created { get; set; }
    /// <summary>Folders the mod's files came from, oldest first.</summary>
    public List<string> Sources { get; set; } = new();
    [System.Text.Json.Serialization.JsonIgnore] public string Dir { get; set; } = "";
}

/// <summary>What was found in a folder the player chose as a mod.</summary>
public sealed class ModSource
{
    public string Root = "";                       // its files belong ...
    public string Target = "";                     // ... in this subfolder of the game ("" or "Data")
    public List<string> Files = new();             // relative to Root
    public long Bytes;
    public GameVariant Runs;
    public string SuggestedName = "";
    public List<string> Problems = new();          // files that will not work
    public List<string> Programs = new();          // the mod's own .exe and .dll files
    public string TargetOf(string file) => Path.Combine(Target, file);
}

/// <summary>
/// Mods, each in a folder with its own copy of the game: nothing a mod, its
/// tools or the game itself does there can reach the original game or another
/// mod. Real copies on purpose. Links would save about 0.8 GB per mod, but
/// writing to a linked file (a mod tool, or copying over it in Explorer)
/// changes the original as well.
/// </summary>
public sealed class ModLibrary
{
    private const string RecordName = "swgbm-mod.json";
    public string Folder { get; }
    public ModLibrary(string? folder) { Folder = string.IsNullOrWhiteSpace(folder) ? DefaultFolder : folder; }

    public static string DefaultFolder => Path.Combine(
        Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "SWGBModern", "Mods");

    public List<Mod> All()
    {
        var list = new List<Mod>();
        if (!Directory.Exists(Folder)) return list;
        foreach (var dir in Directory.GetDirectories(Folder).Order(StringComparer.CurrentCultureIgnoreCase))
        {
            if (Path.GetFileName(dir).StartsWith('.')) continue;   // unfinished copy
            try
            {
                var m = JsonSerializer.Deserialize<Mod>(File.ReadAllText(Path.Combine(dir, RecordName)));
                if (m == null || !GameLocator.IsGameDir(dir)) continue;
                m.Dir = dir;
                m.Name = Path.GetFileName(dir);                    // the folder may have been renamed
                list.Add(m);
            }
            catch (Exception e) when (e is IOException or JsonException or UnauthorizedAccessException) { }
        }
        return list;
    }

    private static void Save(Mod m, string dir) =>
        SafeFile.WriteText(Path.Combine(dir, RecordName), JsonSerializer.Serialize(m, new JsonSerializerOptions { WriteIndented = true }));

    /// <summary>Why the name cannot be used, or null.</summary>
    public string? NameProblem(string name)
    {
        name = name.Trim();
        if (name.Length == 0) return T("Enter a name for the mod.");
        if (name.Length > 60) return T("The name is too long.");
        // the same on Linux, because the game runs under Wine
        // the same on Linux: the game runs under Wine
        if (name.Any(c => c < 32 || "<>:\"/\\|?*".Contains(c)) || name.StartsWith('.') || name.EndsWith('.')) return T("This name contains characters that aren't allowed in folder names.");
        var stem = name.Split('.')[0].ToUpperInvariant();
        if (stem is "CON" or "PRN" or "AUX" or "NUL" || stem.Length == 4 && (stem.StartsWith("COM") || stem.StartsWith("LPT")) && char.IsDigit(stem[3])) return T("Windows doesn't allow this name.");
        return Directory.Exists(Path.Combine(Folder, name)) ? T("A mod with this name already exists.") : null;
    }

    // ------------------------------------------------------------ a mod's files
    private static readonly string[] GameFolders = { "Data", "AI", "Campaign", "Random", "Scenario", "Sound", "Taunt", "History" };
    private static readonly string[] DataTypes = { ".dat", ".drs", ".crx", ".col" };

    // Links are not followed: they could lead anywhere, also back into the original.
    private static bool IsLink(FileSystemInfo f) => f.LinkTarget != null;

    private static IEnumerable<string> FilesUnder(DirectoryInfo dir, string prefix = "")
    {
        foreach (var f in dir.EnumerateFiles()) if (!IsLink(f)) yield return prefix + f.Name;
        foreach (var d in dir.EnumerateDirectories())
            if (!IsLink(d)) foreach (var f in FilesUnder(d, prefix + d.Name + Path.DirectorySeparatorChar)) yield return f;
    }

    private static bool LooksLikeGame(DirectoryInfo d) =>
        GameFolders.Any(g => Directory.Exists(GamePath.Of(d.FullName, g))) ||
        d.EnumerateFiles().Any(f => f.Name.StartsWith("battlegrounds", StringComparison.OrdinalIgnoreCase) && f.Extension.Equals(".exe", StringComparison.OrdinalIgnoreCase)
                                    || f.Name.StartsWith("language", StringComparison.OrdinalIgnoreCase) && f.Extension.Equals(".dll", StringComparison.OrdinalIgnoreCase));

    private static bool IsData(string file) => DataTypes.Contains(Path.GetExtension(file).ToLowerInvariant());

    /// <summary>Finds the mod's files: a folder laid out like the game (also a few levels down), or loose data files.</summary>
    public static ModSource? Inspect(string chosen)
    {
        var level = new List<DirectoryInfo> { new(chosen) };
        for (int depth = 0; depth < 4 && level.Count > 0; depth++)
        {
            foreach (var d in level)
            {
                bool game = LooksLikeGame(d);
                if (!game && !d.EnumerateFiles().Any(f => IsData(f.Name))) continue;
                var s = new ModSource { Root = d.FullName, Target = game ? "" : "Data" };
                s.Files = game ? FilesUnder(d).Where(f => !Path.GetFileName(f).Equals(RecordName, StringComparison.OrdinalIgnoreCase)).ToList()
                               : d.EnumerateFiles().Where(f => IsData(f.Name) && !IsLink(f)).Select(f => f.Name).ToList();
                Describe(s, chosen);
                return s;
            }
            level = level.SelectMany(d => d.EnumerateDirectories().Where(x => !IsLink(x))).Take(500).ToList();
        }
        return null;
    }

    private static void Describe(ModSource s, string chosen)
    {
        bool Has(string part) => s.Files.Any(f => Path.GetFileName(f).Contains(part, StringComparison.OrdinalIgnoreCase));
        foreach (var f in s.Files)
        {
            var full = Path.Combine(s.Root, f);
            s.Bytes += new FileInfo(full).Length;
            if (Path.GetExtension(f).ToLowerInvariant() is ".exe" or ".dll") s.Programs.Add(f);
            // only where the game reads them; EF keeps older versions in Data\old
            if (s.TargetOf(f).Count(c => c == Path.DirectorySeparatorChar) == 1 && GenieFiles.Problem(full) is { } p) s.Problems.Add($"{f} {p}");
        }
        s.Runs = Has("battlegrounds_x2.exe") || Has("genie_x2.dat") ? GameVariant.ExpandingFronts
               : s.Files.Any(f => Path.GetFileName(f).ToLowerInvariant() is "genie.dat" or "graphics.drs" or "gamedata.drs" or "battlegrounds.exe") && !Has("_x1") ? GameVariant.BaseGame
               : GameVariant.CloneCampaigns;
        s.SuggestedName = s.Runs == GameVariant.ExpandingFronts ? "Expanding Fronts" : new DirectoryInfo(chosen).Name;
    }

    // ------------------------------------------------------------ making one
    // Not part of the game: this program's files and what the player made while playing.
    private static bool Skipped(string rel)
    {
        var top = rel.Split(Path.DirectorySeparatorChar)[0].ToLowerInvariant();
        if (rel.Contains(Path.DirectorySeparatorChar)) return top.StartsWith("swgbmodern") || top is "crashdumps" or "savegame" or "screenshots" or "logs" or "ailog";
        return top.StartsWith("swgbmodern") || Installer.Copies.Any(top.EndsWith) || top == "battlegrounds_x1.exe.manifest" || top == CdMusicFile.OwnName || top is "camera.csv" || top == RecordName;
    }

    /// <summary>
    /// Copies the game, then the mod's files over the copy. The folder gets its
    /// name only when everything is there. The original is only read.
    /// </summary>
    public Mod Create(string gameDir, string name, ModSource? source, GameVariant runs, IProgress<double> progress, CancellationToken stop)
    {
        name = name.Trim();
        if (NameProblem(name) is { } bad) throw new InvalidOperationException(bad);
        gameDir = Path.GetFullPath(gameDir);
        // DLLs this program put into the original are not the original's
        var ours = new Installer(gameDir).LoadManifest();
        var files = new List<(string From, string To)>();
        foreach (var f in FilesUnder(new DirectoryInfo(gameDir)))
            if (!Skipped(f) && ours?.Files.ContainsKey(f) != true && !(Installer.PayloadFiles.Contains(f, StringComparer.OrdinalIgnoreCase) && Installer.IsOurs(Path.Combine(gameDir, f)))) files.Add((Path.Combine(gameDir, f), f));
        foreach (var b in ours?.BackedUp ?? new())       // ... but what they replaced is
        {
            var kept = Path.Combine(gameDir, "SWGBModern", "backup", Path.GetFileName(b));
            if (File.Exists(kept)) files.Add((kept, Path.GetFileName(b)));
        }
        if (source != null) files.AddRange(source.Files.Select(f => (Path.Combine(source.Root, f), source.TargetOf(f))));

        Directory.CreateDirectory(Folder);
        foreach (var left in Directory.GetDirectories(Folder, ".new-????????")) Directory.Delete(left, true);   // the launcher was ended while copying
        CheckSpace(files.Sum(f => new FileInfo(f.From).Length));
        var temp = Path.Combine(Folder, ".new-" + Guid.NewGuid().ToString("N")[..8]);
        try
        {
            Directory.CreateDirectory(temp);
            Copy(files, temp, progress, stop);
            foreach (var d in new[] { "SaveGame", "Scenario", "Screenshots" }) Directory.CreateDirectory(GamePath.Of(temp, d));
            var m = new Mod { Name = name, Runs = runs, Created = DateTime.Now, Dir = Path.Combine(Folder, name) };
            if (source != null) m.Sources.Add(source.Root);
            if (GameLocator.Executables(temp).All(g => g.Variant != runs)) throw new InvalidOperationException(T("The game executable this mod needs wasn't found in the game folder or in the mod."));
            Save(m, temp);
            // A virus scanner still reads the files just written: Windows refuses until it is done.
            for (int i = 0; ; i++)
            {
                try { Directory.Move(temp, m.Dir); break; }
                catch (Exception e) when (i < 20 && !Directory.Exists(m.Dir) && e is IOException or UnauthorizedAccessException) { Thread.Sleep(250); }
            }
            return m;
        }
        catch
        {
            try { if (Directory.Exists(temp)) Directory.Delete(temp, true); } catch (Exception e) when (e is IOException or UnauthorizedAccessException) { }
            throw;
        }
    }

    /// <summary>Copies more files over a mod (an update, or another mod on top).</summary>
    public void Add(Mod m, ModSource source, IProgress<double> progress, CancellationToken stop)
    {
        CheckSpace(source.Bytes);
        Copy(source.Files.Select(f => (Path.Combine(source.Root, f), source.TargetOf(f))).ToList(), m.Dir, progress, stop);
        m.Sources.Add(source.Root);
        Save(m, m.Dir);
    }

    public static void SetProgram(Mod m, GameVariant runs) { m.Runs = runs; Save(m, m.Dir); }

    private void CheckSpace(long bytes)
    {
        var folder = Path.GetFullPath(Folder);
        var drive = new DriveInfo(OperatingSystem.IsWindows() ? Path.GetPathRoot(folder)! : folder);
        if (drive.AvailableFreeSpace < bytes + (500L << 20))
            throw new IOException(F($"There isn't enough free space on drive {drive.Name}. You need {bytes / 1e9:0.0} GB."));
    }

    private static void Copy(List<(string From, string To)> files, string dir, IProgress<double> progress, CancellationToken stop)
    {
        double total = Math.Max(1, files.Sum(f => new FileInfo(f.From).Length)), done = 0;
        foreach (var (from, to) in files)
        {
            stop.ThrowIfCancellationRequested();
            var target = GamePath.Of(dir, to);        // "data" of the mod is "Data" of the game
            Directory.CreateDirectory(Path.GetDirectoryName(target)!);
            if (File.Exists(target)) File.SetAttributes(target, FileAttributes.Normal);
            File.Copy(from, target, true);
            File.SetAttributes(target, FileAttributes.Normal);     // files from a CD are read-only
            done += new FileInfo(target).Length;
            progress.Report(done / total);
        }
    }

    /// <summary>To the recycle bin: the mod's saved games are in its folder.</summary>
    public void Remove(Mod m)
    {
        var dir = Path.GetFullPath(m.Dir);
        if (Path.GetDirectoryName(dir) != Path.TrimEndingDirectorySeparator(Path.GetFullPath(Folder)) || !File.Exists(Path.Combine(dir, RecordName)))
            throw new InvalidOperationException(T("This folder wasn't created by the mod manager."));
        if (!OperatingSystem.IsWindows())
        {
            // gio belongs to GLib, which every desktop has
            using var p = System.Diagnostics.Process.Start(new System.Diagnostics.ProcessStartInfo("gio", ["trash", dir]) { UseShellExecute = false })!;
            p.WaitForExit();
            if (Directory.Exists(dir)) throw new IOException(F($"The folder couldn't be moved to the trash: {dir}"));
            return;
        }
        Microsoft.VisualBasic.FileIO.FileSystem.DeleteDirectory(dir, Microsoft.VisualBasic.FileIO.UIOption.AllDialogs,
                Microsoft.VisualBasic.FileIO.RecycleOption.SendToRecycleBin);
    }
}

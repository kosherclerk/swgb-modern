// The launcher's mod manager, with a small made-up game (about a second).
// With arguments <game folder> <mod folder> <folder for mods>: a real one, kept.
using System.IO.Compression;
using System.Text;
using SWGBModern.Core;

int bad = 0;
var efKey = @"Software\SWGBModern-test-" + Guid.NewGuid().ToString("N")[..8];
void Check(string what, bool ok) { Console.WriteLine((ok ? "ok    " : "WRONG ") + what); if (!ok) bad++; }
string Snapshot(string dir) => string.Join("\n", Directory.EnumerateFileSystemEntries(dir, "*", SearchOption.AllDirectories).Order(StringComparer.Ordinal)
    .Select(p => File.Exists(p) ? $"{p} {new FileInfo(p).Length} {File.GetLastWriteTimeUtc(p).Ticks} {File.GetAttributes(p)}" : p));
var quiet = new Progress<double>();

if (args.Length == 2 && args[0] == "install") { new Installer(args[1]).Install(); return 0; }
if (args.Length == 2 && args[0] == "uninstall") { new Installer(args[1]).Uninstall(true); return 0; }
if (args.Length == 3 && args[0] == "restore") { SaveBackups.Restore(SaveBackups.List(args[1]).Single(v => Path.GetFileName(v.File) == args[2])); return 0; }
if (args.Length == 2 && args[0] == "start")      // which program really runs
{
    using var started = GameStart.Start(args[1], false); started.Kill(); Console.WriteLine(Path.GetFileName(started.StartInfo.FileName)); return 0;
}
if (args.Length == 2 && args[0] == "play")       // what Play does after its questions; ends the game again
{
    if (Installer.IsSteam(args[1])) Console.WriteLine($"Steam ready: {Steam.Ready()}");
    using var started = GameStart.Start(args[1], false);
    Console.WriteLine($"{started.ProcessName}: {await GameProcess.WaitForWindow(started, args[1], TimeSpan.FromSeconds(25))}");
    await Task.Delay(1500); if (!started.HasExited) started.Kill(); return 0;
}
if (args.Length >= 2 && args[0] == "program")      // prints what the launcher starts instead of a program; for versions.py
{
    Console.WriteLine(new Installer(Path.GetDirectoryName(args[1])!).Program(args[1], args.Contains("4gb"))); return 0;
}
if (args.Length == 3)
{
    var before = Snapshot(args[0]);
    var t = System.Diagnostics.Stopwatch.StartNew();
    var src = ModLibrary.Inspect(args[1])!;
    Console.WriteLine($"found {src.Files.Count} files, {src.Bytes / 1e6:0} MB, target '{src.Target}', runs {src.Runs}, name {src.SuggestedName}, problems: {string.Join("; ", src.Problems)}, {src.Programs.Count} programs, {t.Elapsed.TotalSeconds:0.0} s");
    var made = new ModLibrary(args[2]).Create(args[0], src.SuggestedName, src, src.Runs, quiet, default);
    Console.WriteLine($"created {made.Dir} in {t.Elapsed.TotalSeconds:0.0} s, rules {GenieFiles.RulesCode(made.Dir, made.Runs)}, original {GenieFiles.RulesCode(args[0], GameVariant.CloneCampaigns)}");
    Check("the original folder is unchanged", Snapshot(args[0]) == before);
    return bad;

}

var root = Path.Combine(Path.GetTempPath(), "swgbm-mods-" + Guid.NewGuid().ToString("N")[..8]);
string P(params string[] p) => Path.Combine([root, .. p]);
LauncherLog.Folder = P("Log0");       // not the user's own log
void Put(string path, byte[] data) { Directory.CreateDirectory(Path.GetDirectoryName(path)!); File.WriteAllBytes(path, data); }
void Text(string path, string s) => Put(path, Encoding.ASCII.GetBytes(s));
string Read(string path) => File.ReadAllText(path);
byte[] Dat(string version, CompressionLevel how = CompressionLevel.Optimal) { var m = new MemoryStream(); using (var z = new DeflateStream(m, how)) z.Write(Encoding.ASCII.GetBytes(version + "\0data")); return m.ToArray(); }
byte[] Drs(int size, bool cut = false)
{
    var m = new MemoryStream(); var w = new BinaryWriter(m);
    w.Write(new byte[60]); w.Write(Encoding.ASCII.GetBytes("1.00swbg")); w.Write(new byte[8]);
    w.Write(1u); w.Write(108u); w.Write(Encoding.ASCII.GetBytes(" pls")); w.Write(96u); w.Write(1u); w.Write(6u); w.Write(108u); w.Write((uint)size);
    w.Write(new byte[cut ? size / 2 : size]); return m.ToArray();
}
byte[] AoeDrs() { var b = new byte[200]; Encoding.ASCII.GetBytes("1.00tribe").CopyTo(b, 40); return b; }

try
{
    // ---- comparing with another player
    {
        void Game(string name, string rules, string code) { Put(P(name, "Data", "genie_x1.dat"), Dat(rules)); Put(P(name, "Data", "gamedata.drs"), Drs(50)); Put(P(name, "battlegrounds_x1.exe"), Encoding.ASCII.GetBytes(code)); }
        Game("Me", "VER 5.9", "code"); Game("Same", "VER 5.9", "code"); Game("Other", "VER 5.9x", "code");
        Put(P("Same", "Data", "genie_x1.dat"), Dat("VER 5.9", CompressionLevel.NoCompression));
        PlayCheck Of(string name) => PlayCheck.Of(P(name), GameVariant.CloneCampaigns);
        var me = Of("Me"); var line = me.ToString();
        Check("same game, packed differently: match", me.Differences(PlayCheck.Read("hi, mine is\n" + Of("Same") + " ok?", out _)!).Count == 0);
        Check("Steam and GOG have the same programs", Directory.Exists("../swgb-versions/steam/Game") == false || PlayCheck.Of("../swgb-versions/steam/Game", GameVariant.CloneCampaigns).ToString() == PlayCheck.Of("../swgb-versions/gog-new/Game", GameVariant.CloneCampaigns).ToString()
            && PlayCheck.Of("../swgb-versions/steam/Game", GameVariant.BaseGame).ToString() == PlayCheck.Of("../swgb-versions/gog-new/Game", GameVariant.BaseGame).ToString());
        var d = me.Differences(PlayCheck.Read(Of("Other").ToString().ToLowerInvariant(), out _)!);
        Check("other rules are named", d.Count == 1 && d[0].Contains("genie_x1.dat"));
        Check("a cut or mistyped code is noticed", PlayCheck.Read(line[..^3], out var p1) == null && p1 != null && PlayCheck.Read(line[..12] + (line[12] == '0' ? '1' : '0') + line[13..], out var p2) == null && p2 != null);
        Check("another program is named", me.Differences(new PlayCheck(GameVariant.BaseGame, ["1", "2", "3"])) is [var v] && v.Contains("Galactic Battlegrounds"));
    }
    // ---- hotkeys
    {
        foreach (var v in Enum.GetValues<GameVariant>())
        {
            var file = P("keys", v + ".hki"); Directory.CreateDirectory(P("keys"));
            var k = Hotkeys.Default(v); k.Groups[1][43].Take(new Hotkey { Key = 89, Shift = true }); k.Save(file);
            var r = Hotkeys.Load(file, v);
            Check($"hotkeys of {v}: written and read", r.Groups.Count == k.Groups.Count && r.Groups.SelectMany(g => g).Zip(k.Groups.SelectMany(g => g)).All(p => p.First.Name == p.Second.Name && p.First.Rest == p.Second.Rest && (p.First.SameKey(p.Second) || p.Second.Key == 0)));
            var cut = File.ReadAllBytes(file)[..200]; File.WriteAllBytes(file, cut); bool said = false;
            try { Hotkeys.Load(file, v); } catch (InvalidDataException) { said = true; }
            Check($"hotkeys of {v}: a damaged file is refused", said);
        }
        File.WriteAllBytes(P("keys", "old.hki"), []); Hotkeys.Default(GameVariant.BaseGame).Save(P("keys", "old.hki"));
        Check("hotkeys of an older version: new groups are added", Hotkeys.Load(P("keys", "old.hki"), GameVariant.CloneCampaigns).Groups.Count == 19);
    }
    // ---- zoom settings
    {
        ZoomSettings Again(ZoomSettings z) { var ini = IniFile.FromText("x", "[Zoom]\r\nEnabled=0\r\nMaxOut=70\r\nMaxIn=125\r\n"); z.Save(ini); return ZoomSettings.Load(ini); }
        foreach (var z in new ZoomSettings[] { new(100, 100, 100), new(70, 125, 100), new(100, 150, 100), new(70, 125, 50), new(60, 100, 67), new(100, 100, 50) })
            Check($"zoom {z.Out}-{z.In} from {z.Start}: the same after a restart", Again(z) == z);
        var set = IniFile.FromText("x", ""); new ZoomSettings(70, 125, 50).Save(set);
        Check("zoom: the start is within reach", set.GetInt("Zoom", "MaxOut", 0) == 50);
        Check("zoom set by hand", ZoomSettings.Load(IniFile.FromText("x", "[Zoom]\r\nEnabled=1\r\nMaxOut=50\r\nMaxIn=abc\r\n")) == new ZoomSettings(50, 125, 100));
    }
    // ---- installing into a game folder and leaving it
    {
        var g = P("Inst"); var inst = new Installer(g); string dd = P("Inst", "ddraw.dll"), man = P("Inst", "SWGBModern", "manifest.json");
        Text(dd, "theirs"); inst.Install();
        Check("installed", inst.State() == InstallState.Installed && Installer.IsOurs(dd));
        inst.Uninstall(true);
        Check("uninstalled: their DLL is back", Read(dd) == "theirs" && !File.Exists(P("Inst", "dsound.dll")));
        inst.Install(); File.Delete(man); inst.Install(); inst.Uninstall(true);
        Check("a lost manifest: our own DLL is not kept as theirs", File.Exists(dd) && Read(dd) == "theirs" && !File.Exists(P("Inst", "dsound.dll")));
        Text(dd, "theirs"); inst.Install(); Text(dd, "another wrapper"); inst.Install(); inst.Uninstall(true);
        Check("another wrapper put over ours comes back too", File.Exists(dd) && Read(dd) == "another wrapper");
        inst.Install();
        bool said = false;
        using (File.Open(dd, FileMode.Open, FileAccess.Read, FileShare.Read)) try { inst.Uninstall(true); } catch (Exception e) when (e is IOException or UnauthorizedAccessException) { said = true; }
        Check("game running: says so and keeps the backup", said && Read(P("Inst", "SWGBModern", "backup", "ddraw.dll")) == "another wrapper");
        inst.Uninstall(true);
        Check("... and works afterwards", Read(dd) == "another wrapper" && !Directory.Exists(P("Inst", "SWGBModern")));

        inst.Install(); File.Delete(man);
        Check("a lost manifest: shown as damaged", inst.State() == InstallState.Damaged);
        inst.Uninstall(true);
        Check("... and uninstalling still removes the mod and restores their DLL", Read(dd) == "another wrapper" && !File.Exists(P("Inst", "dsound.dll")) && inst.State() == InstallState.NotInstalled);
        var cap = P("Inst", "SWGBModern", "logs", "captures", "one", "video.mp4");
        inst.Install(); Text(cap, "x"); Text(P("Inst", Installer.IniName), "x"); inst.Uninstall(true);
        Check("captures are kept with the settings", File.Exists(cap) && Directory.GetFileSystemEntries(P("Inst", "SWGBModern")).Length == 1 && File.Exists(P("Inst", Installer.IniName)));
        inst.Uninstall(false);
        Check("... or deleted with them (and the logs)", !Directory.Exists(P("Inst", "SWGBModern")) && !File.Exists(P("Inst", Installer.IniName)));

        // older versions of saved games, as savebackup.cpp names them
        string kept = P("Inst", "SWGBModern", "save backups", "my game (2026-01-02 03.04.05).ga1"), save = P("Inst", "SaveGame", "my game.ga1");
        Text(kept, "old"); Text(P("Inst", "SWGBModern", "save backups", "Multi", "net (2026-01-03 03.04.05).gax"), "net"); Text(P("Inst", "SWGBModern", "save backups", "notes.txt"), "x"); Text(save, "new");
        File.SetLastWriteTime(save, new DateTime(2026, 2, 3, 4, 5, 6));
        inst.Install(); inst.Uninstall(false);
        Check("saved game backups stay when the mod is removed", File.Exists(kept));
        var versions = SaveBackups.List(P("Inst"));
        Check("saved game backups are listed, the latest first", versions.Count == 2 && versions[0] is { Name: "net", Multiplayer: true } && versions[1] is { Name: "my game", Multiplayer: false } && versions[1].Target == save);
        SaveBackups.Restore(versions[1]);
        Check("restored, and the replaced one is kept", Read(save) == "old" && File.GetLastWriteTime(save) == versions[1].Saved && Read(P("Inst", "SWGBModern", "save backups", "my game (2026-02-03 04.05.06).ga1")) == "new");

        // what .NET unpacked for older versions of the launcher
        foreach (var d in new[] { "new", "old" }) { Text(P("Temp", ".net", "SWGBModern", d, "a.dll"), "x"); Text(P("Temp", "elsewhere", d, "a.dll"), "x"); }
        Text(P("Temp", ".net", "Another", "old", "a.dll"), "x");
        Unpacked.DeleteOld(P("Temp", ".net", "SWGBModern", "new") + "\\"); Unpacked.DeleteOld(P("Temp", "elsewhere", "new"));
        Check("only the launcher's older unpacked files are deleted", Directory.Exists(P("Temp", ".net", "SWGBModern", "new")) && !Directory.Exists(P("Temp", ".net", "SWGBModern", "old")) && Directory.Exists(P("Temp", ".net", "Another", "old")) && Directory.Exists(P("Temp", "elsewhere", "old")));

        // a bug report names nobody
        string user = Environment.UserName, pc = Environment.MachineName;
        Text(P("Inst", "SWGBModern", "logs", "SWGBModern.log"), $"path C:\\{"Users"}\\{user}\\Games\r\nother D:/{"users"}/Somebody Else/x\r\non {pc}, {user.ToUpperInvariant()}, mail some.body@example.com\r\nthe fact");
        Text(P("Inst", "SWGBModern", "logs", "crash dumps", "a.dmp"), "dump"); Text(P("Inst", Installer.IniName), "[Display]\r\n");
        var zip = P("Inst", "report.zip"); BugReport.Create(zip, P("Inst"), null, $"game: C:\\{"Users"}\\{user}\\x", null, null);
        using (var z = ZipFile.OpenRead(zip))
        {
            string All() => string.Join("\n", z.Entries.Select(e => { using var r = new StreamReader(e.Open()); return r.ReadToEnd(); }));
            var text = All();
            Check("bug report: log, settings and facts", z.Entries.Any(e => e.Name == "report.txt") && z.Entries.Any(e => e.Name == Installer.IniName) && text.Contains("the fact") && text.Contains("SWGB Modern "));
            Check("bug report: no names or addresses", !text.Contains("Somebody") && !text.Contains("@example") && !System.Text.RegularExpressions.Regex.IsMatch(text, $@"\b({System.Text.RegularExpressions.Regex.Escape(user)}|{System.Text.RegularExpressions.Regex.Escape(pc)})\b", System.Text.RegularExpressions.RegexOptions.IgnoreCase));
            Check("bug report: no crash dump unless asked for", z.Entries.All(e => e.Name != "a.dmp"));
        }
        BugReport.Create(zip, P("Inst"), null, "", BugReport.LatestDump(P("Inst")), null);
        using (var z = ZipFile.OpenRead(zip)) Check("bug report: ... with it when asked for", z.Entries.Any(e => e.Name == "a.dmp"));

        // other languages: values and line breaks fit, and the log stays English
        foreach (var (code, _) in Lang.All)
        {
            Lang.Use(code); var shown = Lang.F($"Starting {"X"}...");
            Check($"language {code}", Lang.Current == code && shown.Contains('X') && (code == "en") == (shown == "Starting X...") && Lang.English(shown) == "Starting X...");
        }
        Lang.Use("en");

        var ini = P("Inst", "a.ini"); Text(ini, "[A]\r\n#x=1\r\nx=2 ; note\r\nmine=7\r\n");
        var i = new IniFile(ini); i.Set("A", "x", 5); i.Save();
        Check("settings: comments and own keys stay", Read(ini) == "[A]\r\n#x=1\r\nx=5   ; note\r\nmine=7\r\n" && !File.Exists(ini + ".new"));
        using (File.Open(ini, FileMode.Open, FileAccess.Read, FileShare.Read)) { i.Set("A", "x", 6); try { i.Save(); } catch (Exception e) when (e is IOException or UnauthorizedAccessException) { } }
        Check("settings: a failed save leaves the old file whole", new IniFile(ini).GetInt("A", "x", 0) == 5 && !File.Exists(ini + ".new"));
    }
    var game = P("Game");
    foreach (var f in new[] { "Battlegrounds.exe", "battlegrounds_x1.exe", "language.dll" }) Text(Path.Combine(game, f), f);
    Put(P("Game", "Data", "genie_x1.dat"), Dat("VER 5.9")); Put(P("Game", "Data", "graphics.drs"), Drs(100));
    Text(P("Game", "battlegrounds_x1.exe.manifest"), "ours"); Text(P("Game", "SWGBModern.Music", "win32.dll"), "ours"); Text(P("Game", "swgbm.dll"), "ours");
    Text(P("Game", "battlegrounds_x1.swgbm.exe"), "ours"); Text(P("Game", "battlegrounds_x1.4gb.exe"), "ours");
    Text(P("Game", "Sound", "a.wav"), "original"); Text(P("Game", "SaveGame", "mine.gax"), "save"); Text(P("Game", "player.nf1"), "players");
    // SWGB Modern installed over somebody's own ddraw.dll
    Text(P("Game", "ddraw.dll"), "ours"); Text(P("Game", "SWGBModern", "backup", "ddraw.dll"), "theirs"); Text(P("Game", "SWGBModern", "big.bin"), "x"); Text(P("Game", "SWGBModern.ini"), "x");
    Text(P("Game", "SWGBModern", "manifest.json"), "{\"Files\":{\"ddraw.dll\":\"00\"},\"BackedUp\":[\"ddraw.dll\"]}");
    File.SetAttributes(P("Game", "Sound", "a.wav"), FileAttributes.ReadOnly);
    var before = Snapshot(game); var beforeRules = GenieFiles.RulesCode(game, GameVariant.CloneCampaigns);
    var lib = new ModLibrary(P("Mods"));

    // laid out like the game, two folders down
    Put(P("Pack", "Mod v2", "GAME", "Data", "genie_x1.dat"), Dat("VER 5.9\0more")); Text(P("Pack", "Mod v2", "GAME", "Sound", "a.wav"), "modded");
    Text(P("Pack", "readme.txt"), "x");
    var s = ModLibrary.Inspect(P("Pack"))!;
    Check("finds the files inside the package", s.Files.Count == 2 && s.Target == "" && s.Runs == GameVariant.CloneCampaigns && s.Problems.Count == 0);
    var a = lib.Create(game, "First", s, s.Runs, quiet, default);
    Check("the copied game has none of our files", !Directory.GetFileSystemEntries(a.Dir).Select(f => Path.GetFileName(f)).Any(f => f is "battlegrounds_x1.exe.manifest" or "SWGBModern.Music" or "swgbm.dll" || f.EndsWith(".swgbm.exe") || f.EndsWith(".4gb.exe")));
    Check("the mod has its own files", Read(Path.Combine(a.Dir, "Sound", "a.wav")) == "modded");
    Check("... and the game's", File.Exists(Path.Combine(a.Dir, "Data", "graphics.drs")) && Read(Path.Combine(a.Dir, "player.nf1")) == "players");
    Check("no saves, settings or files of this program", !File.Exists(Path.Combine(a.Dir, "SaveGame", "mine.gax")) && !Directory.Exists(Path.Combine(a.Dir, "SWGBModern")) && !File.Exists(Path.Combine(a.Dir, "SWGBModern.ini")));
    Check("the replaced DLL is the player's own", Read(Path.Combine(a.Dir, "ddraw.dll")) == "theirs");
    Check("the original is unchanged", Snapshot(game) == before);
    Check("other rules, other code", GenieFiles.RulesCode(a.Dir, GameVariant.CloneCampaigns) != beforeRules);
    Put(Path.Combine(a.Dir, "Data", "genie_x1.dat"), Dat("VER 5.9", CompressionLevel.NoCompression));
    Check("same rules packed differently, same code", GenieFiles.RulesCode(a.Dir, GameVariant.CloneCampaigns) == beforeRules);
    foreach (var f in Directory.EnumerateFiles(a.Dir, "*", SearchOption.AllDirectories).Where(f => !f.EndsWith("swgbm-mod.json"))) File.WriteAllText(f, "overwritten");
    Check("overwriting every file of the mod does not reach the original", Snapshot(game) == before && Read(P("Game", "Sound", "a.wav")) == "original");

    // loose data files
    Put(P("Loose", "genie.dat"), Dat("VER 5.9")); Text(P("Loose", "notes.txt"), "x");
    var l = ModLibrary.Inspect(P("Loose"))!;
    Check("loose .dat goes to Data, base game", l.Target == "Data" && l.Files.Count == 1 && l.Runs == GameVariant.BaseGame);
    lib.Add(a, l, quiet, default); Check("added on top", File.Exists(Path.Combine(a.Dir, "Data", "genie.dat")) && lib.All()[0].Sources.Count == 2);

    // files that cannot work
    Put(P("Bad", "Data", "graphics_x1.drs"), AoeDrs()); Put(P("Bad", "Data", "sounds.drs"), Drs(100, true)); Put(P("Bad", "Data", "genie_x1.dat"), Dat("VER 5.7")); Text(P("Bad", "Data", "genie.dat"), "\xff\xff broken"); Put(P("Bad", "Data", "ok.drs"), Drs(10));
    var b = ModLibrary.Inspect(P("Bad"))!; foreach (var x in b.Problems) Console.WriteLine("      " + x);
    Check("four bad files recognised", b.Problems.Count == 4 && b.Problems.Any(x => x.Contains("Age of Empires")) && b.Problems.Any(x => x.Contains("not complete")));
    Directory.CreateDirectory(P("Empty", "x")); Check("nothing found in an empty folder", ModLibrary.Inspect(P("Empty")) == null);

    foreach (var n in new[] { "", "..", "a\\b", "..\\x", "NUL", "com1.x", "First", "x." }) if (lib.NameProblem(n) == null) Check("name refused: " + n, false);
    // missing program and cancelling leave nothing behind
    Directory.CreateDirectory(P("Mods", ".new-12345678"));
    try { lib.Create(game, "Fail", s, GameVariant.ExpandingFronts, quiet, default); Check("missing program refused", false); } catch (InvalidOperationException) { Check("missing program refused", true); }
    using var c = new CancellationTokenSource(); c.Cancel();
    try { lib.Create(game, "Stop", s, s.Runs, quiet, c.Token); Check("cancelled", false); } catch (OperationCanceledException) { Check("cancelled", true); }
    Check("nothing left behind", Directory.GetDirectories(P("Mods")).Length == 1);
    // links inside a mod are not followed
    var link = System.Diagnostics.Process.Start(new System.Diagnostics.ProcessStartInfo("cmd.exe", $"/c mklink /J \"{P("Pack", "Mod v2", "GAME", "AI")}\" \"{game}\"") { RedirectStandardOutput = true })!; link.WaitForExit();
    Check("links are not followed", link.ExitCode == 0 && ModLibrary.Inspect(P("Pack"))!.Files.Count == 2);
    Directory.Delete(P("Pack", "Mod v2", "GAME", "AI"));
    try { lib.Remove(new Mod { Name = "x", Dir = game }); Check("refuses to remove other folders", false); } catch (InvalidOperationException) { Check("refuses to remove other folders", true); }
    Check("the original is unchanged at the end", Snapshot(game) == before);

    // Expanding Fronts' settings that clash with this mod (in a registry key of the test's own)
    var efDir = P("EF"); Directory.CreateDirectory(P("EF", "Data"));
    int? Value(string n) { using var k = Microsoft.Win32.Registry.CurrentUser.OpenSubKey(efKey); return k?.GetValue(n) as int?; }
    void SetValue(string n, int v) { using var k = Microsoft.Win32.Registry.CurrentUser.CreateSubKey(efKey); k.SetValue(n, v, Microsoft.Win32.RegistryValueKind.DWord); }
    var ef = new EfSettings(efDir, efKey);
    Check("EF sets the resolution unless told otherwise", ef.OwnResolution);
    Check("EF never started: nothing to say, nothing written", ef.Conflicts(true).Count == 0 && ef.Apply(EfPreset.Fix, true).Count == 0 && Value("Window Mode") == null);
    SetValue("Window Mode", 1); SetValue("Alternative Text Rendering", 1); SetValue("Large Text", 1); SetValue("Screen Size X", 1366);
    Check("window mode and EF's text found", ef.Conflicts(true).Count == 2 && ef.Conflicts(true)[0].Stops);
    Check("EF's text is no clash without HD text", ef.Conflicts(false).Count == 1);
    var efOld = ef.Apply(EfPreset.Fix, true);
    Check("fixed, the rest untouched", ef.Conflicts(true).Count == 0 && Value("Large Text") == 1 && Value("Screen Size X") == 1366 && efOld.Count == 2);
    ef.Write(efOld);
    Check("put back", Value("Window Mode") == 1 && Value("Alternative Text Rendering") == 1);
    efOld = ef.Apply(EfPreset.Widescreen, true);
    Check("widescreen preset", Value("Screen Size X") == 1366 && Value("Enable FPS") == 1 && Value("Resolution Patch Enabled") == 0 && !ef.OwnResolution && ef.Conflicts(true).Count == 0);
    ef.Write(efOld);
    Check("put back, new values gone", Value("Enable FPS") == null && Value("Resolution Patch Enabled") == null);
    ef.Apply(EfPreset.EfText, true);
    Check("EF's own text", Value("Alternative Text Rendering") == 1 && Value("Window Mode") == 0 && ef.Conflicts(false).Count == 0);
    foreach (var f in new[] { "interfac", "interfac_x1", "graphics", "graphics_x1", "terrain", "terrain_x1" }) Text(P("EF", "Data", f + "_p1.drs"), "x");
    Text(P("EF", "Data", "palette"), "5");
    Check("complete picture files are left alone", ef.Conflicts(false).Count == 0 && ef.Apply(EfPreset.Fix, false).Count == 0 && File.Exists(P("EF", "Data", "palette")));
    Text(P("EF", "Data", "terrain_p1.drs"), "");
    Check("an empty one is found", ef.Conflicts(false) is [{ Stops: true }]);
    ef.Apply(EfPreset.Fix, false);
    Check("... and EF will make them again", !File.Exists(P("EF", "Data", "palette")) && ef.Conflicts(false).Count == 0);

    // GOG's old win32.dll: names with a folder. Made from a Windows file that hands functions on to "api-ms-win-..."
    var plain = File.ReadAllBytes(Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.SystemX86), "kernel32.dll"));
    var oldGog = (byte[])plain.Clone(); int renamed = 0;
    for (int i = 0; (i = oldGog.AsSpan(i).IndexOf("\0api-ms-win-core"u8) is var n && n < 0 ? -1 : i + n) >= 0; i++) { @"system32\\"u8.CopyTo(oldGog.AsSpan(i + 1)); renamed++; }
    Check("a good win32.dll is left alone", renamed > 3 && CdMusicFile.Fixed(plain) == null && CdMusicFile.Fixed(new byte[300]) == null);
    var good = CdMusicFile.Fixed(oldGog);
    Check("the folder is left out of the names", good != null && good.Length == oldGog.Length && CdMusicFile.Fixed(good) == null);
    var gog = new Installer(P("Gog")); var music = P("Gog", "win32.dll"); Put(P("Gog", "battlegrounds_x1.exe"), [1]); Put(music, plain); gog.Install();
    Check("installed with a good one", gog.State() == InstallState.Installed && File.ReadAllBytes(music).AsSpan().SequenceEqual(plain));
    // a program that names win32.dll, and the same with Steam's last section
    byte[] Exe(string section) { var e = new byte[1024]; e[0x3C] = 0x40; e[0x40 + 6] = 1; e[0x40 + 22] = 0x0F; e[0x40 + 20] = 224; Encoding.ASCII.GetBytes(section).CopyTo(e, 0x40 + 24 + 224); "WIN32.dll\0"u8.CopyTo(e.AsSpan(800)); return e; }
    string x1 = P("Gog", "battlegrounds_x1.exe"), own = P("Gog", CdMusicFile.OwnName); var program = Exe(".text"); Put(x1, program);
    bool Names(string exe, string dll) => Read(exe).Contains(dll + "\0");
    bool Untouched() => File.ReadAllBytes(x1).AsSpan().SequenceEqual(program) && File.ReadAllBytes(music).AsSpan().SequenceEqual(oldGog);
    Check("good win32.dll: the program itself is started", gog.Program(x1, false) == x1 && !File.Exists(own));
    var big = gog.Program(x1, true);
    Check("... or its 4 GB copy", big.EndsWith("_x1.4gb.exe") && Names(big, "WIN32.dll") && File.ReadAllBytes(big)[0x40 + 22] == 0x2F);
    Put(music, oldGog); gog.Install();
    var small = gog.Program(x1, false);
    Check("old win32.dll: a copy with the corrected one", small.EndsWith("_x1.swgbm.exe") && Names(small, "swgbm.dll") && File.ReadAllBytes(small)[0x40 + 22] == 0x0F && File.ReadAllBytes(own).AsSpan().SequenceEqual(good));
    Check("... the 4 GB copy is made anew", gog.Program(x1, true) == big && Names(big, "swgbm.dll"));
    Check("... and no original is changed", Untouched() && gog.State() == InstallState.Installed);
    string beside = x1 + ".manifest", folder = P("Gog", CdMusicFile.Assembly);
    Check("... for a start without the launcher: a manifest and its folder", File.Exists(beside) && File.ReadAllBytes(Path.Combine(folder, "win32.dll")).AsSpan().SequenceEqual(good));
    File.Delete(P("Gog", "SWGBModern", "manifest.json")); gog.Uninstall(true);
    Check("... both are removed, also when the list of files is lost", !File.Exists(beside) && !Directory.Exists(folder));
    Text(beside, "theirs"); gog.Install(); Check("... someone else's manifest stays", Read(beside) == "theirs" && !Directory.Exists(folder)); File.Delete(beside);
    gog.Install(); Put(music, plain); gog.Install(); Check("... and with a good file they go", !File.Exists(beside) && !Directory.Exists(folder)); 
    Text(beside, "theirs"); gog.Install(); gog.Uninstall(true); Check("... but not someone else's", Read(beside) == "theirs"); File.Delete(beside);
    Put(music, oldGog); gog.Install(); gog.Program(x1, false); gog.Program(x1, true);
    gog.Uninstall(true);
    Check("... also after uninstalling, which removes the copies", Untouched() && !File.Exists(own) && !File.Exists(small) && !File.Exists(big));
    Put(x1, Exe(".bind")); Check("Steam: never the program itself", gog.Program(x1, false) == small); File.Delete(small); Check("Steam: always an exact copy", !Installer.IsSteam(small) && gog.Program(x1, true) == small && Installer.IsSteam(small) && File.ReadAllBytes(small).AsSpan().SequenceEqual(File.ReadAllBytes(x1))); Put(x1, program);

    var twice = Exe(".text"); "WIN32.dll\0"u8.CopyTo(twice.AsSpan(900));
    Check("a program that is not as expected is not renamed", !CdMusicFile.Rename(twice) && !CdMusicFile.Rename(new byte[300]));
    foreach (var harm in new byte[][] { [], new byte[80], [.. new byte[0x3C], 0xFF, 0xFF, 0xFF, 0xFF, .. new byte[80]] }) { Put(P("Gog", "bad.exe"), harm); Check($"a damaged program ({harm.Length} bytes) is not Steam's", !Installer.IsSteam(P("Gog", "bad.exe"))); }

    // the folder Steam uses, in its own and in another library
    var steam = P("Steam"); Text(P("Steam", "steamapps", "libraryfolders.vdf"), "\"libraryfolders\"\n{\n\t\"1\"\n\t{\n\t\t\"path\"\t\t\"" + P("Lib two").Replace(@"\", @"\\") + "\"\n\t}\n}\n");
    const string saga = "STAR WARS - Galactic Battlegrounds Saga";
    string own1 = Path.Combine(steam, "steamapps", "common", saga), own2 = P("Lib two", "steamapps", "common", saga);
    Check("Steam's libraries", GameLocator.SteamFolders(steam).SequenceEqual([own2, own1]));

    // several installations on one PC
    Put(Path.Combine(own2, "Game", "battlegrounds_x1.exe"), Exe(".bind")); Put(P("Gog two", "Game", "battlegrounds_x1.exe"), Exe(".text")); Text(P("Gog two", "goggame-1421404646.info"), "x"); Put(P("Copy", "Battlegrounds.exe"), Exe(".text"));
    bool Finds(string self) => GameLocator.Installs(GameLocator.Candidates(null, self)).Any(i => i.Dir.Equals(P("Gog two", "Game"), StringComparison.OrdinalIgnoreCase));
    Check("the game the launcher lies in", Finds(P("Gog two", "Game")) && Finds(P("Gog two")) && Finds(P("Gog two", "Game", "launcher")) && !Finds(P("Temp")));
    var installs = GameLocator.Installs([null, P("Gog two"), own1, own2, P("Gog two", "Game").ToUpperInvariant() + @"\", P("Copy"), P("nowhere")]);
    Check("each installation once, in order", installs.Select(x => x.Dir).SequenceEqual([P("Gog two", "Game"), Path.Combine(own2, "Game"), P("Copy")]));
    Check("... and where it comes from", installs.Select(x => x.Kind).SequenceEqual(["GOG", "Steam", "Other"]));
    Check("started by Steam: its installation", GameLocator.FromArguments(["--updated", Path.Combine(own2, "swgbg.exe")]) == Path.Combine(own2, "Game") && GameLocator.FromArguments(["swgbg.exe", P("nowhere", "a.exe")]) == null);

    // 2.0.4 replaced the old file
    void As204() { gog.Install(); var m = gog.LoadManifest()!; m.Files["win32.dll"] = Convert.ToHexString(System.Security.Cryptography.SHA256.HashData(good!)); m.BackedUp.Add("win32.dll"); Put(P("Gog", "SWGBModern", "backup", "win32.dll"), oldGog); Put(music, good!); Text(P("Gog", "SWGBModern", "manifest.json"), System.Text.Json.JsonSerializer.Serialize(m)); }
    As204(); Check("replaced by 2.0.4: noticed", gog.State() == InstallState.Outdated);
    gog.Install(); Check("... and given back", Untouched() && gog.State() == InstallState.Installed && !File.Exists(P("Gog", "SWGBModern", "backup", "win32.dll")));
    As204(); gog.Uninstall(true); Check("... also when uninstalling", Untouched());
    As204(); Put(music, plain); gog.Install(); gog.Uninstall(true); Check("... but a newer file of the player stays", File.ReadAllBytes(music).AsSpan().SequenceEqual(plain));

    // the launcher's log
    // before 2.0.4 logs, dumps and captures were in three places
    Text(P("Old", "SWGBModern.log"), "new log"); Text(P("Old", "CrashDumps", "swgb-20260101-000000.dmp"), "d"); Text(P("Old", "CrashDumps", "theirs.txt"), "t");
    Text(P("Old", "SWGBModern", "captures", "one", "clip.avi"), "c"); Text(P("Old", "SWGBModern", "logs", "SWGBModern.log"), "old log");
    LogFolder.Collect(P("Old")); LogFolder.Collect(P("Old"));
    Check("old logs, dumps and captures come to the logs folder", Read(P("Old", "SWGBModern", "logs", "SWGBModern.log")) == "new log" && File.Exists(P("Old", "SWGBModern", "logs", "crash dumps", "swgb-20260101-000000.dmp"))
        && File.Exists(P("Old", "SWGBModern", "logs", "captures", "one", "clip.avi")) && !Directory.Exists(P("Old", "SWGBModern", "captures")) && !File.Exists(P("Old", "SWGBModern.log")));
    Check("... and what is not ours stays", Directory.GetFileSystemEntries(P("Old", "CrashDumps")).Length == 1);

    // files are swapped in whole
    Put(P("Swap", "x.dll"), new byte[1000]);
    using (new FileStream(P("Swap", "x.dll"), FileMode.Open, FileAccess.Read, FileShare.ReadWrite))      // could be written to, but not replaced
    {
        bool refused = false; try { SafeFile.WriteBytes(P("Swap", "x.dll"), new byte[9], 2); } catch (Exception e) when (e is IOException or UnauthorizedAccessException) { refused = true; }
        Check("a file is replaced as a whole or not at all", refused && new FileInfo(P("Swap", "x.dll")).Length == 1000 && Directory.GetFiles(P("Swap")).Length == 1);
    }
    SafeFile.WriteBytes(P("Swap", "x.dll"), new byte[5], 2); Check("... and replaced when it is free", new FileInfo(P("Swap", "x.dll")).Length == 5);
    var pack = new MemoryStream();
    using (var z = new ZipArchive(pack, ZipArchiveMode.Create, true)) using (var w = z.CreateEntry("ffmpeg-1/bin/ffmpeg.exe").Open()) for (int i = 0; i < 90000; i++) w.Write(Encoding.ASCII.GetBytes($"{i * 7919}, "));
    var damaged = pack.ToArray(); Put(P("Pack", "good.zip"), damaged); Array.Fill(damaged, (byte)0xFF, damaged.Length / 2, 400); Put(P("Pack", "bad.zip"), damaged);
    var ff = P("Pack", "tool", "ffmpeg.exe"); bool broke = false;
    try { Intros.Unpack(P("Pack", "bad.zip"), ff); } catch (InvalidDataException) { broke = true; }
    Check("a damaged FFmpeg download leaves nothing that looks like FFmpeg", broke && !File.Exists(ff) && Directory.GetFiles(P("Pack", "tool")).Length == 0);
    Intros.Unpack(P("Pack", "good.zip"), ff); Check("... a good one is unpacked", new FileInfo(ff).Length > 500000);
    var net = new System.IO.Pipelines.Pipe(); var got = new MemoryStream(); long told = 0; bool gaveUp = false;
    await net.Writer.WriteAsync(new byte[3]);       // then nothing more, but the connection stays
    try { await Download.Copy(net.Reader.AsStream(), got, d => told = d, TimeSpan.FromMilliseconds(300)).WaitAsync(TimeSpan.FromSeconds(10)); } catch (IOException) { gaveUp = true; }
    Check("a download that stops is given up", gaveUp && got.Length == 3 && told == 3);

    LauncherLog.Folder = P("Log0"); LauncherLog.Write("first"); LauncherLog.MoveTo(P("Log"));
    Check("the log moves with its lines", Read(LauncherLog.FilePath).Contains("first") && !File.Exists(P("Log0", "launcher.log")));
    Text(P("aFile"), "x"); LauncherLog.MoveTo(P("aFile", "logs")); LauncherLog.Write("second");
    Check("... but not to a place it can't write to", Read(P("Log", "launcher.log")).Contains("second"));
    LauncherLog.Write("at " + Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), "x") + @" and D:\Users\" + Environment.UserName + @"\y");
    var log = Read(LauncherLog.FilePath);
    Check("log without the user's name", log.Contains(@"at %USERPROFILE%\x and D:\Users\%USERNAME%\y") && !log.Contains("\\" + Environment.UserName + "\\"));
    LauncherLog.Write(new string('x', 1 << 20)); LauncherLog.Write("new");
    Check("a long log starts anew", new FileInfo(LauncherLog.FilePath).Length < 100 && File.Exists(P("Log", "launcher.previous.log")));

    // Windows' placeholders for DirectPlay are not DirectPlay (they are kept in WinSxS even when it is on)
    var store = Directory.GetDirectories(Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.Windows), "WinSxS"), "x86_microsoft-windows-d..directplay4-payload_*")
        .Where(d => File.Exists(Path.Combine(d, "dplayx.dll")) && File.Exists(Path.Combine(d, "dpwsockx.dll"))).ToLookup(d => new FileInfo(Path.Combine(d, "dplayx.dll")).Length < 20000);
    foreach (var d in store[true]) Check("placeholder is not taken for DirectPlay", !SystemInfo.DirectPlayInstalled(d));
    if (!store[true].Any()) Console.WriteLine("      no DirectPlay placeholder on this PC");
    Check("no files, no DirectPlay", !SystemInfo.DirectPlayInstalled(P("Log")));
    // on Linux: Wine's own DirectPlay or Microsoft's
    bool InWine(string folder, string mark)
    {
        Directory.CreateDirectory(P("Prefix", "drive_c", "windows", folder));
        foreach (var f in new[] { "dplayx.dll", "dpwsockx.dll" }) File.WriteAllText(P("Prefix", "drive_c", "windows", folder, f), "MZ".PadRight(0x40) + mark.PadRight(0x100));
        return Wine.HasDirectPlay(P("Prefix"));
    }
    Check("no Wine folder, no DirectPlay", !Wine.HasDirectPlay(P("Prefix")));
    Check("Wine's DirectPlay is not Microsoft's", !InWine("system32", "Wine builtin DLL") && InWine("system32", "This program"));
    Check("the 32-bit files count", !InWine("syswow64", "Wine builtin DLL") && InWine("syswow64", "This program"));

    // a 32-bit program without a window that never ends, like a game stuck at its start
    var stuckExe = P("Stuck", "battlegrounds_x1.4gb.exe"); Directory.CreateDirectory(P("Stuck"));
    File.Copy(Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.SystemX86), "cmd.exe"), stuckExe);
    using (var stuck = System.Diagnostics.Process.Start(new System.Diagnostics.ProcessStartInfo(stuckExe, "/q /c for /l %i in (0,0,1) do @rem") { CreateNoWindow = true, UseShellExecute = false })!)
        try
        {
            Check("no window is noticed", await GameProcess.WaitForWindow(stuck, stuckExe, TimeSpan.FromSeconds(1)) == StartResult.NoWindow);
            using (var again = GameProcess.Running(P("Stuck", "battlegrounds_x1.exe"))) Check("found as the running game", again?.Id == stuck.Id);
            Check("another game is not", GameProcess.Running(P("Other", "battlegrounds_x1.exe")) == null);
            var report = GameProcess.Report(stuck); Console.WriteLine("      " + report.ReplaceLineEndings("\n      "));
            Check("the report says where it is", report.Contains("  at ") && System.Text.RegularExpressions.Regex.IsMatch(report, @"called from \S+\+[0-9a-f]+") && report.Contains(stuckExe));
            var dump = GameProcess.Dump(stuck, P("Stuck"));
            Check("dump", dump != null && File.ReadAllBytes(dump).AsSpan(0, 4).SequenceEqual("MDMP"u8));
            Check("still running after the report", !stuck.HasExited);
        }
        finally { stuck.Kill(); stuck.WaitForExit(); }
    using (var ends = System.Diagnostics.Process.Start(new System.Diagnostics.ProcessStartInfo(stuckExe, "/c exit 5") { CreateNoWindow = true, UseShellExecute = false })!)
        Check("a program that ends is noticed", await GameProcess.WaitForWindow(ends, stuckExe, TimeSpan.FromSeconds(10)) == StartResult.Ended && ends.ExitCode == 5);
    // the texts of a DLL, read from the file, against what Windows itself says
    foreach (var (dll, ids) in new[] { (Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.System), "en-US", "winmm.dll.mui"), Enumerable.Range(0, 3000)),
                 ("../Game/language.dll", Enumerable.Range(1000, 40000)), ("../Game/language_x1.dll", Enumerable.Range(1000, 40000)), ("../_test_ef/Game/language_x2.dll", Enumerable.Range(1000, 40000)), ("../_test_ef/Game/efpatch.dll", Enumerable.Range(1, 65000)) })
    {
        if (!File.Exists(dll)) { Console.WriteLine($"      not on this PC: {dll}"); continue; }
        var module = LoadLibraryExW(Path.GetFullPath(dll), 0, 0x22); var table = new StringTable(File.ReadAllBytes(dll));
        int same = 0, other = 0; var to = new char[8192];
        foreach (var id in ids) { int n = LoadStringW(module, (uint)id, to, to.Length); if (n == 0 && string.IsNullOrEmpty(table.Text(id))) continue; if (new string(to, 0, n) == table.Text(id)) same++; else other++; }
        FreeLibrary(module);
        Check($"texts of {Path.GetFileName(dll)}: {same} the same, {other} not", other == 0 && same > 0);
    }
    Check("a file without texts has none", new StringTable(new byte[300]).Text(1) == null && new StringTable([]).Text(1) == null);

    // Cabinets packed by Windows itself: a program (with calls, which LZX treats in a special way), text and noise
    var noise = new byte[200_001]; new Random(5).NextBytes(noise);
    var packedFiles = new Dictionary<string, byte[]>
    {
        ["program.dll"] = File.ReadAllBytes(Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.SystemX86), "d3dx9_43.dll") is var directX && File.Exists(directX) ? directX : Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.SystemX86), "shell32.dll")),
        ["noise.bin"] = noise, ["text.txt"] = Encoding.UTF8.GetBytes(string.Concat(Enumerable.Range(0, 60000).Select(i => $"line {i % 977} of {i}\r\n"))), ["small.txt"] = "x"u8.ToArray(),
    };
    Directory.CreateDirectory(P("Cab"));
    foreach (var (n, d) in packedFiles) File.WriteAllBytes(P("Cab", n), d);
    await Task.WhenAll(new[] { "None", "MSZIP", "LZX:15", "LZX:21" }.Select(async kind =>
    {
        var name = kind.Replace(":", "");
        File.WriteAllText(P("Cab", name + ".ddf"), $".Set CabinetNameTemplate={name}.cab\r\n.Set DiskDirectoryTemplate={P("Cab")}\r\n.Set MaxDiskSize=0\r\n.Set Cabinet=on\r\n.Set Compress={(kind == "None" ? "off" : "on")}\r\n" +
            $".Set RptFileName=nul\r\n.Set InfFileName=nul\r\n{(kind == "None" ? "" : $".Set CompressionType={kind.Split(':')[0]}\r\n")}{(kind.Contains(':') ? $".Set CompressionMemory={kind.Split(':')[1]}\r\n" : "")}" +
            string.Join("\r\n", packedFiles.Keys.Select(f => $"\"{P("Cab", f)}\" \"Sub\\{f.ToUpperInvariant()}\"")) + "\r\n");
        using var make = System.Diagnostics.Process.Start(new System.Diagnostics.ProcessStartInfo("makecab.exe", $"/F \"{P("Cab", name + ".ddf")}\"") { CreateNoWindow = true, UseShellExecute = false, RedirectStandardOutput = true, WorkingDirectory = P("Cab") })!;
        await make.StandardOutput.ReadToEndAsync(); await make.WaitForExitAsync();
    }));
    foreach (var name in new[] { "None", "MSZIP", "LZX15", "LZX21" })
    {
        var cab = File.ReadAllBytes(P("Cab", name + ".cab"));
        byte[] inProgram = [.. new byte[1000], .. "MSCF"u8, 0, 0, 0, 0, .. new byte[500], .. cab, .. new byte[100]];       // self-extracting
        var clock = System.Diagnostics.Stopwatch.StartNew();
        var taken = Cabinet.Extract(inProgram, packedFiles.Keys);
        Check($"cabinet {name}: {taken.Count} files, {cab.Length / 1000} KB, {clock.ElapsedMilliseconds} ms", taken.Count == packedFiles.Count && packedFiles.All(f => taken[f.Key].AsSpan().SequenceEqual(f.Value)));
        Check($"cabinet {name}: one file", Cabinet.Extract(cab, ["small.txt", "missing.txt"]) is { Count: 1 } one && one["small.txt"].Length == 1);
        var broken = (byte[])cab.Clone(); for (int i = 2000; i < broken.Length; i += 9973) broken[i] ^= 0x5A;
        bool fine; try { Cabinet.Extract(broken, ["program.dll"]); fine = true; } catch (InvalidDataException) { fine = true; } catch (Exception e) { Console.WriteLine("      " + e); fine = false; }
        Check($"cabinet {name}: a damaged one ends well", fine);
    }

    // Downloads for Linux: only the exact file is kept
    LauncherLog.Home = P("Settings"); LauncherLog.Folder = P("Settings");
    var listen = new System.Net.Sockets.TcpListener(System.Net.IPAddress.Loopback, 0); listen.Start();
    int asked = 0; var served = noise;
    _ = Task.Run(async () =>
    {
        while (true)
        {
            using var c = await listen.AcceptTcpClientAsync(); asked++;
            var s = c.GetStream(); await s.ReadAsync(new byte[4096]);
            await s.WriteAsync(Encoding.ASCII.GetBytes($"HTTP/1.1 200 OK\r\nContent-Length: {served.Length}\r\nConnection: close\r\n\r\n")); await s.WriteAsync(served);
        }
    });
    var wantedFile = new SetupFile("Noise", $"http://127.0.0.1:{((System.Net.IPEndPoint)listen.LocalEndpoint).Port}/a/noise.bin", noise.Length, Convert.ToHexString(System.Security.Cryptography.SHA256.HashData(noise)).ToLowerInvariant());
    double far = 0;
    var fetched = await LinuxSetup.Fetch(wantedFile, d => far = d, default);
    Check("a download", File.ReadAllBytes(fetched).AsSpan().SequenceEqual(noise) && far == 1);
    await LinuxSetup.Fetch(wantedFile, _ => { }, default); Check("one that is there isn't downloaded again", asked == 1);
    File.Delete(fetched);
    foreach (var (what, bytes) in new[] { ("changed", noise.Select((b, i) => i == 7 ? (byte)(b + 1) : b).ToArray()), ("longer", [.. noise, 1]), ("shorter", noise[..^1]) })
    {
        served = bytes; bool refused = false;
        try { await LinuxSetup.Fetch(wantedFile, _ => { }, default); } catch (InvalidDataException) { refused = true; }
        Check($"a {what} file is refused and removed", refused && Directory.GetFiles(P("Settings", "downloads")).Length == 0);
    }
    using (var stop = new CancellationTokenSource())
    {
        served = noise; bool canceled = false;
        try { await LinuxSetup.Fetch(wantedFile, _ => stop.Cancel(), stop.Token); } catch (OperationCanceledException) { canceled = true; }
        Check("a canceled download leaves nothing", canceled && Directory.GetFiles(P("Settings", "downloads")).Length == 0);
    }
    listen.Stop();
    bool offline = false; try { await LinuxSetup.Fetch(wantedFile, _ => { }, default); } catch (IOException e) when (e.Message.Contains("internet connection")) { offline = true; }
    Check("no connection: said in plain words", offline);

    // which Linux it is, and its command for Wine; the texts are from /etc/os-release there
    string? Command(string ids, bool image = false) => Distro.From("PRETTY_NAME=\"Name 1\"\n" + ids.Replace(";", "\n"), image).Command;
    Check("Ubuntu, Mint and Debian", new[] { "ID=ubuntu;ID_LIKE=debian", "ID=linuxmint;ID_LIKE=\"ubuntu debian\"", "ID=debian" }.All(i => Command(i)?.EndsWith("apt install wine wine32:i386") == true));
    Check("Arch, Fedora and openSUSE", Command("ID=arch") == "sudo pacman -Syu wine" && Command("ID=manjaro;ID_LIKE=arch") == "sudo pacman -Syu wine" && Command("ID=fedora") == "sudo dnf install wine"
        && Command("ID=\"opensuse-tumbleweed\";ID_LIKE=\"opensuse suse\"")!.EndsWith("wine-32bit") && Command("ID=\"opensuse-leap\";ID_LIKE=\"suse opensuse\"") == "sudo zypper install wine");
    Check("no command where it would not work", new[] { "ID=steamos;ID_LIKE=arch", "ID=nixos", "ID=\"rocky\";ID_LIKE=\"rhel centos fedora\"", "ID=void", "" }.All(i => Command(i) == null) && Command("ID=fedora", image: true) == null);
    Check("the name of the Linux", Distro.From("NAME='A'\nPRETTY_NAME=\"A 24.04 LTS\"", false).Name == "A 24.04 LTS" && Distro.From("", false).Name == "Linux");

    // the newest Proton, as GitHub describes it: the file for this processor, only from that project and with a checksum
    string Release(string tag, string at = "https://github.com/a/b/releases/download/x/", string digest = "sha256:ab") => "{\"tag_name\":\"" + tag + "\",\"assets\":[" + string.Join(",",
        new[] { "GE-Proton11-20-aarch64.sha512sum", "GE-Proton11-20-aarch64.tar.gz", "GE-Proton11-20-x86_64.sha512sum", "GE-Proton11-20-x86_64.tar.gz" }.Select(n => $$"""{"name":"{{n}}","size":5,"digest":"{{digest}}","browser_download_url":"{{at}}{{n}}"}""")) + "]}";
    bool Refused(string release) { try { Proton.Asset("P", "a/b", release, Proton.IsProton); return false; } catch (KeyNotFoundException) { return true; } }
    var newest = Proton.Asset("P", "a/b", Release("GE-Proton11-20"), Proton.IsProton);
    Check("the newest Proton", newest is { Version: "GE-Proton11-20", File: { FileName: "GE-Proton11-20-x86_64.tar.gz", Size: 5, Sha256: "ab" } } && Proton.IsProton("GE-Proton9-27.tar.gz"));
    Check("... not from elsewhere, without a checksum or with a path as its name", Refused(Release("v", at: "https://example.com/")) && Refused(Release("v", digest: "")) && Refused(Release("../v")) && Refused(Release("..")) && Refused(Release("")));

    // what is only used on Linux, as far as it can be tried here
    string[] reg = ["WINE REGISTRY Version 2", @"[Software\\EF: X\\Configurator\\Sub] 1", "\"Window Mode\"=dword:00000007", @"[Software\\EF: X\\Configurator] 1734", "#time=1", "\"Name\"=\"text\"", "\"Window Mode\"=dword:0000001f", "", "[Other]", "\"Fps\"=dword:00000001"];
    Check("Wine's registry file", Wine.Number(reg, @"Software\EF: X\Configurator", "Window Mode") == 31 && Wine.Number(reg, @"Software\EF: X\Configurator", "Fps") == null && Wine.Number(reg, @"Software\EF: X", "Window Mode") == null);
    string[] programs = ["/home/a/Game/battlegrounds_x1.4gb.exe", "/home/a/Game/battlegrounds_x1.exe"];
    Check("the game's process under Wine", GameProcess.IsGame("Z:\\home\\a\\Game\\battlegrounds_x1.exe\0NOSTARTUP\0", null, programs) && GameProcess.IsGame("/usr/bin/wine\0/home/a/Game/battlegrounds_x1.4gb.exe\0NOSTARTUP\0", null, programs)
        && !GameProcess.IsGame("Z:\\home\\b\\Game\\battlegrounds_x1.exe\0", "/home/b/Game", programs) && !GameProcess.IsGame("bash\0", "/home/a/Game", programs) && !GameProcess.IsGame("", null, programs));
    foreach (var dir in new[] { P("Home", "Games", "SWGB"), P("Home", ".wine", "drive_c", "GOG Games", "Saga", "Game"), P("Home", ".local", "share", "Steam", "steamapps", "common", "STAR WARS - Galactic Battlegrounds Saga", "Game") }) Text(Path.Combine(dir, "Battlegrounds.exe"), "x");
    Check("games in a Linux home folder", GameLocator.Installs(GameLocator.OnLinux(P("Home"))).Count == 3);
    Check("facts about the PC", GameProcess.Facts(stuckExe).Contains("DirectPlay"));
}
finally
{
    foreach (var f in Directory.EnumerateFiles(root, "*", SearchOption.AllDirectories)) File.SetAttributes(f, FileAttributes.Normal);
    Directory.Delete(root, true);
    Microsoft.Win32.Registry.CurrentUser.DeleteSubKeyTree(efKey, false);
}
return bad;

[System.Runtime.InteropServices.DllImport("kernel32.dll", CharSet = System.Runtime.InteropServices.CharSet.Unicode)] static extern nint LoadLibraryExW(string file, nint reserved, uint flags);
[System.Runtime.InteropServices.DllImport("kernel32.dll")] static extern bool FreeLibrary(nint module);
[System.Runtime.InteropServices.DllImport("user32.dll", CharSet = System.Runtime.InteropServices.CharSet.Unicode)] static extern int LoadStringW(nint module, uint id, char[] text, int size);

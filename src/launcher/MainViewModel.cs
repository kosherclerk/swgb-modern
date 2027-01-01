using System.Collections.ObjectModel;
using System.ComponentModel;
using System.IO;
using System.Runtime.CompilerServices;
using System.Text.Json;
using SWGBModern.Core;

namespace SWGBModern;

public sealed record Choice(string Value, string Label)
{
    public override string ToString() => Label;
}

public sealed record ProgramChoice(GameVariant Value)
{
    public override string ToString() => GameExecutable.VariantName(Value);
}

/// <summary>Launcher-only preferences (game location etc.), stored per user.</summary>
public sealed class LauncherPrefs
{
    public string? GameDir { get; set; }
    public List<string> KnownDirs { get; set; } = [];    // game folders chosen by hand
    public string LastGame { get; set; } = "CloneCampaigns";
    public bool LargeAddressAware { get; set; }
    public bool SkipIntro { get; set; } = true;
    public bool CheckUpdates { get; set; } = true;
    public bool CloseOnPlay { get; set; }
    public bool LinuxAsked { get; set; }                    // the player has seen the offer to download DirectPlay
    public string ResolutionMode { get; set; } = "auto";   // auto | classic | custom
    public int NativeW { get; set; }                        // 0 = detect
    public int NativeH { get; set; }
    public string? ModsFolder { get; set; }                 // null = ModLibrary.DefaultFolder
    public double Scale { get; set; }                       // 0 = closest to original
    public Dictionary<string, int?>? EfBefore { get; set; } // Expanding Fronts' own settings before a preset changed them
    public bool EfOwnResolution { get; set; }               // the player wants EF's own resolution: don't ask again
    public List<string> PictureOnly { get; set; } = [];     // versions that use the mod only for the picture (GameExecutable.Key)
    public string? Language { get; set; }                   // null = that of the system
    public string? Profile { get; set; }                    // faithful | enhanced | custom (null = first run)

    private static string PathOf => System.IO.Path.Combine(LauncherLog.Home, "launcher.json");

    public static LauncherPrefs Load()
    {
        try { if (File.Exists(PathOf)) return JsonSerializer.Deserialize<LauncherPrefs>(File.ReadAllText(PathOf)) ?? new(); }
        catch { }
        return new();
    }

    public void Save()
    {
        Directory.CreateDirectory(System.IO.Path.GetDirectoryName(PathOf)!);
        SafeFile.WriteText(PathOf, JsonSerializer.Serialize(this, new JsonSerializerOptions { WriteIndented = true }));
    }
}

public sealed class MainViewModel : INotifyPropertyChanged
{
    public event PropertyChangedEventHandler? PropertyChanged;
    private void On([CallerMemberName] string? n = null) => PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(n));
    private bool Set<T>(ref T field, T value, [CallerMemberName] string? n = null)
    {
        if (EqualityComparer<T>.Default.Equals(field, value)) return false;
        field = value;
        On(n);
        if (n is nameof(GameFps)) { On(nameof(EnhSmooth)); On(nameof(EnhFast)); }
        if (n is nameof(GameFps) or nameof(HdText) or nameof(SmoothFog)) On(nameof(ProfileText));
        if (n is nameof(Units) or nameof(ZoomOut) or nameof(Filter) or nameof(ScaleMode) or nameof(Mode) or nameof(HdText)) On(nameof(SizeSummary));
        if (n is nameof(CustomWidth) or nameof(CustomHeight) or nameof(Units)) { On(nameof(CanDetail)); On(nameof(CanSnap)); On(nameof(SizeSummary)); }
        return true;
    }

    public LauncherPrefs Prefs { get; } = LauncherPrefs.Load();

    // ---------------------------------------------------------------- choices
    public List<Choice> Renderers { get; } =
    [
        new("auto", T("Automatic (recommended)")), new("d3d11", "Direct3D 11"),
        new("d3d12", "Direct3D 12"),
        new("d3d10", "Direct3D 10.1"), new("vulkan", "Vulkan"),
        new("opengl", "OpenGL 3.3"), new("software", T("Software (uses the CPU only)")),
    ];
    public List<Choice> Modes { get; } = [new("borderless", T("Borderless fullscreen")), new("windowed", T("Windowed"))];
    public List<Choice> ScaleModes { get; } =
    [
        new("aspect", T("As large as possible, not distorted")), new("integer", T("Only 1x, 2x, 3x... (may leave a black border)")), new("stretch", T("Stretched to the whole screen")),
    ];
    public List<Choice> Filters { get; } =
    [
        new("auto", T("Automatic (recommended)")), new("nearest", T("Nearest (hard pixels)")), new("sharp", T("Sharp (even pixels at every size)")), new("bilinear", T("Bilinear (soft)")),
        new("bicubic", T("Bicubic (smooth, experimental)")), new("lanczos", T("Lanczos (smooth and crisp, experimental)")),
    ];
    public List<Choice> Monitors { get; } = SystemInfo.Monitors()
        .Select(m => new Choice(m.Primary ? "" : m.Device, m.Primary ? F($"Primary - Monitor {m.Number}: {m.W} x {m.H} @ {m.Hz} Hz") : F($"Monitor {m.Number}: {m.W} x {m.H} @ {m.Hz} Hz"))).ToList();
    public bool MultiMonitor => Monitors.Count > 1;
    private string _monitor = "";
    public string Monitor
    {
        get => _monitor;
        set
        {
            if (!Set(ref _monitor, value ?? "")) return;
            bool best = Size == Recommended;
            SystemInfo.TargetDevice = string.IsNullOrEmpty(_monitor) ? null : _monitor;
            RebuildSizes(best ? "auto" : Size);
        }
    }
    public ObservableCollection<Choice> ZoomInChoices { get; } = [new("100", T("Off")), new("125", T("Up to 125%")), new("150", T("Up to 150%")), new("200", T("Up to 200%"))];
    public string ZoomIn { get; set { if (Set(ref field, value ?? field)) { On(nameof(ZoomEnabled)); On(nameof(CanSnap)); } } } = "100";
    /// <summary>How much of the map is seen: as much as on this screen (src/ddraw/camera.cpp). Empty: as much as fits.</summary>
    public ObservableCollection<Choice> Cameras { get; } = [new("", T("As much as fits on your screen")), .. new[] { "1024x768", "1280x1024", "1366x768", "1600x900", "1920x1080", "2560x1440" }.Select(CameraChoice)];
    private static Choice CameraChoice(string size) => new(size, F($"As much as on a {size} screen"));
    public string Camera { get; set { if (Set(ref field, value ?? field)) foreach (var n in new[] { nameof(HasCamera), nameof(NoCamera), nameof(CanZoomOut), nameof(CameraOnlyMultiplayer), nameof(SizeSummary) }) On(n); } } = "";
    public bool HasCamera => Camera != "";
    public bool NoCamera => !HasCamera;
    public bool CameraForAll { get; set => Set(ref field, value); }
    /// <summary>"Only the picture" leaves the game as it is, except where the players have to be equal.</summary>
    public bool CameraOnlyMultiplayer => HasCamera && PictureOnly;
    public bool ZoomSnap { get; set => Set(ref field, value); } = true;
    // zoom is on when it can go either way from 100%
    public bool ZoomEnabled => ZoomOut != "100" || ZoomIn != "100";
    public bool CanZoom => EnhWidescreen && !PictureOnly;
    public bool CanZoomOut => CanZoom && NoCamera;
    public bool CanSnap => CanZoom && (ZoomEnabled || StartZoom() < 100);
    public List<Choice> PanelStyles { get; } = [new("stretch", T("Full width")), new("center", T("Original size, centered"))];
    public List<Choice> Resamplers { get; } = [new("sinc", T("Best (sinc)")), new("cubic", T("Medium (cubic)")), new("linear", T("Low (linear)"))];
    public ObservableCollection<GameExecutable> Games { get; } = [];

    // ---------------------------------------------------------------- state
    public string? GameDir { get; set { if (Set(ref field, value)) { LogHere(); Reload(); } } }
    public ObservableCollection<GameInstall> Installs { get; } = [];
    /// <summary>The installation shown on the Play tab. Each has the mod and settings of its own.</summary>
    public GameInstall? SelectedInstall
    {
        get => Installs.FirstOrDefault(i => i.Dir == GameDir);
        set { if (value != null && value.Dir != GameDir) SwitchTo(value.Dir); }
    }
    /// <summary>Keeps what was set for the current installation, and shows the other one's settings. One that has none yet takes over the current ones.</summary>
    public void SwitchTo(string dir)
    {
        SaveAll(closing: true);
        dir = Installs.FirstOrDefault(i => i.Dir.Equals(dir, StringComparison.OrdinalIgnoreCase))?.Dir ?? dir;
        bool first = !File.Exists(Path.Combine(dir, Installer.IniName)) && GameDir != null && File.Exists(IniPath);
        var current = first ? new IniFile(IniPath) : null;
        if (Installs.All(i => i.Dir != dir)) Installs.Add(new GameInstall(dir));
        if (!Prefs.KnownDirs.Contains(dir, StringComparer.OrdinalIgnoreCase)) Prefs.KnownDirs.Add(dir);
        GameDir = dir;
        if (current != null) Load(current);
        Prefs.GameDir = dir; Prefs.Save();
        On(nameof(SelectedInstall));
        Status = F($"Selected the game in {dir}.");
    }
    public GameExecutable? SelectedGame { get; set { if (Set(ref field, value)) { On(nameof(IsExpandingFronts)); On(nameof(PictureOnly)); On(nameof(UseEverything)); On(nameof(ProfileText)); PictureOnlyChanged(); On(nameof(IsMod)); On(nameof(CanUse4Gb)); if (value?.Mod is { } m) _modProgram = m.Runs; On(nameof(ModProgram)); _ = ShowRulesCode(); } } }
    public bool CanUse4Gb => SelectedGame is not { } g || !Installer.IsSteam(g.ExePath);
    public bool IsMod => SelectedGame?.Mod != null;
    /// <summary>The selected version uses the mod only for the picture and plays as it did without it. The other settings are kept but don't count.</summary>
    public bool PictureOnly
    {
        get => SelectedGame is { } g && Prefs.PictureOnly.Contains(g.Key);
        set
        {
            if (SelectedGame is not { } g || value == PictureOnly) return;
            if (value) Prefs.PictureOnly.Add(g.Key); else Prefs.PictureOnly.Remove(g.Key);
            On(); On(nameof(UseEverything)); On(nameof(ProfileText)); PictureOnlyChanged();
        }
    }
    private void PictureOnlyChanged() { foreach (var n in new[] { nameof(CanDetail), nameof(CanZoom), nameof(CanZoomOut), nameof(CanSnap), nameof(CameraOnlyMultiplayer) }) On(n); }
    public bool UseEverything { get => !PictureOnly; set => PictureOnly = !value; }
    /// <summary>Where the selected version runs: the game's folder or the mod's own copy.</summary>
    /// <summary>The launcher's log goes to the game's logs folder, but not into a game without the mod.</summary>
    public void LogHere() { if (GameDir != null && Directory.Exists(Path.Combine(GameDir, "SWGBModern"))) LauncherLog.MoveTo(LogFolder.Of(GameDir)); }

    /// <summary>For a bug report: what is chosen and what the settings file doesn't say.</summary>
    public string Facts()
    {
        var (w, h) = EffectiveResolution();
        var s = $"game: {SelectedGame?.Name}, {SelectedGame?.ExePath}\r\ninstallations: {string.Join("; ", Installs.Select(i => i.Kind + ": " + i.Dir))}\r\nstate: {(IsInstalled ? "installed" : "not installed")}, 4 GB {LargeAddressAware}\r\n" +
                $"game size: {w}x{h} (size {Size}, units {Units}), monitors: {string.Join("; ", SystemInfo.Monitors().Select(m => $"{m.W}x{m.H} at {m.Hz} Hz{(m.Primary ? " (primary)" : "")}"))}\r\nlanguage: {Lang.Current}, system {System.Globalization.CultureInfo.InstalledUICulture.Name}";
        return IsExpandingFronts && ActiveDir is { } dir ? s + "\r\nExpanding Fronts: " + new EfSettings(dir).Describe() : s;
    }

    public string? ActiveDir => SelectedGame?.Dir ?? GameDir;

    // mods
    public ModLibrary Mods => new(Prefs.ModsFolder);
    public string ModsFolder => Mods.Folder;
    public List<ProgramChoice> ModPrograms { get; } = Enum.GetValues<GameVariant>().Select(v => new ProgramChoice(v)).ToList();
    private GameVariant _modProgram;
    /// <summary>The program the selected mod starts.</summary>
    public GameVariant ModProgram
    {
        get => _modProgram;
        set
        {
            if (SelectedGame?.Mod is not { } m || m.Runs == value) return;
            if (GameLocator.Executables(m.Dir).All(g => g.Variant != value)) { Status = F($"{m.Name} doesn't include {GameExecutable.VariantName(value)}."); On(); return; }
            ModLibrary.SetProgram(m, value);
            RefreshGames("mod:" + m.Name);
        }
    }
    public string RulesCode { get; set => Set(ref field, value); } = "";
    private async Task ShowRulesCode()
    {
        var g = SelectedGame;
        RulesCode = "";
        if (g == null) return;
        string code;
        try { code = await Task.Run(() => GenieFiles.RulesCode(g.Dir, g.Variant)); }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException) { return; }
        if (g == SelectedGame) RulesCode = code;
    }
    public bool ModBusy { get; set { Set(ref field, value); On(nameof(ModIdle)); On(nameof(CanInstall)); On(nameof(CanUninstall)); } }
    public bool ModIdle => !ModBusy;
    public double ModProgress { get; set => Set(ref field, value); }

    public void ModsFolderChanged() { On(nameof(ModsFolder)); RefreshGames(SelectedGame?.Key ?? ""); }

    public void RefreshGames(string select)
    {
        Games.Clear();
        if (GameDir != null) foreach (var g in GameLocator.Executables(GameDir)) Games.Add(g);
        foreach (var m in Mods.All())
            if (GameLocator.Executables(m.Dir) is { Count: > 0 } exes)
            {
                var exe = exes.FirstOrDefault(e => e.Variant == m.Runs) ?? exes[0];
                Games.Add(exe with { Name = m.Name, Mod = m });
            }
        SelectedGame = Games.FirstOrDefault(g => g.Key == select) ?? Games.FirstOrDefault();
    }

    /// <summary>A mod plays with the same settings as the game: they are kept once, in the game folder.</summary>
    public void CopySettingsTo(string dir)
    {
        if (GameDir == null || !File.Exists(IniPath)) return;
        var copy = Path.Combine(dir, Installer.IniName);
        File.Copy(IniPath, copy, true);
        var ini = new IniFile(copy); ini.Set("General", "Use", PictureOnly ? "picture" : "everything"); Directory.CreateDirectory(LogFolder.Of(GameDir)); ini.Set("Debug", "LogFolder", OperatingSystem.IsWindows() ? LogFolder.Of(GameDir) : Wine.PathOf(LogFolder.Of(GameDir))); ini.Save();     // one folder for all logs
    }
    public bool IsExpandingFronts => SelectedGame?.Variant == GameVariant.ExpandingFronts;
    private string _status = "";
    public string Status
    {
        get => _status;
        set { if (Set(ref _status, value) && value.Length > 0 && !value.Contains('%')) LauncherLog.Write("status: " + English(value)); }   // without the progress of downloads
    }
    /// <summary>There is something to uninstall.</summary>
    public bool IsInstalled => GameDir != null && new Installer(GameDir).State() != InstallState.NotInstalled;
    public bool CanInstall => ModIdle && GameDir != null;
    public bool CanUninstall => ModIdle && IsInstalled;
    public string InstallStateText { get; set => Set(ref field, value); } = "";
    public string Version => "v" + Installer.Version;
    public string DirectPlayText => ShowMultiplayerNeeds ? T("Wine's own version is installed. Single player works, but multiplayer needs Microsoft's version.")
        : SystemInfo.DirectPlayInstalled() ? T("Installed") : T("Not installed (the game may not start without it)");
    /// <summary>On Linux without Microsoft's DirectPlay.</summary>
    public bool ShowMultiplayerNeeds => !OperatingSystem.IsWindows() && LinuxSetup.NeedsDirectPlay;
    // Linux; not when Steam's Proton runs the game
    public static bool OnLinux => !OperatingSystem.IsWindows() && Steam.Command == null;
    public static bool CanResetWine => !Wine.PlayersPrefix;     // the player's own folder is left alone
    public string LinuxText => !OnLinux ? "" : LinuxSetup.NeedsWine ? T("Wine is missing. The launcher helps you set it up when you click Play.")
        : LinuxSetup.WineFails ? T("Your Wine can't run the game. Click \"Set up...\".")
        : F($"The game runs with {LinuxState.Program}.") + " " + (LinuxSetup.NeedsDirectPlay ? T("Ready for single player. Multiplayer needs one more download.") : T("Ready for single player and multiplayer."));
    public void LinuxChanged() { On(nameof(LinuxText)); On(nameof(ShowMultiplayerNeeds)); On(nameof(DirectPlayText)); }
    public bool DirectPlayMissing => !SystemInfo.DirectPlayInstalled();
    public void DirectPlayChanged() { On(nameof(DirectPlayText)); On(nameof(DirectPlayMissing)); }

    // display
    public string Renderer { get; set => Set(ref field, value ?? field); } = "auto";
    public string Mode { get; set => Set(ref field, value ?? field); } = "borderless";
    public string ScaleMode { get; set => Set(ref field, value ?? field); } = "aspect";
    public string Filter { get; set => Set(ref field, value ?? field); } = "auto";
    public bool VSync { get; set => Set(ref field, value); } = true;
    public bool PauseOnFocusLoss { get; set => Set(ref field, value); } = true;
    public bool FastTurns { get; set => Set(ref field, value); }
    public bool LockCursor { get; set => Set(ref field, value); } = true;
    public int MaxFps { get; set => Set(ref field, value); }

    // ---------------------------------------------------------------- size
    // One choice for how large the game is: a percentage of one to one, as in the display settings of Windows,
    // "custom" (the numbers beside it) or "classic" (the original 4:3 resolutions).
    public ObservableCollection<Choice> Sizes { get; } = [];
    private List<SystemInfo.ScaleOption> _scales = [];
    private string _size = "", _wide = "auto";
    public string Size
    {
        get => _size;
        set
        {
            if (value == null || value == _size) return;
            _size = value;
            if (value != "classic") _wide = value;
            SizeChanged();
        }
    }
    private void SizeChanged()
    {
        foreach (var n in new[] { nameof(Size), nameof(IsCustomSize), nameof(EnhWidescreen), nameof(CanDetail), nameof(CanZoom), nameof(CanZoomOut), nameof(CanSnap), nameof(ProfileText), nameof(SizeSummary) }) On(n);
    }
    public bool IsCustomSize => Size == "custom";
    private SystemInfo.ScaleOption? Scale => _scales.FirstOrDefault(o => o.Percent == Size);
    private string Recommended => _scales.FirstOrDefault(o => o.ClosestToOriginal)?.Percent ?? "";

    /// <summary>The sizes for the chosen monitor. want: a value of the list or "auto", the recommended one.</summary>
    private void RebuildSizes(string want)
    {
        var (mw, mh, _) = SystemInfo.PrimaryMonitor();
        _scales = SystemInfo.ScaleOptions(mw, mh);
        List<Choice> now = [.. _scales.Select((o, i) => new Choice(o.Percent, $"{o.Percent}% ({o.W}x{o.H}{(o.ClosestToOriginal ? ", " + T("recommended") : i == 0 ? ", " + T("smallest, shows the most of the map") : i == _scales.Count - 1 ? ", " + T("largest") : "")})")),
            new("custom", T("Another resolution...")), new("classic", T("Original 4:3 picture"))];
        // Only what is different, in the same order: emptied, the list would lose its choice
        for (int i = Sizes.Count - 1; i >= 0; i--) if (!now.Contains(Sizes[i])) Sizes.RemoveAt(i);
        for (int i = 0; i < now.Count; i++) if (i >= Sizes.Count || Sizes[i] != now[i]) Sizes.Insert(i, now[i]);
        // The list has dropped its choice if that entry was replaced. It ignores a value that it was given
        // before, so it gets another one first: 100% on one monitor is also 100% on the next.
        _size = ""; On(nameof(Size));
        _size = now.Any(c => c.Value == want) ? want : Recommended;
        if (_size != "classic") _wide = _size;
        SizeChanged();
    }

    /// <summary>What a settings file says. Each installation has its own; up to 2.1.0 there was one for all of them, in the launcher's settings.</summary>
    private void LoadSize(IniFile ini)
    {
        var saved = ini.GetString("Launcher", "Size", "").Trim().ToLowerInvariant();
        if (saved == "")
        {
            var (mw, mh, _) = SystemInfo.PrimaryMonitor();
            // For another size than the monitor's ("Native resolution" then): the game's resolution stays as it was.
            bool other = Prefs.NativeW > 0 && (Prefs.NativeW != mw || Prefs.NativeH != mh) && CustomWidth > 0;
            saved = Prefs.ResolutionMode != "auto" ? Prefs.ResolutionMode : other ? "custom" : Prefs.Scale > 0 ? ((int)Math.Round(Prefs.Scale * 100)).ToString() : "auto";
        }
        RebuildSizes(saved);
        if (CustomWidth <= 0 || CustomHeight <= 0) (CustomWidth, CustomHeight) = _scales.First(o => o.ClosestToOriginal) is var o ? (o.W, o.H) : default;
    }

    // The interface is as large as the size says, the battlefield is drawn at the
    // monitor's own resolution: the mod's zoom, starting zoomed out by the scale.
    public List<Choice> UnitChoices { get; } = [new("same", T("As large as the interface")), new("detail", T("Smaller, to see more of the map"))];
    public string Units { get; set => Set(ref field, value ?? field); } = "same";
    /// <summary>How large the game is drawn, in percent of the screen's own pixels (100: nothing to gain from smaller units).</summary>
    private double Enlarged => EnhWidescreen && EffectiveResolution().W is var w && SystemInfo.PrimaryMonitor().Width is var screen && w < screen ? 100.0 * screen / w : 100;
    public bool CanDetail => !PictureOnly && Enlarged > 100;
    private int StartZoom() => Units == "detail" && Enlarged > 100 ? Math.Max(40, (int)Math.Round(10000 / Enlarged)) : 100;
    public int CustomWidth { get; set => Set(ref field, value); } = 1920;
    public int CustomHeight { get; set => Set(ref field, value); } = 1080;
    public string PanelStyle { get; set => Set(ref field, value ?? field); } = "stretch";
    public ObservableCollection<Choice> ZoomChoices { get; } = [new("100", T("Off")), new("85", T("Up to 85%")), new("70", T("Up to 70%")), new("60", T("Up to 60% (uses the most CPU)"))];
    public string ZoomOut { get; set { if (Set(ref field, value ?? field)) { On(nameof(ZoomEnabled)); On(nameof(CanSnap)); } } } = "100";

    /// <summary>The resolution the game runs at in widescreen.</summary>
    public (int W, int H) EffectiveResolution()
    {
        if (IsCustomSize) return (Math.Max(1280, CustomWidth), Math.Max(720, CustomHeight));
        var o = Scale ?? _scales.First(o => o.ClosestToOriginal);
        return (o.W, o.H);
    }

    /// <summary>What the choices above it mean for the player, in one or two sentences.</summary>
    public string SizeSummary
    {
        get
        {
            if (!EnhWidescreen) return T("The game runs at its original resolutions, up to 1280x1024, and is enlarged for your screen.");
            var (w, h) = EffectiveResolution();
            if (HasCamera) return F($"The interface has the same size as on a {$"{w}x{h}"} screen, and you see as much of the map as on a {Camera} screen. You can't zoom out any further.");
            int start = StartZoom(), far = Math.Min(start, int.Parse(ZoomOut));
            string Seen(double percent) => $"{(int)Math.Round(w * 100 / percent)}x{(int)Math.Round(h * 100 / percent)}";
            var s = start < 100 ? F($"The interface has the same size as on a {$"{w}x{h}"} screen. The units are smaller, so you see as much of the map as on a {Seen(Math.Max(40, 10000 / Enlarged))} screen.")
                                : F($"Everything has the same size as on a {$"{w}x{h}"} screen, and you see the same amount of the map.");
            if (start < 100 && !HdText) s += " " + T("Turn on HD text on the Components tab to keep messages easy to read.");
            if (start < 100 && ZoomOut != "100" && far == start) s += " " + T("You can't zoom out any further, because the units are already smaller than the limit under 'Zoom out'.");
            if (far < start) s += " " + F($"If you zoom out all the way, you see as much as on a {Seen(far)} screen.");
            var (mw, mh, _) = SystemInfo.PrimaryMonitor();
            if (Filter == "nearest" && ScaleMode != "integer" && Mode != "windowed" && (mw % w != 0 || mh % h != 0)) s += " " + T("With the Nearest filter, some pixels look larger than others at this size. The Automatic filter avoids that.");
            return s;
        }
    }

    // fixes
    public int GameFps { get; set => Set(ref field, value); } = 60;
    public int MinimapMs { get; set => Set(ref field, value); } = 100;
    public ObservableCollection<Choice> AutoSaveChoices { get; } = [new("0", T("Off")), new("3", T("Every 3 minutes")), new("5", T("Every 5 minutes")), new("10", T("Every 10 minutes")), new("20", T("Every 20 minutes"))];
    public string AutoSave { get; set => Set(ref field, value ?? field); } = "0";
    private int _saveBackups = 5;
    /// <summary>Another number set by hand stays.</summary>
    public bool KeepSaves { get => _saveBackups > 0; set => Set(ref _saveBackups, value ? 5 : 0); }
    public List<Choice> Languages { get; } = [.. Lang.All.Select(l => new Choice(l.Code, l.Name))];
    public string Language { get => Lang.Current; set { if (value != null && value != Lang.Current) { Prefs.Language = value; Lang.Use(value); } } }
    public bool IdleCpu { get; set => Set(ref field, value); } = true;
    public bool IsolateVolume { get; set => Set(ref field, value); } = true;
    public bool CrashDumps { get; set => Set(ref field, value); } = true;
    public bool Log { get; set => Set(ref field, value); }
    public bool Diagnostics { get; set { Set(ref field, value); if (value) Log = true; } }
    public bool LargeAddressAware { get => Prefs.LargeAddressAware; set { Prefs.LargeAddressAware = value; On(); } }
    public bool CheckUpdates { get => Prefs.CheckUpdates; set { Prefs.CheckUpdates = value; On(); } }
    public bool CloseOnPlay { get => Prefs.CloseOnPlay; set { Prefs.CloseOnPlay = value; On(); } }

    // ---------------------------------------------------------------- components
    // Core components keep the original look; enhancements change it and are
    // optional (see the Components tab and the Faithful / Enhanced profiles).
    public bool EnhWidescreen
    {
        get => Size != "classic";
        set { if (value != EnhWidescreen) RebuildSizes(value ? _wide : "classic"); }
    }
    public bool EnhSmooth { get => GameFps > 20; set { GameFps = value ? 60 : 20; MinimapMs = value ? 100 : 333; On(); } }
    public bool EnhFast { get => GameFps > 60; set { GameFps = value ? 165 : 60; On(); } }
    public bool SmoothFog { get; set => Set(ref field, value); }
    public bool HdText { get; set => Set(ref field, value); }
    public bool PlayIntro { get; set => Set(ref field, value); } = true;
    public bool Generating { get; set { Set(ref field, value); On(nameof(NotGenerating)); } }
    public bool NotGenerating => !Generating;

    public void ApplyProfile(string name)
    {
        bool enhanced = name == "enhanced";
        EnhWidescreen = enhanced;
        EnhSmooth = enhanced;
        Filter = "auto";
        HdText = enhanced;
        SmoothFog = enhanced;
        PanelStyle = "stretch";
        Prefs.Profile = name;
        foreach (var n in new[] { nameof(EnhWidescreen), nameof(EnhSmooth), nameof(ProfileText) }) On(n);
    }
    // from the options themselves: they can be changed one by one after choosing a profile
    public string ProfileText => PictureOnly ? T("Picture only (chosen on the Play tab)") : (EnhWidescreen, EnhSmooth, HdText, SmoothFog) switch
    {
        (false, false, false, false) => T("Faithful (original look with compatibility fixes)"),
        (true, true, true, true) => T("Enhanced (widescreen, 60 fps, HD text and smooth fog)"),
        _ => T("Custom"),
    };

    // audio
    public bool AudioEnabled { get; set => Set(ref field, value); } = true;
    public bool Limiter { get; set => Set(ref field, value); } = true;
    public string Resampler { get; set => Set(ref field, value ?? field); } = "sinc";
    public int Volume { get; set => Set(ref field, value); } = 100;
    public int Latency { get; set => Set(ref field, value); } = 20;

    public MainViewModel()
    {
        foreach (var i in GameLocator.FindAll(GameLocator.FromArguments(Environment.GetCommandLineArgs().Skip(1)) ?? Prefs.GameDir, Prefs.KnownDirs)) Installs.Add(i);
        GameDir = Installs.FirstOrDefault()?.Dir;
        if (Sizes.Count == 0) LoadSize(new IniFile(IniPath));       // no game found
    }

    private string IniPath => Path.Combine(GameDir ?? "", Installer.IniName);

    public void Reload()
    {
        RefreshGames(Prefs.LastGame);
        if (GameDir == null) { Status = T("Game not found. Select its folder."); InstallStateText = ""; On(nameof(CanInstall)); On(nameof(CanUninstall)); return; }
        Load(new IniFile(IniPath));
        RefreshInstallState();
    }

    private void Load(IniFile ini)
    {
        Renderer = Pick(Renderers, ini.GetString("Display", "Renderer", "auto"), "auto");
        Mode = Pick(Modes, ini.GetString("Display", "Mode", "borderless"), "borderless");
        ScaleMode = Pick(ScaleModes, ini.GetString("Display", "ScaleMode", "aspect"), "aspect");
        Filter = Pick(Filters, ini.GetString("Display", "Filter", "auto"), "auto");
        // The default until 2.1.0, saved for everyone. Automatic is the same at whole-number sizes.
        if (ini.GetInt("Launcher", "Defaults", 1) < 3 && Filter == "nearest") Filter = "auto";
        VSync = ini.GetBool("Display", "VSync", true);
        MaxFps = ini.GetInt("Display", "MaxFPS", 0);
        LockCursor = ini.GetBool("Display", "LockCursor", true);
        PauseOnFocusLoss = ini.GetBool("Fixes", "PauseOnFocusLoss", true);
        // Off by default until 2.1.0, and saved that way for everyone: on once, then it is the player's choice.
        FastTurns = ini.GetInt("Launcher", "Defaults", 1) < 2 || ini.GetBool("Fixes", "FastTurns", true);
        CustomWidth = ini.GetInt("Display", "GameWidth", 1920);
        CustomHeight = ini.GetInt("Display", "GameHeight", 1080);
        PanelStyle = Pick(PanelStyles, ini.GetString("Widescreen", "PanelStyle", "stretch"), "stretch");
        var zoom = ZoomSettings.Load(ini);
        ZoomOut = PickZoom(ZoomChoices, zoom.Out);
        ZoomIn = PickZoom(ZoomInChoices, zoom.In);
        Units = zoom.Start < 100 ? "detail" : "same";
        var camera = ini.GetString("Zoom", "Camera", "").Trim().ToLowerInvariant();
        if (System.Text.RegularExpressions.Regex.IsMatch(camera, @"^\d{4}x\d{3,4}$") && Cameras.All(c => c.Value != camera)) Cameras.Add(CameraChoice(camera));      // set by hand
        Camera = Pick(Cameras, camera, "");
        CameraForAll = ini.GetBool("Zoom", "CameraForAll", HasCamera);      // up to 2.1.6, the view was always for all
        ZoomSnap = ini.GetBool("Zoom", "SnapAt100", true);
        var mon = ini.GetString("Display", "Monitor", "");
        Monitor = Monitors.Any(m => m.Value == mon) ? mon : "";
        LoadSize(ini);
        GameFps = ini.GetInt("Fixes", "GameFPS", 60);
        MinimapMs = ini.GetInt("Fixes", "MinimapRefreshMs", 100);
        var every = ini.GetString("Fixes", "AutoSaveMinutes", "0");
        if (every != "0" && double.TryParse(every, System.Globalization.CultureInfo.InvariantCulture, out _) && AutoSaveChoices.All(c => c.Value != every))
            AutoSaveChoices.Add(new Choice(every, F($"Every {every} minutes")));      // set by hand
        _saveBackups = Math.Clamp(ini.GetInt("Fixes", "SaveBackups", 5), 0, 50); On(nameof(KeepSaves));
        AutoSave = Pick(AutoSaveChoices, every, "0");
        IdleCpu = ini.GetBool("Fixes", "IdleCPU", true);
        IsolateVolume = ini.GetBool("Fixes", "IsolateVolume", true);
        Resampler = Pick(Resamplers, ini.GetString("Audio", "Resampler", "sinc"), "sinc");
        Volume = ini.GetInt("Audio", "Volume", 100);
        Latency = ini.GetInt("Audio", "LatencyMs", 20);
        Limiter = ini.GetBool("Audio", "Limiter", true);
        AudioEnabled = ini.GetBool("Audio", "Enabled", true);
        Log = ini.GetBool("Debug", "Log", false);
        Diagnostics = ini.GetBool("Debug", "Diagnostics", false);
        HdText = ini.GetBool("Enhancements", "HDText", false);
        SmoothFog = ini.GetBool("Enhancements", "SmoothFog", false);
        PlayIntro = ini.GetBool("Video", "PlayIntro", true);
        foreach (var n in new[] { nameof(EnhWidescreen), nameof(EnhSmooth), nameof(ProfileText) }) On(n);
        CrashDumps = ini.GetBool("Debug", "CrashDumps", true);
    }

    private static string PickZoom(ObservableCollection<Choice> list, int percent)
    {
        var value = percent.ToString();
        if (list.All(c => c.Value != value)) list.Add(new Choice(value, F($"Up to {value}%")));      // set by hand
        return value;
    }

    private static string Pick(IEnumerable<Choice> list, string value, string def) =>
        list.Any(c => string.Equals(c.Value, value, StringComparison.OrdinalIgnoreCase)) ? value.ToLowerInvariant() : def;

    public void RefreshInstallState()
    {
        if (GameDir == null) return;
        InstallStateText = new Installer(GameDir).State() switch
        {
            InstallState.Installed => T("Installed and up to date"),
            InstallState.Outdated => T("Installed. An update will be applied when you click Play."),
            InstallState.Damaged => T("Some of the mod's files were changed or are missing. Click Install / Repair or Play to fix them."),
            _ => T("Not installed. It will be installed when you click Play."),
        };
        On(nameof(CanInstall)); On(nameof(CanUninstall));
    }

    /// <summary>Everything on the tabs back to the defaults. Not saved yet.</summary>
    public void ResetSettings()
    {
        var ini = IniFile.FromText(IniPath, Installer.Payload(Installer.IniName) is { } def ? System.Text.Encoding.UTF8.GetString(def) : "");
        Load(ini);
        RebuildSizes("auto");
        LargeAddressAware = false; CloseOnPlay = false; CheckUpdates = true;
    }

    /// <summary>closing: don't put a settings file into a game the mod isn't installed in (or was just removed from).</summary>
    public void SaveAll(bool closing = false)
    {
        Prefs.GameDir = GameDir;
        Prefs.LastGame = SelectedGame?.Key ?? Prefs.LastGame;
        // for an installation without settings, and for older versions of the launcher
        Prefs.ResolutionMode = Size is "classic" or "custom" ? Size : "auto";
        Prefs.NativeW = Prefs.NativeH = 0;
        Prefs.Scale = Size == Recommended ? 0 : Scale?.Scale ?? 0;
        Prefs.Save();
        if (GameDir == null || closing && !File.Exists(IniPath) && !IsInstalled) return;
        var ini = new IniFile(IniPath);
        if (!File.Exists(IniPath) && Installer.Payload(Installer.IniName) is { } def)
            ini = IniFile.FromText(IniPath, System.Text.Encoding.UTF8.GetString(def));
        ini.Set("Display", "Renderer", Renderer);
        ini.Set("Display", "Mode", Mode);
        ini.Set("Display", "ScaleMode", ScaleMode);
        ini.Set("Display", "Filter", Filter);
        ini.Set("Display", "VSync", VSync);
        ini.Set("Display", "MaxFPS", MaxFps);
        ini.Set("Display", "LockCursor", LockCursor);
        ini.Set("Fixes", "PauseOnFocusLoss", PauseOnFocusLoss);
        ini.Set("Fixes", "FastTurns", FastTurns);
        ini.Set("Launcher", "Defaults", 3);
        ini.Set("Launcher", "Size", Size == Recommended ? "auto" : Size);
        bool widescreen = EnhWidescreen;
        var (w, h) = EffectiveResolution();
        ini.Set("Display", "GameWidth", widescreen ? w : 0);
        ini.Set("Display", "GameHeight", widescreen ? h : 0);
        ini.Set("Fixes", "Widescreen", widescreen);
        ini.Set("Widescreen", "PanelStyle", PanelStyle);
        new ZoomSettings(int.Parse(ZoomOut), int.Parse(ZoomIn), StartZoom()).Save(ini);
        ini.Set("Zoom", "SnapAt100", ZoomSnap);
        ini.Set("Zoom", "Camera", Camera);
        ini.Set("Zoom", "CameraForAll", CameraForAll);
        if (!IsMod) ini.Set("General", "Use", PictureOnly ? "picture" : "everything");      // a mod has its own file, see CopySettingsTo
        ini.Set("Display", "Monitor", Monitor);
        ini.Set("Fixes", "GameFPS", GameFps);
        ini.Set("Fixes", "AutoSaveMinutes", AutoSave);
        ini.Set("Fixes", "SaveBackups", _saveBackups);
        ini.Set("Fixes", "MinimapRefreshMs", MinimapMs);
        ini.Set("Fixes", "IdleCPU", IdleCpu);
        ini.Set("Fixes", "IsolateVolume", IsolateVolume);
        ini.Set("Audio", "Enabled", AudioEnabled);
        ini.Set("Audio", "Resampler", Resampler);
        ini.Set("Audio", "Volume", Volume);
        ini.Set("Audio", "LatencyMs", Latency);
        ini.Set("Audio", "Limiter", Limiter);
        ini.Set("Debug", "Log", Log || Diagnostics);
        ini.Set("Debug", "Diagnostics", Diagnostics);
        ini.Set("Enhancements", "HDText", HdText);
        ini.Set("Enhancements", "SmoothFog", SmoothFog);
        ini.Set("Video", "PlayIntro", PlayIntro);
        ini.Set("Debug", "CrashDumps", CrashDumps);
        ini.Save();
        LauncherLog.Write($"settings saved: {Renderer} {Mode} {ScaleMode} {Filter} vsync {VSync}, {w}x{h} size {Size} units {Units}, {GameFps} fps, HD text {HdText}, smooth fog {SmoothFog}, zoom {ZoomOut}-{ZoomIn}, camera {(NoCamera ? "free" : CameraForAll ? Camera + " for all" : Camera)}, picture only {PictureOnly}, " +
                          $"audio {AudioEnabled}, intro {PlayIntro}, log {Log || Diagnostics}, 4 GB {LargeAddressAware}");
    }
}

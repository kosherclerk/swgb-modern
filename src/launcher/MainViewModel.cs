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
    public string? Language { get; set; }                   // null = that of Windows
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
        if (n is nameof(ResolutionMode)) On(nameof(EnhWidescreen));
        if (n is nameof(GameFps)) { On(nameof(EnhSmooth)); On(nameof(EnhFast)); }
        if (n is nameof(ResolutionMode) or nameof(GameFps) or nameof(HdText) or nameof(SmoothFog)) On(nameof(ProfileText));
        if (n is nameof(ResolutionMode) or nameof(SelectedScale) or nameof(CustomWidth) or nameof(CustomHeight)) On(nameof(ResolutionSummary));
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
        new("aspect", T("Fit, keep aspect ratio")), new("integer", T("Whole-number scales only (pixel-perfect)")), new("stretch", T("Stretch to fill")),
    ];
    public List<Choice> Filters { get; } =
    [
        new("nearest", T("Nearest (pixel-perfect)")), new("sharp", T("Sharp (for fractional scales)")), new("bilinear", T("Bilinear (soft)")),
        new("bicubic", T("Bicubic (smooth, experimental)")), new("lanczos", T("Lanczos (smooth and crisp, experimental)")),
    ];
    public List<Choice> ResolutionModes { get; } =
    [
        new("auto", T("Widescreen (recommended)")), new("custom", T("Widescreen, custom resolution")), new("classic", T("Original 4:3 resolutions")),
    ];
    public ObservableCollection<Choice> NativeModes { get; } = [];
    private void RebuildNativeModes()
    {
        List<Choice> now = [.. SystemInfo.MonitorModes().Select(m => new Choice($"{m.W}x{m.H}", $"{m.W} x {m.H}")), new("custom", "Other...")];
        // Only what is different, in the same order: emptied, the list would lose its choice, and
        // not get it back when the next monitor has the same size.
        for (int i = NativeModes.Count - 1; i >= 0; i--) if (!now.Contains(NativeModes[i])) NativeModes.RemoveAt(i);
        for (int i = 0; i < now.Count; i++) if (i >= NativeModes.Count || NativeModes[i] != now[i]) NativeModes.Insert(i, now[i]);
    }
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
            SystemInfo.TargetDevice = string.IsNullOrEmpty(_monitor) ? null : _monitor;
            RebuildNativeModes();
            var (mw, mh, _) = SystemInfo.PrimaryMonitor();
            NativeRes = $"{mw}x{mh}";
            RebuildScales();
            On(nameof(ResolutionSummary));
        }
    }
    public ObservableCollection<Choice> ZoomInChoices { get; } = [new("100", T("100% (no zoom in)")), new("125", T("Up to 125%")), new("150", T("Up to 150%")), new("200", T("Up to 200%"))];
    public string ZoomIn { get; set { if (Set(ref field, value ?? field)) On(nameof(ZoomEnabled)); } } = "100";
    /// <summary>Multiplayer: everybody sees as much of the map as a player with this screen (src/ddraw/camera.cpp).</summary>
    public ObservableCollection<Choice> Cameras { get; } = [new("", T("Off: each player's own")), new("1024x768", F($"As with {"1024x768"}")), new("1280x1024", F($"As with {"1280x1024"}")),
        new("1366x768", F($"As with {"1366x768"}")), new("1600x900", F($"As with {"1600x900"}")), new("1920x1080", F($"As with {"1920x1080"}")), new("2560x1440", F($"As with {"2560x1440"}"))];
    public string Camera { get; set => Set(ref field, value ?? field); } = "";
    public bool ZoomSnap { get; set => Set(ref field, value); } = true;
    // The interface is as large as the scale says, the battlefield is drawn at the
    // monitor's own resolution: the mod's zoom, starting zoomed out by the scale.
    public bool NativeMap { get; set => Set(ref field, value); }
    private int StartZoom()
    {
        var (nw, _) = Native(); var (w, _) = EffectiveResolution();
        return NativeMap && IsScaledResolution && w < nw ? Math.Max(40, (int)Math.Round(100.0 * w / nw)) : 100;
    }
    // zoom is on when it can go either way from 100%
    public bool ZoomEnabled => ZoomOut != "100" || ZoomIn != "100";
    public ObservableCollection<SystemInfo.ScaleOption> ScaleChoices { get; } = [];
    public List<Choice> PanelStyles { get; } = [new("stretch", T("Wide info panel")), new("center", T("Original size, centered"))];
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
    public GameExecutable? SelectedGame { get; set { if (Set(ref field, value)) { On(nameof(IsExpandingFronts)); On(nameof(PictureOnly)); On(nameof(UseEverything)); On(nameof(ProfileText)); On(nameof(IsMod)); On(nameof(CanUse4Gb)); if (value?.Mod is { } m) _modProgram = m.Runs; On(nameof(ModProgram)); _ = ShowRulesCode(); } } }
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
            On(); On(nameof(UseEverything)); On(nameof(ProfileText));
        }
    }
    public bool UseEverything { get => !PictureOnly; set => PictureOnly = !value; }
    /// <summary>Where the selected version runs: the game's folder or the mod's own copy.</summary>
    /// <summary>The launcher's log goes to the game's logs folder, but not into a game without the mod.</summary>
    public void LogHere() { if (GameDir != null && Directory.Exists(Path.Combine(GameDir, "SWGBModern"))) LauncherLog.MoveTo(LogFolder.Of(GameDir)); }

    /// <summary>For a bug report: what is chosen and what the settings file doesn't say.</summary>
    public string Facts()
    {
        var (w, h) = EffectiveResolution();
        var s = $"game: {SelectedGame?.Name}, {SelectedGame?.ExePath}\r\ninstallations: {string.Join("; ", Installs)}\r\nstate: {(IsInstalled ? "installed" : "not installed")}, 4 GB {LargeAddressAware}\r\n" +
                $"game size: {w}x{h} ({ResolutionMode}), monitors: {string.Join("; ", SystemInfo.Monitors().Select(m => $"{m.W}x{m.H} at {m.Hz} Hz{(m.Primary ? " (primary)" : "")}"))}\r\nlanguage: {Lang.Current}, system {System.Globalization.CultureInfo.InstalledUICulture.Name}";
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
    public string DirectPlayText => ShowMultiplayerNeeds ? T("Wine's own version. Single player works, but multiplayer needs Microsoft's.")
        : SystemInfo.DirectPlayInstalled() ? T("Installed") : T("Not installed (the game may not start without it)");
    /// <summary>On Linux without Microsoft's DirectPlay.</summary>
    public bool ShowMultiplayerNeeds => !OperatingSystem.IsWindows() && LinuxSetup.NeedsDirectPlay;
    // Linux; not when Steam's Proton runs the game
    public static bool OnLinux => !OperatingSystem.IsWindows() && Steam.Command == null;
    public static bool CanResetWine => string.IsNullOrEmpty(Environment.GetEnvironmentVariable("WINEPREFIX"));     // the player's own folder is left alone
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
    public string Filter { get; set => Set(ref field, value ?? field); } = "nearest";
    public bool VSync { get; set => Set(ref field, value); } = true;
    public bool PauseOnFocusLoss { get; set => Set(ref field, value); } = true;
    public bool FastTurns { get; set => Set(ref field, value); }
    public bool LockCursor { get; set => Set(ref field, value); } = true;
    public int MaxFps { get; set => Set(ref field, value); }
    public string ResolutionMode { get; set { Set(ref field, value ?? field); On(nameof(IsCustomResolution)); On(nameof(IsScaledResolution)); } } = "auto";
    public bool IsCustomResolution => ResolutionMode == "custom";
    public bool IsScaledResolution => ResolutionMode == "auto";
    public string NativeRes { get; set { if (Set(ref field, value ?? field)) { On(nameof(IsCustomNative)); RebuildScales(); } } } = "";
    public bool IsCustomNative => NativeRes == "custom";
    private int _nativeW = 3840, _nativeH = 2160;
    public int NativeW { get => _nativeW; set { if (Set(ref _nativeW, value)) RebuildScales(); } }
    public int NativeH { get => _nativeH; set { if (Set(ref _nativeH, value)) RebuildScales(); } }
    private SystemInfo.ScaleOption? _scale;
    public SystemInfo.ScaleOption? SelectedScale { get => _scale; set { Set(ref _scale, value); On(nameof(ResolutionSummary)); } }

    private (int W, int H) Native()
    {
        if (NativeRes != "custom" && NativeRes.Split('x') is [var a, var b] && int.TryParse(a, out var w) && int.TryParse(b, out var h)) return (w, h);
        return (Math.Max(1280, NativeW), Math.Max(720, NativeH));
    }

    private void RebuildScales()
    {
        double want = SelectedScale?.Scale ?? Prefs.Scale;
        var (w, h) = Native();
        ScaleChoices.Clear();
        foreach (var o in SystemInfo.ScaleOptions(w, h)) ScaleChoices.Add(o);
        SelectedScale = ScaleChoices.FirstOrDefault(o => o.Scale == want) ?? ScaleChoices.FirstOrDefault(o => o.ClosestToOriginal) ?? ScaleChoices.FirstOrDefault();
    }
    public int CustomWidth { get; set => Set(ref field, value); } = 1920;
    public int CustomHeight { get; set => Set(ref field, value); } = 1080;
    public string PanelStyle { get; set => Set(ref field, value ?? field); } = "stretch";
    public ObservableCollection<Choice> ZoomChoices { get; } = [new("100", T("100% (no zoom out)")), new("85", T("Up to 85%")), new("70", T("Up to 70%")), new("60", T("Up to 60% (uses the most CPU)"))];
    public string ZoomOut { get; set { if (Set(ref field, value ?? field)) On(nameof(ZoomEnabled)); } } = "100";

    public (int W, int H) EffectiveResolution()
    {
        if (ResolutionMode == "custom") return (Math.Max(1280, CustomWidth), Math.Max(720, CustomHeight));
        if (SelectedScale is { } o) return (o.W, o.H);
        var r = SystemInfo.ResolutionForScale(0);
        return (r.W, r.H);
    }

    public string ResolutionSummary
    {
        get
        {
            var (mw, mh, _) = SystemInfo.PrimaryMonitor();
            if (ResolutionMode == "classic") return F($"The game runs at its original resolutions (up to 1280x1024), scaled to your {mw}x{mh} screen.");
            var (w, h) = EffectiveResolution();
            string scale = mw % w == 0 && mh % h == 0 && mw / w == mh / h ? F($"scaled exactly {mw / w}x") : T("scaled by a fractional amount (use the Sharp filter)");
            return F($"The game runs at {w}x{h}, {scale} to your {mw}x{mh} screen. A lower game resolution makes the interface larger.");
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
        get => ResolutionMode != "classic";
        set { ResolutionMode = value ? (ResolutionMode == "classic" ? "auto" : ResolutionMode) : "classic"; On(); }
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
        Filter = "nearest";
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
        RebuildNativeModes();
        ResolutionMode = Prefs.ResolutionMode;
        var (cw, ch, _) = SystemInfo.PrimaryMonitor();
        if (Prefs.NativeW > 0 && Prefs.NativeH > 0)
        {
            var key = $"{Prefs.NativeW}x{Prefs.NativeH}";
            if (NativeModes.Any(m => m.Value == key)) NativeRes = key;
            else { _nativeW = Prefs.NativeW; _nativeH = Prefs.NativeH; NativeRes = "custom"; }
        }
        else NativeRes = $"{cw}x{ch}";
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
        Filter = Pick(Filters, ini.GetString("Display", "Filter", "nearest"), "nearest");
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
        NativeMap = zoom.Start < 100;
        var camera = ini.GetString("Zoom", "Camera", "").Trim().ToLowerInvariant();
        if (System.Text.RegularExpressions.Regex.IsMatch(camera, @"^\d{4}x\d{3,4}$") && Cameras.All(c => c.Value != camera)) Cameras.Add(new Choice(camera, F($"As with {camera}")));      // set by hand
        Camera = Pick(Cameras, camera, "");
        ZoomSnap = ini.GetBool("Zoom", "SnapAt100", true);
        var mon = ini.GetString("Display", "Monitor", "");
        Monitor = Monitors.Any(m => m.Value == mon) ? mon : "";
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
        ResolutionMode = "auto";
        Prefs.Scale = 0; SelectedScale = null;
        var (w, h, _) = SystemInfo.PrimaryMonitor();
        NativeRes = $"{w}x{h}";
        RebuildScales();
        LargeAddressAware = false; CloseOnPlay = false; CheckUpdates = true;
    }

    /// <summary>closing: don't put a settings file into a game the mod isn't installed in (or was just removed from).</summary>
    public void SaveAll(bool closing = false)
    {
        Prefs.GameDir = GameDir;
        Prefs.LastGame = SelectedGame?.Key ?? Prefs.LastGame;
        Prefs.ResolutionMode = ResolutionMode;
        var (nw, nh) = Native();
        Prefs.NativeW = nw; Prefs.NativeH = nh;
        Prefs.Scale = SelectedScale?.Scale ?? 0;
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
        ini.Set("Launcher", "Defaults", 2);
        bool widescreen = ResolutionMode != "classic";
        var (w, h) = EffectiveResolution();
        ini.Set("Display", "GameWidth", widescreen ? w : 0);
        ini.Set("Display", "GameHeight", widescreen ? h : 0);
        ini.Set("Fixes", "Widescreen", widescreen);
        ini.Set("Widescreen", "PanelStyle", PanelStyle);
        new ZoomSettings(int.Parse(ZoomOut), int.Parse(ZoomIn), StartZoom()).Save(ini);
        ini.Set("Zoom", "SnapAt100", ZoomSnap);
        ini.Set("Zoom", "Camera", Camera);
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
        LauncherLog.Write($"settings saved: {Renderer} {Mode} {ScaleMode} {Filter} vsync {VSync}, {w}x{h} {ResolutionMode} on {nw}x{nh}, {GameFps} fps, HD text {HdText}, smooth fog {SmoothFog}, zoom {ZoomOut}-{ZoomIn}, camera {(Camera == "" ? "free" : Camera)}, picture only {PictureOnly}, " +
                          $"audio {AudioEnabled}, intro {PlayIntro}, log {Log || Diagnostics}, 4 GB {LargeAddressAware}");
    }
}

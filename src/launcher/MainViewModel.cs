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
    public string LastGame { get; set; } = "CloneCampaigns";
    public bool LargeAddressAware { get; set; }
    public bool SkipIntro { get; set; } = true;
    public bool CheckUpdates { get; set; } = true;
    public bool CloseOnPlay { get; set; }
    public string ResolutionMode { get; set; } = "auto";   // auto | classic | custom
    public int NativeW { get; set; }                        // 0 = detect
    public int NativeH { get; set; }
    public string? ModsFolder { get; set; }                 // null = ModLibrary.DefaultFolder
    public double Scale { get; set; }                       // 0 = closest to original
    public Dictionary<string, int?>? EfBefore { get; set; } // Expanding Fronts' own settings before a preset changed them
    public string? Profile { get; set; }                    // faithful | enhanced | custom (null = first run)

    private static string PathOf => System.IO.Path.Combine(
        Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData), "SWGBModern", "launcher.json");

    public static LauncherPrefs Load()
    {
        try { if (File.Exists(PathOf)) return JsonSerializer.Deserialize<LauncherPrefs>(File.ReadAllText(PathOf)) ?? new(); }
        catch { }
        return new();
    }

    public void Save()
    {
        Directory.CreateDirectory(System.IO.Path.GetDirectoryName(PathOf)!);
        File.WriteAllText(PathOf, JsonSerializer.Serialize(this, new JsonSerializerOptions { WriteIndented = true }));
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
        if (n is nameof(ResolutionMode) or nameof(SelectedScale) or nameof(CustomWidth) or nameof(CustomHeight)) On(nameof(ResolutionSummary));
        return true;
    }

    public LauncherPrefs Prefs { get; } = LauncherPrefs.Load();

    // ---------------------------------------------------------------- choices
    public List<Choice> Renderers { get; } = new()
    {
        new("auto", "Automatic (recommended)"), new("d3d11", "Direct3D 11"),
        new("d3d12", "Direct3D 12 (experimental: high CPU use in menus with some AMD drivers)"),
        new("d3d10", "Direct3D 10.1"), new("vulkan", "Vulkan (experimental: high CPU use in menus with some AMD drivers)"),
        new("opengl", "OpenGL 3.3"), new("software", "Software (CPU) - slow at 4K"),
    };
    public List<Choice> Modes { get; } = new() { new("borderless", "Borderless fullscreen"), new("windowed", "Windowed") };
    public List<Choice> ScaleModes { get; } = new()
    {
        new("aspect", "Fit, keep aspect ratio"), new("integer", "Integer only (pixel-perfect)"), new("stretch", "Stretch to fill"),
    };
    public List<Choice> Filters { get; } = new()
    {
        new("nearest", "Nearest (lossless pixels)"), new("sharp", "Sharp bilinear"), new("bilinear", "Bilinear (soft)"),
        new("bicubic", "Bicubic (smooth) - experimental"), new("lanczos", "Lanczos (smooth, crisper) - experimental"),
        new("fsr", "AMD FSR 1 (smooth edges, sharpened) - experimental"), new("xbrfsr", "xBR + FSR (redrawn edges) - experimental"),
    };
    public List<Choice> ResolutionModes { get; } = new()
    {
        new("auto", "Widescreen: native resolution + scale"), new("custom", "Widescreen: custom size"), new("classic", "Original 4:3 modes (as the game shipped)"),
    };
    public ObservableCollection<Choice> NativeModes { get; } = new();
    private void RebuildNativeModes()
    {
        NativeModes.Clear();
        foreach (var m in SystemInfo.MonitorModes()) NativeModes.Add(new Choice($"{m.W}x{m.H}", $"{m.W} x {m.H}"));
        NativeModes.Add(new Choice("custom", "Other..."));
    }
    public List<Choice> Monitors { get; } = SystemInfo.Monitors()
        .Select(m => new Choice(m.Primary ? "" : m.Device, $"{(m.Primary ? "Primary - " : "")}Monitor {m.Number}: {m.W} x {m.H} @ {m.Hz} Hz")).ToList();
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
    public List<Choice> ZoomInChoices { get; } = new() { new("100", "100% (no zoom in)"), new("125", "Up to 125%"), new("150", "Up to 150%"), new("200", "Up to 200%") };
    private string _zoomIn = "100";
    public string ZoomIn { get => _zoomIn; set { if (Set(ref _zoomIn, value)) On(nameof(ZoomEnabled)); } }
    private bool _zoomSnap = true;
    public bool ZoomSnap { get => _zoomSnap; set => Set(ref _zoomSnap, value); }
    // zoom is on when it can go either way from 100%
    public bool ZoomEnabled => ZoomOut != "100" || ZoomIn != "100";
    public ObservableCollection<SystemInfo.ScaleOption> ScaleChoices { get; } = new();
    public List<Choice> PanelStyles { get; } = new() { new("stretch", "Stretched (wide info panel)"), new("center", "Centred original panel") };
    public List<Choice> Resamplers { get; } = new() { new("sinc", "Windowed sinc (best)"), new("cubic", "Cubic"), new("linear", "Linear (classic)") };
    public ObservableCollection<GameExecutable> Games { get; } = new();

    // ---------------------------------------------------------------- state
    private string? _gameDir;
    public string? GameDir { get => _gameDir; set { if (Set(ref _gameDir, value)) Reload(); } }
    private GameExecutable? _selectedGame;
    public GameExecutable? SelectedGame { get => _selectedGame; set { if (Set(ref _selectedGame, value)) { On(nameof(IsExpandingFronts)); On(nameof(IsMod)); if (value?.Mod is { } m) _modProgram = m.Runs; On(nameof(ModProgram)); _ = ShowRulesCode(); } } }
    public bool IsMod => SelectedGame?.Mod != null;
    /// <summary>Where the selected version runs: the game's folder or the mod's own copy.</summary>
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
            if (GameLocator.Executables(m.Dir).All(g => g.Variant != value)) { Status = $"{m.Name} has no {GameExecutable.VariantName(value)} program."; On(); return; }
            ModLibrary.SetProgram(m, value);
            RefreshGames("mod:" + m.Name);
        }
    }
    private string _rulesCode = "";
    public string RulesCode { get => _rulesCode; set => Set(ref _rulesCode, value); }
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
    private bool _modBusy;
    public bool ModBusy { get => _modBusy; set { Set(ref _modBusy, value); On(nameof(ModIdle)); } }
    public bool ModIdle => !ModBusy;
    private double _modProgress;
    public double ModProgress { get => _modProgress; set => Set(ref _modProgress, value); }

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
        if (GameDir != null && File.Exists(IniPath)) File.Copy(IniPath, Path.Combine(dir, Installer.IniName), true);
    }
    public bool IsExpandingFronts => SelectedGame?.Variant == GameVariant.ExpandingFronts;
    private string _status = "";
    public string Status { get => _status; set => Set(ref _status, value); }
    private string _installState = "";
    public string InstallStateText { get => _installState; set => Set(ref _installState, value); }
    public string Version => "v" + Installer.Version;
    public string DirectPlayText => SystemInfo.DirectPlayInstalled() ? "Installed" : "Not installed (needed for LAN/IP multiplayer only)";
    public bool DirectPlayMissing => !SystemInfo.DirectPlayInstalled();

    // display
    private string _renderer = "auto", _mode = "borderless", _scaleMode = "aspect", _filter = "nearest";
    public string Renderer { get => _renderer; set => Set(ref _renderer, value); }
    public string Mode { get => _mode; set => Set(ref _mode, value); }
    public string ScaleMode { get => _scaleMode; set => Set(ref _scaleMode, value); }
    public string Filter { get => _filter; set { Set(ref _filter, value); On(nameof(IsFsr)); } }
    public bool IsFsr => Filter == "fsr";
    private int _sharpness = 50;
    public int Sharpness { get => _sharpness; set => Set(ref _sharpness, Math.Clamp(value, 0, 100)); }
    private bool _vsync = true, _lockCursor = true;
    public bool VSync { get => _vsync; set => Set(ref _vsync, value); }
    private bool _pauseOnFocusLoss = true;
    public bool PauseOnFocusLoss { get => _pauseOnFocusLoss; set => Set(ref _pauseOnFocusLoss, value); }
    public bool LockCursor { get => _lockCursor; set => Set(ref _lockCursor, value); }
    private int _maxFps;
    public int MaxFps { get => _maxFps; set => Set(ref _maxFps, value); }
    private string _resolutionMode = "auto";
    public string ResolutionMode { get => _resolutionMode; set { Set(ref _resolutionMode, value); On(nameof(IsCustomResolution)); On(nameof(IsScaledResolution)); } }
    public bool IsCustomResolution => ResolutionMode == "custom";
    public bool IsScaledResolution => ResolutionMode == "auto";
    private string _nativeRes = "";
    public string NativeRes { get => _nativeRes; set { if (Set(ref _nativeRes, value)) { On(nameof(IsCustomNative)); RebuildScales(); } } }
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
    private int _customWidth = 1920, _customHeight = 1080;
    public int CustomWidth { get => _customWidth; set => Set(ref _customWidth, value); }
    public int CustomHeight { get => _customHeight; set => Set(ref _customHeight, value); }
    private string _panelStyle = "stretch";
    public string PanelStyle { get => _panelStyle; set => Set(ref _panelStyle, value); }
    public List<Choice> ZoomChoices { get; } = new() { new("100", "100% (no zoom out)"), new("85", "Up to 85% (zoom out a little)"), new("70", "Up to 70%"), new("60", "Up to 60% (most map, most CPU)") };
    private string _zoomOut = "100";
    public string ZoomOut { get => _zoomOut; set { if (Set(ref _zoomOut, value)) On(nameof(ZoomEnabled)); } }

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
            var (mw, mh, hz) = SystemInfo.PrimaryMonitor();
            if (ResolutionMode == "classic") return $"Menus and game use the original 800x600 / 1024x768 / 1280x1024 modes, scaled to your {mw}x{mh} screen.";
            var (w, h) = EffectiveResolution();
            string scale = mw % w == 0 && mh % h == 0 && mw / w == mh / h ? $"exact {mw / w}x pixel scaling" : "non-integer scaling (use the Sharp filter)";
            return $"In-game {w}x{h}, shown on your {mw}x{mh} @ {hz} Hz desktop with {scale}. The interface is drawn at a fixed pixel size, " +
                   "so a lower in-game resolution means a larger interface. Menus are 800x600 (scaled).";
        }
    }

    // fixes
    private int _gameFps = 60, _minimapMs = 100;
    public int GameFps { get => _gameFps; set => Set(ref _gameFps, value); }
    public int MinimapMs { get => _minimapMs; set => Set(ref _minimapMs, value); }
    private bool _idleCpu = true, _isolateVolume = true, _crashDumps = true, _log;
    public bool IdleCpu { get => _idleCpu; set => Set(ref _idleCpu, value); }
    public bool IsolateVolume { get => _isolateVolume; set => Set(ref _isolateVolume, value); }
    public bool CrashDumps { get => _crashDumps; set => Set(ref _crashDumps, value); }
    public bool Log { get => _log; set => Set(ref _log, value); }
    private bool _diagnostics;
    public bool Diagnostics { get => _diagnostics; set { Set(ref _diagnostics, value); if (value) Log = true; } }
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
    public bool EnhFilter { get => Filter != "nearest"; set { Filter = value ? "sharp" : "nearest"; On(); } }
    private bool _hdText, _altText, _playIntro = true, _smoothFog;
    public bool SmoothFog { get => _smoothFog; set => Set(ref _smoothFog, value); }
    // One or the other; neither is the game's own letters.
    public bool HdText { get => _hdText; set { Set(ref _hdText, value); if (value) AltText = false; } }
    public bool AltText { get => _altText; set { Set(ref _altText, value); if (value) HdText = false; } }
    public bool PlayIntro { get => _playIntro; set => Set(ref _playIntro, value); }
    private bool _generating;
    public bool Generating { get => _generating; set { Set(ref _generating, value); On(nameof(NotGenerating)); } }
    public bool NotGenerating => !Generating;

    public void ApplyProfile(string name)
    {
        bool enhanced = name == "enhanced";
        EnhWidescreen = enhanced;
        EnhSmooth = enhanced;
        Filter = enhanced ? "sharp" : "nearest";
        AltText = false;
        HdText = enhanced;
        SmoothFog = enhanced;
        PanelStyle = "stretch";
        Prefs.Profile = name;
        foreach (var n in new[] { nameof(EnhWidescreen), nameof(EnhSmooth), nameof(EnhFilter), nameof(ProfileText) }) On(n);
    }
    public string ProfileText => Prefs.Profile switch
    {
        "faithful" => "Faithful: original look, only compatibility fixes",
        "enhanced" => "Enhanced: widescreen, smooth rendering, Sharp filter",
        _ => "Custom",
    };

    // audio
    private bool _audioEnabled = true, _limiter = true;
    public bool AudioEnabled { get => _audioEnabled; set => Set(ref _audioEnabled, value); }
    public bool Limiter { get => _limiter; set => Set(ref _limiter, value); }
    private string _resampler = "sinc";
    public string Resampler { get => _resampler; set => Set(ref _resampler, value); }
    private int _volume = 100, _latency = 20;
    public int Volume { get => _volume; set => Set(ref _volume, value); }
    public int Latency { get => _latency; set => Set(ref _latency, value); }

    public MainViewModel()
    {
        GameDir = GameLocator.Find(Prefs.GameDir);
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
        if (GameDir == null) { Status = "Game not found - choose its folder."; InstallStateText = ""; return; }
        var ini = new IniFile(IniPath);
        Renderer = Pick(Renderers, ini.GetString("Display", "Renderer", "auto"), "auto");
        Mode = Pick(Modes, ini.GetString("Display", "Mode", "borderless"), "borderless");
        ScaleMode = Pick(ScaleModes, ini.GetString("Display", "ScaleMode", "aspect"), "aspect");
        Sharpness = ini.GetInt("Display", "Sharpness", 50);
        Filter = Pick(Filters, ini.GetString("Display", "Filter", "nearest"), "nearest");
        VSync = ini.GetBool("Display", "VSync", true);
        MaxFps = ini.GetInt("Display", "MaxFPS", 0);
        LockCursor = ini.GetBool("Display", "LockCursor", true);
        PauseOnFocusLoss = ini.GetBool("Fixes", "PauseOnFocusLoss", true);
        CustomWidth = ini.GetInt("Display", "GameWidth", 1920);
        CustomHeight = ini.GetInt("Display", "GameHeight", 1080);
        PanelStyle = Pick(PanelStyles, ini.GetString("Widescreen", "PanelStyle", "stretch"), "stretch");
        bool zoomOn = ini.GetBool("Zoom", "Enabled", false);
        ZoomOut = zoomOn ? Pick(ZoomChoices, ini.GetString("Zoom", "MaxOut", "70"), "100") : "100";
        ZoomIn = zoomOn ? Pick(ZoomInChoices, ini.GetString("Zoom", "MaxIn", "125"), "100") : "100";
        ZoomSnap = ini.GetBool("Zoom", "SnapAt100", true);
        var mon = ini.GetString("Display", "Monitor", "");
        Monitor = Monitors.Any(m => m.Value == mon) ? mon : "";
        GameFps = ini.GetInt("Fixes", "GameFPS", 60);
        MinimapMs = ini.GetInt("Fixes", "MinimapRefreshMs", 100);
        IdleCpu = ini.GetBool("Fixes", "IdleCPU", true);
        IsolateVolume = ini.GetBool("Fixes", "IsolateVolume", true);
        Resampler = Pick(Resamplers, ini.GetString("Audio", "Resampler", "sinc"), "sinc");
        Volume = ini.GetInt("Audio", "Volume", 100);
        Latency = ini.GetInt("Audio", "LatencyMs", 20);
        Limiter = ini.GetBool("Audio", "Limiter", true);
        AudioEnabled = ini.GetBool("Audio", "Enabled", true);
        Log = ini.GetBool("Debug", "Log", false);
        Diagnostics = ini.GetBool("Debug", "Diagnostics", false);
        AltText = ini.GetBool("Enhancements", "AltText", false);
        HdText = ini.GetBool("Enhancements", "HDText", false);   // goes first, as in the game
        SmoothFog = ini.GetBool("Enhancements", "SmoothFog", false);
        PlayIntro = ini.GetBool("Video", "PlayIntro", true);
        foreach (var n in new[] { nameof(EnhWidescreen), nameof(EnhSmooth), nameof(EnhFilter), nameof(ProfileText) }) On(n);
        CrashDumps = ini.GetBool("Debug", "CrashDumps", true);
        RefreshInstallState();
    }

    private static string Pick(List<Choice> list, string value, string def) =>
        list.Any(c => string.Equals(c.Value, value, StringComparison.OrdinalIgnoreCase)) ? value.ToLowerInvariant() : def;

    public void RefreshInstallState()
    {
        if (GameDir == null) return;
        InstallStateText = new Installer(GameDir).State() switch
        {
            InstallState.Installed => "Installed and up to date",
            InstallState.Outdated => "Installed (an update from this launcher will be applied)",
            InstallState.Damaged => "Installed files were changed - Repair recommended",
            _ => "Not installed yet - installs automatically on Play",
        };
    }

    public void SaveAll()
    {
        Prefs.GameDir = GameDir;
        Prefs.LastGame = SelectedGame?.Key ?? Prefs.LastGame;
        Prefs.ResolutionMode = ResolutionMode;
        var (nw, nh) = Native();
        Prefs.NativeW = nw; Prefs.NativeH = nh;
        Prefs.Scale = SelectedScale?.Scale ?? 0;
        Prefs.Save();
        if (GameDir == null) return;
        var ini = new IniFile(IniPath);
        if (!File.Exists(IniPath) && Installer.Payload(Installer.IniName) is { } def)
            ini = IniFile.FromText(IniPath, System.Text.Encoding.UTF8.GetString(def));
        ini.Set("Display", "Renderer", Renderer);
        ini.Set("Display", "Mode", Mode);
        ini.Set("Display", "ScaleMode", ScaleMode);
        ini.Set("Display", "Filter", Filter);
        ini.Set("Display", "Sharpness", Sharpness);
        ini.Set("Display", "VSync", VSync);
        ini.Set("Display", "MaxFPS", MaxFps);
        ini.Set("Display", "LockCursor", LockCursor);
        ini.Set("Fixes", "PauseOnFocusLoss", PauseOnFocusLoss);
        bool widescreen = ResolutionMode != "classic";
        var (w, h) = EffectiveResolution();
        ini.Set("Display", "GameWidth", widescreen ? w : 0);
        ini.Set("Display", "GameHeight", widescreen ? h : 0);
        ini.Set("Fixes", "Widescreen", widescreen);
        ini.Set("Widescreen", "PanelStyle", PanelStyle);
        ini.Set("Zoom", "Enabled", ZoomEnabled);
        ini.Set("Zoom", "MaxOut", ZoomOut);
        ini.Set("Zoom", "MaxIn", ZoomIn);
        ini.Set("Zoom", "SnapAt100", ZoomSnap);
        ini.Set("Display", "Monitor", Monitor);
        ini.Set("Fixes", "GameFPS", GameFps);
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
        ini.Set("Enhancements", "AltText", AltText);
        ini.Set("Enhancements", "SmoothFog", SmoothFog);
        ini.Set("Video", "PlayIntro", PlayIntro);
        ini.Set("Debug", "CrashDumps", CrashDumps);
        ini.Save();
    }
}

// Draws the launcher's window and dialogs without a screen, for Windows and Linux: saves a picture
// of each, checks that every list shows a choice, that no binding fails and that saving changes nothing.
// usage: window <folder for pictures> [<game folder> or -] [<language> ...]
// Without a game folder it makes one up. The settings are in a folder of its own.
using System.Globalization;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Headless;
using Avalonia.Input;
using Avalonia.Logging;
using System.Runtime.InteropServices;
using Avalonia.Media;
using Avalonia.Media.Imaging;
using Avalonia.Threading;
using Avalonia.VisualTree;
using SWGBModern;
using SWGBModern.Core;

public static class WindowTest
{
    private static int _bad;
    private static string _to = "";
    private static void Check(string what, bool ok) { Console.WriteLine((ok ? "ok    " : "WRONG ") + what); if (!ok) _bad++; }

    private sealed class Errors : ILogSink
    {
        public readonly List<string> All = [];
        public bool IsEnabled(LogEventLevel level, string area) => level >= LogEventLevel.Warning && area is LogArea.Binding or LogArea.Property or LogArea.Layout;
        public void Log(LogEventLevel level, string area, object? source, string text) => Log(level, area, source, text, []);
        public void Log(LogEventLevel level, string area, object? source, string text, params object?[] values) => All.Add($"{area}: {text} | {string.Join(" | ", values)} | {source}");
    }

    private static void Settle() { for (int i = 0; i < 5; i++) { Dispatcher.UIThread.RunJobs(); AvaloniaHeadlessPlatform.ForceRenderTimerTick(); } }

    private static void Picture(Window w, string name)
    {
        Settle();
        using var frame = w.CaptureRenderedFrame() ?? throw new InvalidOperationException("nothing was drawn: " + name);
        frame.Save(Path.Combine(_to, name + ".png"), PngBitmapEncoderOptions.Default);
    }

    private static void Dialog(Window owner, Window w, string name)
    {
        var closed = w.ShowDialog(owner);
        Picture(w, name); FitBoth(w, w, name);
        w.KeyPress(Key.Escape, RawInputModifiers.None, PhysicalKey.Escape, null); Settle();
        Check($"{name}: Esc closes it", closed.IsCompleted);
        if (!closed.IsCompleted) w.Close();
    }

    [STAThread]
    public static int Main(string[] args)
    {
        if (args[0] == "distro") return DistroTest.Run(args[1..]);
        _to = Path.GetFullPath(args[0]); Directory.CreateDirectory(_to);
        var root = Path.Combine(Path.GetTempPath(), "swgbm-window-" + Guid.NewGuid().ToString("N")[..8]);
        var game = args.Length > 1 && args[1] != "-" ? Path.GetFullPath(args[1]) : Path.Combine(root, "a folder with a name too long for the list", "Star Wars - Galactic Battlegrounds Saga", "Game");
        try
        {
            if (!Directory.Exists(game))
            {
                Directory.CreateDirectory(game);
                foreach (var f in new[] { "battlegrounds_x1.exe", "Battlegrounds.exe", "battlegrounds_x2.exe" }) File.WriteAllText(Path.Combine(game, f), f);
                var kept = Path.Combine(SaveBackups.Folder(game)); Directory.CreateDirectory(kept);
                for (int i = 1; i < 9; i++) File.WriteAllText(Path.Combine(kept, $"my game (2026-01-0{i} 03.04.05).ga1"), "x");
            }
            if (OperatingSystem.IsLinux()) LinuxTest.Run(Check);
            LauncherLog.Home = LauncherLog.Folder = Path.Combine(root, "settings");
            var errors = new Errors();
            AppBuilder.Configure<App>().UseSkia().UseHarfBuzz().UseHeadless(new AvaloniaHeadlessPlatformOptions { UseHeadlessDrawing = false }).WithInterFont().SetupWithoutStarting();
            Logger.Sink = errors;
            TextTest();
            FirstLanguageTest();
            foreach (var language in args.Length > 2 ? args[2..] : [.. Lang.All.Select(l => l.Code)]) One(game, language);
            foreach (var e in errors.All.Distinct().Take(20)) Console.WriteLine("      " + e);
            Check($"no failed bindings ({errors.All.Count})", errors.All.Count == 0);
        }
        finally { if (Directory.Exists(root)) Directory.Delete(root, true); }
        return _bad;
    }

    /// <summary>No text may be cut off, on one line or on several. Ending in "..." is fine for a path.</summary>
    private static void FitTest(Visual of, string where)
    {
        foreach (var t in of.GetVisualDescendants().OfType<TextBlock>().Where(t => t.IsEffectivelyVisible && t.Bounds.Size != default && TextOf(t).Length > 3))   // 0x0: taken out of a list, not drawn
        {
            // the space at the end of a wrapped line may be outside
            double wide = t.TextWrapping == TextWrapping.NoWrap ? t.TextLayout.WidthIncludingTrailingWhitespace : t.TextLayout.Width, high = t.TextLayout.Height;
            if (wide > t.Bounds.Width + 1 || high > t.Bounds.Height + 1) Check($"{where}: no room for \"{TextOf(t)}\" ({wide:0}x{high:0} in {t.Bounds.Width:0}x{t.Bounds.Height:0})", false);
        }
    }

    /// <summary>Also of a text made of several parts, which has no Text of its own.</summary>
    private static string TextOf(TextBlock t) => t.Inlines is { Count: > 0 } parts ? parts.Text ?? "" : t.Text ?? "";

    /// <summary>In the font of Windows and in Inter: Linux has no Segoe UI, and the launcher brings Inter, which is wider.</summary>
    private static void FitBoth(Window w, Visual of, string where)
    {
        FitTest(of, where);
        w.FontFamily = new FontFamily("fonts:Inter#Inter"); Settle();
        FitTest(of, where + ", Inter");
        w.ClearValue(Window.FontFamilyProperty); Settle();
    }

    /// <summary>The first start takes the system's language, or English without a translation. A choice stays.</summary>
    private static void FirstLanguageTest()
    {
        var system = CultureInfo.CurrentUICulture;
        foreach (var (of, language) in new[] { ("es-MX", "es"), ("fr-CA", "fr"), ("pt-BR", "pt"), ("pt-PT", "pt"), ("de-AT", "de"), ("pl-PL", "pl"), ("uk-UA", "uk"), ("en-GB", "en"), ("ja-JP", "en"), ("", "en") })
        {
            CultureInfo.CurrentUICulture = new CultureInfo(of);
            Lang.Use(new LauncherPrefs().Language);
            Check($"first start, system language '{of}': {Lang.Current}", Lang.Current == language);
        }
        CultureInfo.CurrentUICulture = new CultureInfo("fr-FR");
        new LauncherPrefs { Language = "es" }.Save(); Lang.Use(LauncherPrefs.Load().Language);
        Check($"a chosen language stays, whatever the system has: {Lang.Current}", Lang.Current == "es");
        CultureInfo.CurrentUICulture = system;
    }

    /// <summary>White text on black: with the system's gray smoothing no pixel may have a color.</summary>
    private static void TextTest()
    {
        foreach (var colored in new[] { true, false })
        {
            App.ColoredText = colored;
            var w = new Window { Width = 300, Height = 60, Background = Brushes.Black, Content = new TextBlock { Text = "Smooth scrolling", Foreground = Brushes.White } };
            w.Show(); Settle();
            using var frame = w.CaptureRenderedFrame()!; using var pixels = frame.Lock();
            int color = 0, lit = 0;
            for (int y = 0; y < pixels.Size.Height; y++)
                for (int x = 0; x < pixels.Size.Width; x++)
                {
                    int p = Marshal.ReadInt32(pixels.Address, y * pixels.RowBytes + x * 4), r = p & 255, g = p >> 8 & 255, b = p >> 16 & 255;
                    if (r + g + b > 0) lit++;
                    if (r != g || g != b) color++;
                }
            Check($"text smoothed in {(colored ? "color" : "gray")}: {color} of {lit} pixels have a color", lit > 100 && color > 0 == colored);
            w.Close();
        }
        App.ColoredText = null;
    }

    /// <summary>The size of the game: what the choices mean for the game's settings, and that settings of 2.1.0 mean the same as before.</summary>
    private static void SizeTest(MainViewModel vm, string language)
    {
        var path = Path.Combine(vm.GameDir!, Installer.IniName);
        var (mw, mh, _) = SystemInfo.PrimaryMonitor();
        var kept = vm.Size;
        string Saved() { vm.SaveAll(); vm.Reload(); var i = new IniFile(path); return $"{i.GetString("Display", "GameWidth", "")}x{i.GetString("Display", "GameHeight", "")} {i.GetString("Zoom", "Start", "")}"; }
        void Old(string mode, double scale, int nw, int nh, int w, int h, int start, string filter = "nearest")
        {
            vm.SaveAll(); vm.Prefs.ResolutionMode = mode; vm.Prefs.Scale = scale; vm.Prefs.NativeW = nw; vm.Prefs.NativeH = nh;
            File.WriteAllLines(path, File.ReadAllLines(path).Where(l => !l.StartsWith("Size=")));
            var i = new IniFile(path); i.Set("Launcher", "Defaults", 2); i.Set("Display", "GameWidth", w); i.Set("Display", "GameHeight", h); i.Set("Display", "Filter", filter);
            i.Set("Zoom", "Enabled", start < 100); i.Set("Zoom", "Start", start); i.Set("Zoom", "MaxOut", start); i.Set("Zoom", "ChosenMaxOut", 100); i.Save();
            vm.Reload();
        }
        bool good = true; string bad = "";
        void Is(string what, string is_, string wanted) { if (is_ != wanted) { good = false; bad += $"; {what}: {is_}, not {wanted}"; } }

        foreach (var c in vm.Sizes.ToList())
        {
            vm.Size = c.Value; vm.Units = "same";
            var (w, h) = vm.EffectiveResolution();
            Is(c.Label, Saved(), c.Value == "classic" ? "0x0 100" : $"{w}x{h} 100"); Is(c.Label, vm.Size, c.Value);
            vm.Units = "detail"; Saved(); Is(c.Label + " detail", vm.Units, c.Value != "classic" && w < mw ? "detail" : "same");
            if (vm.Units == "detail" && c.Value != "custom") Is(c.Label + " says", vm.SizeSummary.Contains($"{mw}x{mh}") + "", (mw / w < 2.5) + "");      // further out than 40% is not possible
        }
        vm.Units = "same"; vm.Size = "custom"; vm.CustomWidth = 1600; vm.CustomHeight = 900; Is("custom", Saved(), "1600x900 100");
        vm.EnhWidescreen = false; Is("widescreen off", vm.Size, "classic"); vm.EnhWidescreen = true; Is("and on again", vm.Size, "custom");
        Old("auto", 1, mw, mh, mw, mh, 100); Is("2.1.0 at 1x", Saved(), $"{Math.Max(mw, 1280)}x{Math.Max(mh, 720)} 100"); Is("its filter", vm.Filter, "auto");
        Old("auto", 0, mw, mh, 1920, 1080, 100); Is("2.1.0, nothing chosen", vm.Size, kept);
        Old("classic", 0, mw, mh, 0, 0, 100); Is("2.1.0, original", Saved(), "0x0 100");
        Old("custom", 0, mw, mh, 1440, 800, 100, "bicubic"); Is("2.1.0, custom", Saved(), "1440x800 100"); Is("its filter", vm.Filter, "bicubic");
        Old("auto", 2, 2720, 1600, 1360, 800, 100); Is("2.1.0, for another screen", Saved(), "1360x800 100");
        vm.Filter = "nearest"; Saved(); Is("nearest, chosen now", vm.Filter, "nearest");
        vm.ResetSettings(); Is("reset", vm.Size + vm.Filter + vm.Units, kept + "autosame"); Saved();
        Check($"{language}: the size of the game{bad}", good);
    }

    private static void One(string game, string language)
    {
        new LauncherPrefs { GameDir = game, Profile = "enhanced", CheckUpdates = false, Language = language, EfOwnResolution = true, LastGame = "ExpandingFronts" }.Save();
        Lang.Use(language);
        var w = new MainWindow();
        w.Show(); Settle();
        var vm = (MainViewModel)w.DataContext!;
        var tabs = w.GetVisualDescendants().OfType<TabControl>().First();
        var texts = new HashSet<string>();
        foreach (var (tab, i) in tabs.Items.OfType<TabItem>().Select((t, i) => (t, i)))
        {
            tabs.SelectedIndex = i; Settle();
            Picture(w, $"{language} {i + 1}");
            foreach (var box in tabs.GetVisualDescendants().OfType<ComboBox>().Where(b => b.IsEffectivelyVisible))
                if (box.SelectedItem == null) Check($"{language}, tab {i + 1}: a list without a choice, {string.Join(", ", box.Items.Take(3))}", false);
            if (tabs.GetVisualDescendants().OfType<ComboBox>().FirstOrDefault(b => b.IsEffectivelyVisible && b.ItemsSource == vm.Sizes) is { } sizes)
            {
                foreach (var size in new (int, int)?[] { (1024, 768), (1366, 768), (1920, 1080), null })
                {
                    SystemInfo.Pretend = size; vm.Monitor = "one with another size"; Settle();
                    Check($"{language}: a monitor with {size}, {sizes.SelectedItem}", sizes.SelectedItem is Choice d && d.Value == vm.Size);
                    if (size != null) SizeTest(vm, $"{language} {size}");
                    vm.Monitor = ""; Settle();
                }
                vm.Monitor = "one that is not there"; Settle(); vm.Monitor = "another one, of the same size"; Settle();
                Check($"{language}: another monitor of the same size keeps the size, {sizes.SelectedItem}", sizes.SelectedItem != null);
                // another monitor has other texts in the list, so the chosen one is taken out and put in again
                vm.Sizes[vm.Sizes.ToList().FindIndex(c => c.Value == vm.Size)] = new Choice("33", "33%"); Settle(); vm.Monitor = ""; Settle();
                Check($"{language}: a monitor with other sizes, {sizes.SelectedItem}", sizes.SelectedItem is Choice c && c.Value == vm.Size && vm.Sizes.All(s => s.Value != "33"));
                SizeTest(vm, language);
            }
            foreach (var t in tabs.GetVisualDescendants().OfType<TextBlock>()) if (t.Text is { Length: > 3 } s) texts.Add(s);
            FitBoth(w, tabs, $"{language}, tab {i + 1}");
            if (i == 5)
            {
                // what it says about DirectPlay depends on the PC, so each text is shown once
                var said = (Avalonia.Controls.Documents.Run)tabs.GetVisualDescendants().OfType<TextBlock>().First(t => t.Inlines is { Count: 2 } && TextOf(t).StartsWith("DirectPlay")).Inlines![1];
                foreach (var text in new[] { "Installed", "Not installed (the game may not start without it)", "Wine's own version is installed. Single player works, but multiplayer needs Microsoft's version." })
                { said.Text = Lang.T(text); Settle(); FitBoth(w, tabs, $"{language}, tab {i + 1}, DirectPlay"); }
                w.FontFamily = new FontFamily("fonts:Inter#Inter"); Picture(w, $"{language} {i + 1} Inter"); tabs.GetVisualDescendants().OfType<ScrollViewer>().First(v => v.IsEffectivelyVisible).ScrollToEnd(); Picture(w, $"{language} {i + 1} Inter end");
                w.ClearValue(Window.FontFamilyProperty); Settle();
            }
            var scroll = tab.GetVisualDescendants().Concat(tabs.GetVisualDescendants()).OfType<ScrollViewer>().First();
            if (scroll.Extent.Height > scroll.Viewport.Height + 1) { scroll.ScrollToEnd(); Picture(w, $"{language} {i + 1} end"); }
        }
        if (language != "en") Check($"{language}: {texts.Count(t => Lang.T(t) != t)} English texts are left", texts.All(t => Lang.T(t) == t));

        vm.SaveAll(); var first = File.ReadAllText(Path.Combine(game, Installer.IniName));
        vm.Reload(); Settle(); vm.SaveAll();
        Check($"{language}: settings are the same after loading and saving", File.ReadAllText(Path.Combine(game, Installer.IniName)) == first && first.Contains("HDText="));

        var ini = new IniFile(Path.Combine(game, Installer.IniName));
        ini.Set("Fixes", "FastTurns", "0"); ini.Set("Launcher", "Defaults", "1"); ini.Save(); vm.Reload();       // saved by 2.1.0
        bool on = vm.FastTurns; vm.SaveAll(); vm.Reload(); on &= vm.FastTurns;
        vm.FastTurns = false; vm.SaveAll(); vm.Reload();
        Check($"{language}: faster orders are turned on once, and then stay off if the player wants that", on && !vm.FastTurns);
        vm.FastTurns = true; vm.SaveAll(); Settle();

        // only the picture: chosen for each version, and the other settings stay
        vm.PictureOnly = true; vm.Camera = "1366x768"; vm.SaveAll();
        bool one = vm.PictureOnly && Use() == "picture" && vm.HdText == first.Contains("HDText=1");
        var ef = vm.SelectedGame!; vm.SelectedGame = vm.Games.First(g => g != ef); vm.SaveAll(); one &= !vm.PictureOnly && Use() == "everything";
        vm.SelectedGame = ef; one &= vm.PictureOnly; vm.UseEverything = true; vm.SaveAll(); vm.Reload();
        Check($"{language}: only the picture, for one version", one && !vm.PictureOnly && Use() == "everything");
        Check($"{language}: the view of the map is kept, for this player only", vm.Camera == "1366x768" && !vm.CameraForAll && !vm.CanZoomOut);
        vm.CameraForAll = true; vm.SaveAll(); vm.Reload(); bool all = vm.CameraForAll; vm.CameraForAll = false; vm.SaveAll(); vm.Reload(); all &= !vm.CameraForAll;
        ini = new IniFile(Path.Combine(game, Installer.IniName)); var lines = File.ReadAllLines(ini.Path).Where(l => !l.StartsWith("CameraForAll")).ToArray(); File.WriteAllLines(ini.Path, lines); vm.Reload();
        Check($"{language}: the view is for all if the player says so, or chose it before there was a box for it", all && vm.CameraForAll);
        tabs.SelectedIndex = 3; vm.SaveAll(); Settle();
        tabs.GetVisualDescendants().OfType<ScrollViewer>().First(s => s.IsEffectivelyVisible).Offset = new Avalonia.Vector(0, 260); Picture(w, $"{language} view"); vm.Camera = ""; vm.CameraForAll = false; vm.SaveAll(); Settle();
        string Use() => new IniFile(Path.Combine(game, Installer.IniName)).GetString("General", "Use", "");

        tabs.SelectedIndex = 3; Settle();
        var open = tabs.GetVisualDescendants().OfType<ComboBox>().First(b => b.IsEffectivelyVisible);
        open = tabs.GetVisualDescendants().OfType<ComboBox>().First(b => b.IsEffectivelyVisible && b.ItemsSource == vm.Sizes);
        tabs.GetVisualDescendants().OfType<ScrollViewer>().First(s => s.IsEffectivelyVisible).ScrollToHome(); Settle();
        open.IsDropDownOpen = true; Picture(w, $"{language} list"); open.IsDropDownOpen = false; Settle();

        var selected = vm.SelectedGame!;
        Dialog(w, new HotkeysDialog(selected), $"{language} hotkeys");
        Dialog(w, new SavesDialog(selected), $"{language} saves");
        Dialog(w, new ReportDialog(null, null), $"{language} report");
        Dialog(w, new PlayCheckDialog(selected.Name, PlayCheck.Of(selected.Dir, selected.Variant), true), $"{language} check");
        Dialog(w, new EfDialog([new("Window Mode is on", "The game will close on startup.", true)], "1920x1080", true, false, true), $"{language} ef");
        // the part of the Play tab that is only there on Linux
        if (!OperatingSystem.IsLinux())
        {
            tabs.SelectedIndex = 0; Settle();
            var part = (StackPanel)tabs.GetVisualDescendants().OfType<TextBlock>().First(t => t.Text == "LINUX").Parent!;
            part.IsVisible = true;
            string runs = Lang.T("The game runs with {0}.").Replace("{0}", "Wine 11.23") + " ";
            foreach (var text in new[] { Lang.T("Wine is missing. The launcher helps you set it up when you click Play."), Lang.T("Your Wine can't run the game. Click \"Set up...\"."), runs + Lang.T("Ready for single player. Multiplayer needs one more download."), runs + Lang.T("Ready for single player and multiplayer.") })
            { ((TextBlock)part.Children[1]).Text = text; Settle(); FitBoth(w, tabs, $"{language} 1 linux"); }
            tabs.GetVisualDescendants().OfType<ScrollViewer>().First(s => s.IsEffectivelyVisible).ScrollToHome(); Picture(w, $"{language} 1 linux"); part.IsVisible = false; Settle();
        }

        // the setup on Linux: without Wine, with one that fails, where the launcher can't install, and when only DirectPlay or nothing is missing
        var linux = new LinuxState(Distro.From("ID=arch\nPRETTY_NAME=\"Arch Linux\"", false), true, false, true, false, true, "Wine 9.0");
        var ubuntu = Distro.From("ID=ubuntu\nPRETTY_NAME=\"Ubuntu 24.04.3 LTS\"", false) with { Needs32 = true };
        var prefix = Environment.GetEnvironmentVariable("WINEPREFIX"); Environment.SetEnvironmentVariable("WINEPREFIX", "$HOME/.local/share/SWGBModern/wine");     // as on a real one
        Dialog(w, new LinuxDialog(starting: true, linux), $"{language} linux");
        Dialog(w, new LinuxDialog(starting: true, linux, open: true), $"{language} linux open");
        Dialog(w, new LinuxDialog(starting: false, linux with { NoWine = false, Winetricks = true }, open: true), $"{language} linux play open");
        Dialog(w, new LinuxDialog(starting: true, linux with { NoWine = false, WineFails = true, System = ubuntu }), $"{language} linux fails");
        Dialog(w, new LinuxDialog(starting: true, linux with { System = Distro.From("ID=bazzite\nID_LIKE=fedora\nPRETTY_NAME=\"Bazzite 44\"", true) }), $"{language} linux image");
        Dialog(w, new LinuxDialog(starting: true, linux with { System = Distro.From("ID=steamos\nPRETTY_NAME=SteamOS", false) }), $"{language} linux unknown");
        Dialog(w, new LinuxDialog(starting: false, linux with { NoWine = false, System = ubuntu }), $"{language} linux play");
        Dialog(w, new LinuxDialog(starting: true, linux with { NoWine = false, System = ubuntu with { Name = "Debian 13", NoWinetricks = true } }), $"{language} linux contrib");
        Dialog(w, new LinuxDialog(starting: false, linux with { NoWine = false, System = Distro.From("ID=void\nPRETTY_NAME=\"Void Linux\"", false) }), $"{language} linux unknown play");
        Dialog(w, new LinuxDialog(starting: false, linux with { NoWine = false, NoDirectPlay = false }), $"{language} linux ready");
        Environment.SetEnvironmentVariable("WINEPREFIX", prefix);
        // the update window shows all notes to scroll through, and its buttons stay in sight, also when it is small
        string notes = "### New\n" + string.Concat(Enumerable.Range(1, 40).Select(n => $"- **Point {n}:** a longer sentence about it, see [the page](https://example.com/{n}).\n")) + "The last line";
        foreach (int height in (int[])[560, 300])
        {
            var update = new UpdateDialog(new("v9.9.9", new Version(9, 9, 9), notes, "x", "x"), vm.Version) { Height = height };
            update.Opened += (_, _) => Dispatcher.UIThread.Post(() =>
            {
                Settle();
                var view = update.GetVisualDescendants().OfType<NotesView>().Single();
                var scroll = view.GetVisualDescendants().OfType<ScrollViewer>().First();
                Check($"{language} update, {height}: all notes, without Markdown", view.Notes.EndsWith("The last line") && view.Notes.Contains("\u2022 Point 40: a longer sentence about it, see the page.") && view.Notes.StartsWith("New"));
                scroll.ScrollToEnd(); Settle();
                var text = view.GetVisualDescendants().OfType<SelectableTextBlock>().Single();
                double end = text.TranslatePoint(new Point(0, text.Bounds.Height), view)!.Value.Y;
                Check($"{language} update, {height}: the last line can be reached", scroll.Extent.Height > scroll.Viewport.Height && end <= view.Bounds.Height + .5);
                Check($"{language} update, {height}: the buttons are in sight", update.GetVisualDescendants().OfType<Button>().Where(b => b.Content is string)
                    .All(b => b.TranslatePoint(new Point(0, b.Bounds.Height), update)!.Value.Y <= update.Bounds.Height));
                scroll.ScrollToHome();
            });
            Dialog(w, update, $"{language} update {height}");
        }
        Dialog(w, new VersionsDialog([new("v2.0.8", new Version(2, 0, 8), "## New\n- **One** thing\n- Another", "x", "x", new DateTime(2026, 12, 20)), new("v2.0.7", new Version(2, 0, 7), "Older", "x", "x")], vm.Version), $"{language} versions");
        Dialog(w, new ModDialog(vm.ModPrograms, GameVariant.CloneCampaigns, "Files: 3, 12 MB, from\n    /somewhere", "A mod", vm.Mods), $"{language} mod");

        var answer = MessageDialog.Show(w, Lang.T("The game is still running. Close it and try again."), buttons: Buttons.YesNoCancel); Settle();
        var message = w.OwnedWindows.OfType<MessageDialog>().Single(); Picture(message, $"{language} message");
        message.KeyPress(Key.Enter, RawInputModifiers.None, PhysicalKey.Enter, null); Settle();
        Check($"{language}: Enter answers with the first button", answer is { IsCompleted: true, Result: Answer.Yes });
        if (language == "en") { Hotkey(w, selected); w = Language(w); }
        w.Close(); Settle();
    }

    private static void Click(Window w, Visual on)
    {
        var at = on.TranslatePoint(new Point(on.Bounds.Width / 2, on.Bounds.Height / 2), w)!.Value;
        w.MouseMove(at); w.MouseDown(at, MouseButton.Left); w.MouseUp(at, MouseButton.Left); Settle();
    }

    private static void Hotkey(Window owner, GameExecutable game)
    {
        var w = new HotkeysDialog(game); var closed = w.ShowDialog(owner); Settle();
        List<Button> Keys() => [.. w.GetVisualDescendants().OfType<Button>().Where(b => ToolTip.GetTip(b) as string == "Click, then press the new key")];
        Click(w, Keys()[1]);
        w.KeyPress(Key.LeftCtrl, RawInputModifiers.Control, PhysicalKey.ControlLeft, null);
        w.KeyPress(Key.K, RawInputModifiers.Control, PhysicalKey.K, null); Settle();
        Check($"a new hotkey is taken: {Keys()[1].Content}", Keys()[1].Content as string == "Ctrl+K");
        Click(w, Keys()[2]);
        w.MouseDown(new Point(5, 5), MouseButton.Middle); w.MouseUp(new Point(5, 5), MouseButton.Middle); Settle();
        Check($"a mouse button too: {Keys()[2].Content}", Keys()[2].Content as string != "N" && Keys()[2].Content is string { Length: > 3 });
        w.KeyPress(Key.Escape, RawInputModifiers.None, PhysicalKey.Escape, null); Settle();
        var question = w.OwnedWindows.OfType<MessageDialog>().SingleOrDefault();
        Check("closing asks about the changes", question != null && !closed.IsCompleted);
        question?.Close(); Settle(); Check("Cancel keeps the window open", !closed.IsCompleted);
        w.KeyPress(Key.Escape, RawInputModifiers.None, PhysicalKey.Escape, null); Settle();
        if (w.OwnedWindows.OfType<MessageDialog>().SingleOrDefault() is { } again)
            Click(again, again.GetVisualDescendants().OfType<Button>().First(b => b.Content as string == "No"));
        Check("No closes it without saving", closed.IsCompleted);
    }

    /// <summary>Another language opens the window again, in the same place.</summary>
    private static MainWindow Language(MainWindow w)
    {
        MainWindow? next = null;
        using var opened = Window.WindowOpenedEvent.AddClassHandler<MainWindow>((x, _) => next = x);
        w.GetVisualDescendants().OfType<ComboBox>().First(b => b.ItemsSource == ((MainViewModel)w.DataContext!).Languages).SelectedValue = "uk"; Settle();
        Check("another language opens the window again", next != null && !w.IsVisible && next.IsVisible && next.GetVisualDescendants().OfType<TextBlock>().Any(t => t.Text == Lang.T("PLAY")) && Lang.Current == "uk" && LauncherPrefs.Load().Language == "uk");
        return next ?? w;
    }
}

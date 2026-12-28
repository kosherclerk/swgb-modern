// What the launcher does only on Linux, with a stand-in for Wine: a script that writes down what it was given.
using System.Text;
using SWGBModern.Core;

public static class LinuxTest
{
    private const string FakeWine = """
        #!/bin/bash
        linux() { tr '\\' / <<< "${1#Z:}"; }
        case "$1" in
          --version) echo "wine-${FAKE_VERSION:-11.23 (Staging)}" ;;
          wineboot) mkdir -p "$WINEPREFIX"; echo > "$WINEPREFIX/system.reg"; [ -z "$FAKE_64" ] || echo > "$WINEPREFIX/only64"; [ -z "$FAKE_LATE" ] || echo > "$WINEPREFIX/late" ;;
          regedit) cp "$(linux "$3")" "$WINEPREFIX/given.reg" ;;
          *cmd.exe) [ -f "$WINEPREFIX/late" ] && rm "$WINEPREFIX/late" && exit 53; [ -z "$FAKE_64" ] && [ ! -f "$WINEPREFIX/only64" ] && exit 42; exit 53 ;;
          *) [ -n "$NO_WAYLAND" ] && [ -z "$DISPLAY" ] && exit 1; echo "$WINEDLLOVERRIDES in $PWD, display: ${DISPLAY-none}, xwayland: ${SWGBM_XWAYLAND-none}"; [ -n "$NO_WINDOW" ] || (sleep 1; : > "$(linux "$SWGBM_READY")") & name="Z:${1//\//\\}"; (exec -a "$name" sleep 20) & [ -n "$LEAVES" ] || wait ;;
        esac
        """;

    public static void Run(Action<string, bool> check)
    {
        var root = Path.Combine(Path.GetTempPath(), "swgbm-linux-" + Guid.NewGuid().ToString("N")[..8]);
        string P(params string[] p) => Path.Combine([root, .. p]);
        Directory.CreateDirectory(P("Game", "DATA"));
        try
        {
            Directory.CreateDirectory(P("wine11", "bin")); Directory.CreateDirectory(P("wine11", "lib", "wine", "x86_64-unix"));
            var fake = P("wine11", "bin", "wine"); File.WriteAllText(fake, FakeWine.ReplaceLineEndings("\n") + "\n"); File.SetUnixFileMode(fake, UnixFileMode.UserRead | UnixFileMode.UserWrite | UnixFileMode.UserExecute);
            Environment.SetEnvironmentVariable("WINE", fake); Environment.SetEnvironmentVariable("WINEPREFIX", P("prefix"));
            LauncherLog.Home = LauncherLog.Folder = P("settings");

            // a new user, who has neither ~/.local/share nor ~/.config yet
            var names = new[] { "HOME", "XDG_DATA_HOME", "XDG_CONFIG_HOME", "WINEPREFIX" }; var kept = names.Select(Environment.GetEnvironmentVariable).ToArray();
            Directory.CreateDirectory(P("new user")); foreach (var n in names) Environment.SetEnvironmentVariable(n, n == "HOME" ? P("new user") : null);
            check("folders of a new user", Wine.Prefix == P("new user", ".local", "share", "SWGBModern", "wine") && Intros.ToolsDir == P("new user", ".local", "share", "SWGBModern", "tools") && LauncherLog.Own(Environment.SpecialFolder.ApplicationData) == P("new user", ".config", "SWGBModern"));
            for (int i = 0; i < names.Length; i++) Environment.SetEnvironmentVariable(names[i], kept[i]);

            // names in another spelling than the launcher's
            foreach (var f in new[] { "Battlegrounds_X1.exe", "DDRAW.DLL" }) File.WriteAllText(P("Game", f), "player's");
            check("a file in another spelling is found", GamePath.Of(P("Game"), "data") == P("Game", "DATA") && GamePath.Of(P("Game"), "Data", "new.drs") == P("Game", "DATA", "new.drs"));
            check("the game is recognized", GameLocator.Normalize(P("Game")) == P("Game"));
            var installer = new Installer(P("Game")); installer.Install();
            check("installed", installer.State() == InstallState.Installed);
            check("one ddraw.dll, whatever its spelling", Directory.GetFiles(P("Game")).Count(f => Path.GetFileName(f).Equals("ddraw.dll", StringComparison.OrdinalIgnoreCase)) == 1);

            var exe = P("Game", "Battlegrounds_X1.exe");
            using (var game = GameStart.Start(exe, false))
                try
                {
                    Thread.Sleep(700);
                    using var found = GameProcess.Running(exe);
                    check("the running game is found, not what started it", found != null && found.Id != game.Id);
                    check("a Wine folder of its own is made first", Wine.PrefixMade);
                    var log = Directory.EnumerateFiles(P(), "wine.log", SearchOption.AllDirectories).Select(File.ReadAllText).FirstOrDefault() ?? "";
                    check("Wine is told to use the mod, in the game's folder: " + log.Trim(), log.Contains("ddraw,dsound=n,b") && log.Contains("in " + P("Game")));
                }
                finally
                {
                    GameProcess.End(game, exe).Wait();
                    check("ending it ends both", GameProcess.Running(exe) == null && game.HasExited);
                }

            // Wayland for the game if there is one and Wine can use it, otherwise X11
            string? desktop = Environment.GetEnvironmentVariable("WAYLAND_DISPLAY"), x = Environment.GetEnvironmentVariable("DISPLAY"), session = Environment.GetEnvironmentVariable("XDG_SESSION_TYPE");
            string Started(bool x11 = false)
            {
                using var game = GameStart.Start(exe, false, x11);
                var r = GameProcess.WaitForWindow(game, exe, TimeSpan.FromSeconds(6)).Result;
                GameProcess.End(game, exe).Wait();
                var log = File.ReadAllText(Path.Combine(LogFolder.Of(P("Game")), "wine.log"));
                return (log.Contains("display: none") ? "Wayland" : log.Contains("display: :77") ? "X11" : log) + (GameStart.OnWayland ? ", Wayland" : ", X11") + ", " + r + (log.Contains("xwayland: 1") ? ", XWayland" : "");
            }
            Environment.SetEnvironmentVariable("DISPLAY", ":77"); Environment.SetEnvironmentVariable("WAYLAND_DISPLAY", "wayland-77");
            var got = Started(); check("a Wine without its Wayland part: " + got, got == "X11, X11, Window, XWayland");
            File.WriteAllText(P("wine11", "lib", "wine", "x86_64-unix", "winewayland.so"), "x");
            got = Started(); check("the game on Wayland by default: " + got, got == "Wayland, Wayland, Window");
            got = Started(x11: true); check("... on X11 when that is asked for: " + got, got == "X11, X11, Window, XWayland");
            var settings = P("Game", Installer.IniName); var before = File.ReadAllText(settings);
            var ini = new IniFile(settings); ini.Set("Display", "Monitor", @"\\.\DISPLAY2"); ini.Save();
            got = Started(); check("... on X11 for a monitor the player chose: " + got, got == "X11, X11, Window, XWayland");
            File.WriteAllText(settings, before);
            Environment.SetEnvironmentVariable("NO_WAYLAND", "1");
            using (var game = GameStart.StartWithFallback(exe, false).Result)
            {
                check("... and on X11 when it ends on Wayland", !GameStart.OnWayland && GameProcess.WaitForWindow(game, exe, TimeSpan.FromSeconds(6)).Result == StartResult.Window);
                GameProcess.End(game, exe).Wait();
            }
            Environment.SetEnvironmentVariable("NO_WAYLAND", null);
            Environment.SetEnvironmentVariable("FAKE_VERSION", "9.0"); got = Started(); check("... and with an old Wine: " + got, got == "X11, X11, Window, XWayland");
            Environment.SetEnvironmentVariable("FAKE_VERSION", null);
            Environment.SetEnvironmentVariable("WAYLAND_DISPLAY", ""); Environment.SetEnvironmentVariable("XDG_SESSION_TYPE", "x11"); got = Started(); check("... and on an X11 desktop: " + got, got == "X11, X11, Window");
            Environment.SetEnvironmentVariable("XDG_SESSION_TYPE", "wayland"); got = Started(); check("... and with X11 chosen on a Wayland desktop: " + got, got == "X11, X11, Window, XWayland");
            Environment.SetEnvironmentVariable("DISPLAY", x); Environment.SetEnvironmentVariable("WAYLAND_DISPLAY", desktop); Environment.SetEnvironmentVariable("XDG_SESSION_TYPE", session);
            check("version numbers", Wine.Major("wine-11.23") == 11 && Wine.Major("wine-9.0 (Ubuntu 9.0~repack-4build3)") == 9 && Wine.Major("") == 0);

            // Wine may leave before the game does
            Environment.SetEnvironmentVariable("LEAVES", "1"); Environment.SetEnvironmentVariable("NO_WINDOW", "1");
            using (var game = GameStart.Start(exe, false))
            {
                game.WaitForExit(5000);
                check("it still runs when only its starter has ended", GameProcess.WaitForWindow(game, exe, TimeSpan.FromSeconds(5)).Result == StartResult.NoWindow && !GameProcess.Ended(game, exe));
                GameProcess.End(game, exe).Wait();
                check("... and then it doesn't", GameProcess.WaitForWindow(game, exe, TimeSpan.FromSeconds(10)).Result == StartResult.Ended);
            }
            installer.Uninstall(false);
            check("uninstalled, the player's file is back", Directory.GetFiles(P("Game")).Any(f => Path.GetFileName(f).Equals("ddraw.dll", StringComparison.OrdinalIgnoreCase) && File.ReadAllText(f) == "player's"));

            Wine.WriteNumbers(@"Software\Test", new Dictionary<string, int?> { ["Window Mode"] = 31, ["Old"] = null });
            check("settings go through Wine's regedit", File.ReadAllText(P("prefix", "given.reg"), Encoding.ASCII).Contains("[HKEY_CURRENT_USER\\Software\\Test]\r\n\"Window Mode\"=dword:0000001f\r\n\"Old\"=-"));

            // a Wine of this Linux: judged by what it can do, not by its version
            void Tool(string name, string text) { File.WriteAllText(P("tools", name), "#!/bin/bash\n" + text.ReplaceLineEndings("\n") + "\n"); File.SetUnixFileMode(P("tools", name), UnixFileMode.UserRead | UnixFileMode.UserWrite | UnixFileMode.UserExecute); }
            var path = Environment.GetEnvironmentVariable("PATH");
            Directory.CreateDirectory(P("tools"));
            Environment.SetEnvironmentVariable("WINE", null); Environment.SetEnvironmentVariable("PATH", P("wine11", "bin") + ":" + P("tools") + ":" + path);
            Tool("wineserver", "exit 0");        // nothing runs any more
            Environment.SetEnvironmentVariable("FAKE_VERSION", "8.0");
            Environment.SetEnvironmentVariable("FAKE_64", "1");
            // a folder that the player chose: never moved or deleted, whatever the check says. The other cases are in tools/test/mods
            File.WriteAllText(P("prefix", "theirs"), "x"); Directory.CreateDirectory(P("prefix.old", "theirs too"));
            check("a Wine folder of the player is left alone when the check fails", !LinuxSetup.Works() && LinuxSetup.WineFails && File.Exists(P("prefix", "theirs")) && Directory.Exists(P("prefix.old", "theirs too")));
            bool refused = false; try { LinuxSetup.Reset(); } catch (InvalidOperationException) { refused = true; }
            check("... and not reset", refused && File.Exists(P("prefix", "theirs")) && Directory.Exists(P("prefix.old", "theirs too")));
            // from here on the launcher's own
            var data = Environment.GetEnvironmentVariable("XDG_DATA_HOME");
            Environment.SetEnvironmentVariable("WINEPREFIX", null); Environment.SetEnvironmentVariable("XDG_DATA_HOME", P("data"));
            var own = P("data", "SWGBModern", "wine"); check("the launcher's own Wine folder", Wine.Prefix == own); Wine.MakePrefix();
            check("a Wine without its 32-bit part is noticed", !LinuxSetup.NeedsWine && !LinuxSetup.Works() && LinuxSetup.WineFails && Wine.PrefixMade);
            Directory.Delete(own, true);
            check("... and its new folder isn't kept", !LinuxSetup.Works() && !Wine.PrefixMade);
            Environment.SetEnvironmentVariable("FAKE_64", null);
            check("an old Wine that works is taken", LinuxSetup.Works() && !LinuxSetup.WineFails && Wine.PrefixMade);
            Environment.SetEnvironmentVariable("FAKE_64", "1"); check("... and tried only once", LinuxSetup.Works());
            Environment.SetEnvironmentVariable("FAKE_VERSION", null); check("... but again after an update", !LinuxSetup.Works() && Wine.PrefixMade);
            Directory.Delete(own, true); Wine.MakePrefix();
            Environment.SetEnvironmentVariable("FAKE_64", null);
            check("a folder made without the 32-bit part is replaced once that is installed", File.Exists(Path.Combine(own, "only64")) && LinuxSetup.Works() && !File.Exists(Path.Combine(own, "only64")));
            Directory.Delete(own, true); File.Delete(P("tools", "wineserver"));
            Environment.SetEnvironmentVariable("FAKE_LATE", "1");
            check("a Wine that is still working on its folder gets time", LinuxSetup.Works() && !LinuxSetup.WineFails);
            Environment.SetEnvironmentVariable("FAKE_LATE", null);

            // the package manager, with stand-ins for pkexec and winetricks: nothing is installed on this PC
            Tool("pkexec", $"echo \"$*\" > '{P("asked")}'; echo a line; exit ${{FAKE_CODE:-0}}");
            check("the system is asked to install", LinuxSetup.Install("apt-get install -y wine").Result && File.ReadAllText(P("asked")).Trim() == "/bin/sh -c apt-get install -y wine" && File.ReadAllText(P("settings", "wine setup.log")).Contains("a line"));
            Environment.SetEnvironmentVariable("FAKE_CODE", "126"); check("... and the player can say no", !LinuxSetup.Install("x").Result);
            bool said = false; Environment.SetEnvironmentVariable("FAKE_CODE", "100"); try { LinuxSetup.Install("x").Wait(); } catch (AggregateException e) when (e.InnerException is IOException) { said = true; }
            check("... and a failure is said", said); Environment.SetEnvironmentVariable("FAKE_CODE", null);

            LinuxSetup.Reset();
            check("a new Wine folder has no DirectPlay", Wine.PrefixMade && LinuxSetup.NeedsDirectPlay && Directory.Exists(own + ".old"));
            Tool("winetricks", """
                echo "$* with $WINE" > "$WINEPREFIX/asked"; [ -n "$FAKE_CODE" ] && exit 1
                mkdir -p "$WINEPREFIX/drive_c/windows/syswow64"; for f in dplayx.dll dpwsockx.dll; do printf 'MZ%0200d' 0 > "$WINEPREFIX/drive_c/windows/syswow64/$f"; done
                """);
            said = false; Environment.SetEnvironmentVariable("FAKE_CODE", "1"); try { LinuxSetup.InstallDirectPlay(default).Wait(); } catch (AggregateException e) when (e.InnerException is IOException) { said = true; }
            check("DirectPlay that can't be installed is said", said && LinuxSetup.NeedsDirectPlay); Environment.SetEnvironmentVariable("FAKE_CODE", null);
            LinuxSetup.InstallDirectPlay(default).Wait();
            check("DirectPlay is installed by winetricks, into the game's Wine folder", LinuxSetup.HasWinetricks && !LinuxSetup.NeedsDirectPlay && File.ReadAllText(Path.Combine(own, "asked")).Trim() == "-q directplay with " + P("wine11", "bin", "wine"));
            Environment.SetEnvironmentVariable("PATH", path); Environment.SetEnvironmentVariable("XDG_DATA_HOME", data); Environment.SetEnvironmentVariable("WINEPREFIX", P("prefix"));

            LauncherLog.Write("at " + Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), "x"));
            check("log without the user's folder", !File.ReadAllText(LauncherLog.FilePath).Contains(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile) + "/x"));
            var monitors = X11.Monitors(); Console.WriteLine("      monitors: " + string.Join("; ", monitors.Select(m => $"{m.W}x{m.H} {m.Hz} Hz, {m.Modes.Count} modes{(m.Primary ? ", primary" : "")}")));
            check("monitors have a size", monitors.All(m => m.W > 0 && m.H > 0 && m.Hz > 0));
            check("no window of a program that isn't there", X11.HasWindow("nothing.exe") != true);
        }
        finally { Directory.Delete(root, true); }
    }
}

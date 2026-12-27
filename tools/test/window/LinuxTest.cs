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
          wineboot) mkdir -p "$WINEPREFIX"; echo > "$WINEPREFIX/system.reg" ;;
          regedit) cp "$(linux "$3")" "$WINEPREFIX/given.reg" ;;
          *cmd.exe) [ -z "$FAKE_64" ] && exit 42; exit 53 ;;
          *regsvr32*) echo "$3" >> "$WINEPREFIX/registered" ;;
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
            var settings = P("Game", Installer.IniName); var kept = File.ReadAllText(settings);
            var ini = new IniFile(settings); ini.Set("Display", "Monitor", @"\\.\DISPLAY2"); ini.Save();
            got = Started(); check("... on X11 for a monitor the player chose: " + got, got == "X11, X11, Window, XWayland");
            File.WriteAllText(settings, kept);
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
            var path = Environment.GetEnvironmentVariable("PATH");
            Environment.SetEnvironmentVariable("WINE", null); Proton.Folder = P("proton"); Environment.SetEnvironmentVariable("PATH", P("wine11", "bin") + ":" + path);
            Environment.SetEnvironmentVariable("FAKE_VERSION", "8.0");
            Environment.SetEnvironmentVariable("FAKE_64", "1");
            check("a Wine without its 32-bit part is noticed", !LinuxSetup.NeedsWine && !LinuxSetup.Works() && LinuxSetup.WineFails && Wine.PrefixMade);
            Directory.Delete(P("prefix"), true);
            check("... and its new folder isn't kept", !LinuxSetup.Works() && !Wine.PrefixMade);
            Environment.SetEnvironmentVariable("FAKE_64", null);
            check("an old Wine that works is taken", LinuxSetup.Works() && !LinuxSetup.WineFails && Wine.PrefixMade);
            Environment.SetEnvironmentVariable("FAKE_64", "1"); check("... and tried only once", LinuxSetup.Works());
            Environment.SetEnvironmentVariable("FAKE_VERSION", null); check("... but again after an update", !LinuxSetup.Works() && Wine.PrefixMade);
            Environment.SetEnvironmentVariable("FAKE_64", null); LinuxSetup.Works();

            // the automatic setup: umu, Proton and DirectPlay from a server on this PC. umu is a Python program; here it is the stand-in.
            File.WriteAllText(P("pack.sh"), $$"""
                set -e; cd '{{P()}}'
                mkdir -p pack/umu; cp '{{fake}}' pack/umu/umu-run; sed -i '2i echo "$PROTONPATH $PROTON_ENABLE_WAYLAND $UMU_RUNTIME_UPDATE $1" >> "$WINEPREFIX.calls"' pack/umu/umu-run; tar -cf umu-launcher-1-zipapp.tar -C pack umu
                for v in 1 2 3; do mkdir -p "pack/GE-Proton$v/files"; echo x > "pack/GE-Proton$v/proton"; ln -s /etc "pack/GE-Proton$v/files/z:"; tar -czf "GE-Proton$v-x86_64.tar.gz" -C pack "GE-Proton$v"; done
                """.ReplaceLineEndings("\n"));
            using (var pack = System.Diagnostics.Process.Start("bash", [P("pack.sh")])) { pack.WaitForExit(); check("packed", pack.ExitCode == 0); }
            var names = new[] { "dplaysvr.exe", "dplayx.dll", "dpmodemx.dll", "dpnet.dll", "dpnhpast.dll", "dpnhupnp.dll", "dpnsvr.exe", "dpwsockx.dll" };
            var program = Encoding.ASCII.GetBytes("MZ".PadRight(0x40) + "This program cannot be run".PadRight(0x100));
            byte[] redist = [.. new byte[700], .. Stored([("other.cab", new byte[50]), ("DXNT.cab", Stored([.. names.Select(n => (n, program))]))])];
            int version = 1;
            using var server = new System.Net.HttpListener(); server.Prefixes.Add("http://127.0.0.1:48123/"); server.Start();
            _ = Task.Run(async () =>
            {
                while (server.IsListening)
                {
                    var c = await server.GetContextAsync();
                    var file = Path.GetFileName(c.Request.Url!.AbsolutePath); var whole = c.Request.Url.AbsolutePath;
                    string Listed(string tag, string name) => $$"""{"tag_name":"{{tag}}","assets":[{"name":"{{name}}","size":{{new FileInfo(P(name)).Length}},"digest":"sha256:{{Sum(File.ReadAllBytes(P(name)))}}","browser_download_url":"http://127.0.0.1:48123/{{name}}"}]}""";
                    var data = whole.Contains("proton-ge") ? Encoding.UTF8.GetBytes(Listed("GE-Proton" + version, $"GE-Proton{version}-x86_64.tar.gz")) : whole.Contains("umu-launcher/") ? Encoding.UTF8.GetBytes(Listed("1", "umu-launcher-1-zipapp.tar"))
                        : File.Exists(P(file)) ? File.ReadAllBytes(P(file)) : redist;
                    c.Response.ContentLength64 = data.Length; await c.Response.OutputStream.WriteAsync(data); c.Response.Close();
                }
            });
            static string Sum(byte[] b) => Convert.ToHexString(System.Security.Cryptography.SHA256.HashData(b)).ToLowerInvariant();
            LinuxSetup.DirectXFile = new("DirectPlay", "http://127.0.0.1:48123/directx.exe", redist.Length, Sum(redist));
            Proton.Api = "http://127.0.0.1:48123";
            void Get() { var r = Proton.Newest(default).Result; Proton.Get(r, _ => { }, () => { }, default).Wait(); }
            Get();
            check("Proton is used once it is there", Wine.UsesProton && Proton.Version == "GE-Proton1" && Wine.Program == P("proton", "umu-run") && Wine.VersionText() == "GE-Proton1" && LinuxSetup.Works());
            version = 2; Get(); version = 3; Get();
            check("a newer one replaces it, the last one is kept", Proton.Version == "GE-Proton3" && Path.GetFileName(Proton.Previous) == "GE-Proton2" && !Directory.Exists(P("proton", "GE-Proton1")));
            Proton.GoBack(); check("back to the one before", Proton.Version == "GE-Proton2" && Path.GetFileName(Proton.Previous) == "GE-Proton3");
            Proton.Stop(); check("back to the Wine of this Linux", !Wine.UsesProton && Wine.Program == P("wine11", "bin", "wine"));
            Proton.GoBack(); check("... and to Proton again", Proton.Version == "GE-Proton2");
            Environment.SetEnvironmentVariable("WAYLAND_DISPLAY", "wayland-77"); Environment.SetEnvironmentVariable("DISPLAY", ":77"); File.Delete(P("prefix.calls"));
            installer.Install();
            Started(); Started(x11: true);
            var calls = File.ReadAllLines(P("prefix.calls"));
            check("the game with Proton, on Wayland and on X11: " + string.Join(" | ", calls), calls is [var w1, var x1] && w1.StartsWith(P("proton", "GE-Proton2") + " 1 0 ") && x1.StartsWith(P("proton", "GE-Proton2") + " 0 0 "));
            Environment.SetEnvironmentVariable("DISPLAY", x); Environment.SetEnvironmentVariable("WAYLAND_DISPLAY", desktop);
            LinuxSetup.Reset();
            Directory.CreateDirectory(P("prefix", "drive_c", "windows", "syswow64"));
            File.WriteAllText(P("wine's own"), "Wine's"); File.CreateSymbolicLink(P("prefix", "drive_c", "windows", "syswow64", "dplayx.dll"), P("wine's own"));
            check("a new Wine folder has no DirectPlay", Wine.PrefixMade && LinuxSetup.NeedsDirectPlay && Directory.Exists(P("prefix.old")));
            LinuxSetup.GetDirectPlay(_ => { }, default).Wait();
            check("DirectPlay is installed", !LinuxSetup.NeedsDirectPlay && names.All(n => File.Exists(P("prefix", "drive_c", "windows", "syswow64", n))) && File.ReadAllText(P("wine's own")) == "Wine's");
            check("... and preferred to Wine's", File.ReadAllText(P("prefix", "given.reg")) is var given && given.Contains("\"dplayx\"=\"native\"") && given.Contains("\"dplaysvr.exe\"=\"native\""));
            check("... and registered", File.ReadAllLines(P("prefix", "registered")) is ["dplayx.dll", "dpnet.dll", "dpnhpast.dll", "dpnhupnp.dll"]);
            Environment.SetEnvironmentVariable("PATH", path);
            check("the downloads are gone", Directory.GetFiles(P("settings", "downloads")).Length == 0);

            LauncherLog.Write("at " + Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), "x"));
            check("log without the user's folder", !File.ReadAllText(LauncherLog.FilePath).Contains(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile) + "/x"));
            var monitors = X11.Monitors(); Console.WriteLine("      monitors: " + string.Join("; ", monitors.Select(m => $"{m.W}x{m.H} {m.Hz} Hz, {m.Modes.Count} modes{(m.Primary ? ", primary" : "")}")));
            check("monitors have a size", monitors.All(m => m.W > 0 && m.H > 0 && m.Hz > 0));
            check("no window of a program that isn't there", X11.HasWindow("nothing.exe") != true);
        }
        finally { Directory.Delete(root, true); }
    }

    /// <summary>A cabinet without compression.</summary>
    private static byte[] Stored((string Name, byte[] Data)[] files)
    {
        var all = files.SelectMany(f => f.Data).ToArray(); var blocks = all.Chunk(0x8000).ToArray();
        int list = 36 + 8, data = list + files.Sum(f => 17 + f.Name.Length), size = data + blocks.Sum(b => 8 + b.Length), at = 0;
        using var s = new MemoryStream(); using var w = new BinaryWriter(s);
        w.Write("MSCF"u8); w.Write(0); w.Write(size); w.Write(0); w.Write(list); w.Write(0); w.Write((byte)3); w.Write((byte)1); w.Write((short)1); w.Write((short)files.Length); w.Write(0); w.Write((short)0);
        w.Write(data); w.Write((short)blocks.Length); w.Write((short)0);
        foreach (var (n, d) in files) { w.Write(d.Length); w.Write(at); w.Write((short)0); w.Write(0); w.Write((short)0x20); w.Write(Encoding.ASCII.GetBytes(n + "\0")); at += d.Length; }
        foreach (var b in blocks) { w.Write(0); w.Write((ushort)b.Length); w.Write((ushort)b.Length); w.Write(b); }
        w.Flush(); return s.ToArray();
    }
}

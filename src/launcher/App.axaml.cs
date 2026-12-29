using System.IO;
using System.IO.Pipes;
using System.Runtime.InteropServices;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Controls.ApplicationLifetimes;
using Avalonia.Controls.Primitives;
using Avalonia.Markup.Xaml;
using Avalonia.Media;
using Avalonia.Threading;
using SWGBModern.Core;

// Windows' own DLLs come from Windows' folder, never from the one the launcher
// was downloaded into.
[assembly: DefaultDllImportSearchPaths(DllImportSearchPath.System32)]

namespace SWGBModern;

internal sealed class SyncProgress(Action<string> report) : IProgress<string>
{
    public void Report(string value) => report(value);
}

internal static class Program
{
    private const string Name = "SWGBModern.Launcher.7d2c41e0";
    private static Mutex? _single;   // held for the launcher's lifetime

    [DllImport("user32.dll")] private static extern int SetForegroundWindow(IntPtr h);
    [DllImport("user32.dll")] private static extern int ShowWindow(IntPtr h, int cmd);
    [DllImport("user32.dll")] private static extern int IsIconic(IntPtr h);
    [DllImport("kernel32.dll")] private static extern int SetDefaultDllDirectories(uint where);

    [STAThread]
    public static int Main(string[] args)
    {
        // The same for the libraries of the window toolkit: a 32-bit d3d11.dll that lies in the game's folder is not for them.
        if (OperatingSystem.IsWindows()) _ = SetDefaultDllDirectories(0x800 /*LOAD_LIBRARY_SEARCH_SYSTEM32*/ | 0x400 /*..._USER_DIRS*/);
        Lang.Use(LauncherPrefs.Load().Language);
        // Diagnostics: SWGBModern.exe --convert-intros <game dir> <log file>
        if (args.Length == 3 && args[0] == "--convert-intros") return ConvertIntros(args[1], args[2]);
        Steam.Take(args);
        if (!TakeSingleInstance(args.Contains("--updated"))) return 0;
        LauncherLog.Write($"---- launcher {Installer.Version} started {string.Join(' ', args)}");
        try
        {
            int code = Build().StartWithClassicDesktopLifetime(args);
            LauncherLog.Write($"launcher closed, code {code}");
            return code;
        }
        catch (Exception e)
        {
            // no window to show it in, for example because there is no display
            LauncherLog.Write("the launcher ended: " + e);
            Console.Error.WriteLine("SWGB Modern: " + e.Message);
            return 1;
        }
    }

    /// <summary>
    /// Linux: Wayland where there is one, otherwise X11. The window is drawn without the graphics
    /// card where that can be chosen: it is simple, and some drivers leave such windows blank.
    /// </summary>
    public static AppBuilder Build() => AppBuilder.Configure<App>()
        .With(new Win32PlatformOptions { RenderingMode = [Win32RenderingMode.Software] })
        .With(new X11PlatformOptions { RenderingMode = [X11RenderingMode.Software], WmClass = "SWGBModern" })
        .With(new WaylandPlatformOptions { AppId = "SWGBModern" })
        .UsePlatformDetect()
        .UseWaylandWithFallback()
        .WithInterFont();

    private static int ConvertIntros(string game, string log)
    {
        var prog = new SyncProgress(t => { try { File.AppendAllText(log, t + Environment.NewLine); } catch { } });
        try
        {
            Task.Run(async () =>
            {
                await Intros.EnsureFfmpegAsync(prog);
                await Intros.ConvertAsync(game, prog);
            }).GetAwaiter().GetResult();
            prog.Report("done");
            return 0;
        }
        catch (Exception ex) { prog.Report("failed: " + ex.Message); return 1; }
    }

    /// <summary>
    /// One launcher at a time. A second start brings the running one to the
    /// front and exits. After a self-update/version change the new launcher is
    /// started before the old one has closed, so it waits for it.
    /// </summary>
    private static bool TakeSingleInstance(bool afterUpdate)
    {
        _single = new Mutex(false, @"Local\" + Name);
        try
        {
            if (_single.WaitOne(afterUpdate ? TimeSpan.FromSeconds(15) : TimeSpan.Zero)) return true;
        }
        catch (AbandonedMutexException) { return true; }   // previous launcher ended without releasing it
        try
        {
            if (!OperatingSystem.IsWindows())
            {
                // a program can't reach another one's window there: ask it to come forward itself
                using var pipe = new NamedPipeClientStream(".", Name, PipeDirection.Out);
                pipe.Connect(2000);
                return false;
            }
            var me = System.Diagnostics.Process.GetCurrentProcess();
            foreach (var p in System.Diagnostics.Process.GetProcessesByName(me.ProcessName))
            {
                if (p.Id == me.Id || p.MainWindowHandle == IntPtr.Zero) continue;
                if (IsIconic(p.MainWindowHandle) != 0) _ = ShowWindow(p.MainWindowHandle, 9 /*SW_RESTORE*/);
                _ = SetForegroundWindow(p.MainWindowHandle);
                break;
            }
        }
        catch { }
        return false;
    }

    /// <summary>Linux: comes to the front when the launcher is started again.</summary>
    public static async Task Listen(Action show)
    {
        while (true)
        {
            try
            {
                await using var pipe = new NamedPipeServerStream(Name, PipeDirection.In, 1, PipeTransmissionMode.Byte, PipeOptions.Asynchronous | PipeOptions.CurrentUserOnly);
                await pipe.WaitForConnectionAsync();
                Dispatcher.UIThread.Post(show);
            }
            catch (Exception e) when (e is IOException or UnauthorizedAccessException) { LauncherLog.Write("a second start can't be noticed: " + e.Message); return; }
        }
    }
}

public sealed class App : Application
{
    /// <summary>Null in the tests, which show the windows without a desktop.</summary>
    public static IClassicDesktopStyleApplicationLifetime? Desktop => Current?.ApplicationLifetime as IClassicDesktopStyleApplicationLifetime;

    /// <summary>For tests: how to smooth text, whatever the system says.</summary>
    public static bool? ColoredText { get; set; }

    public override void Initialize()
    {
        AvaloniaXamlLoader.Load(this);
        // Avalonia always smooths text in the three colors of a pixel. Where the system smooths in gray, that shows as colored edges.
        // This event comes for windows, lists and tooltips before they are drawn. A later one has no effect.
        TemplatedControl.TemplateAppliedEvent.AddClassHandler<TopLevel>((window, _) =>
            TextOptions.SetTextRenderingMode(window, ColoredText ?? SystemInfo.ColoredText() ? TextRenderingMode.SubpixelAntialias : TextRenderingMode.Antialias));
    }

    public override void OnFrameworkInitializationCompleted()
    {
        if (Desktop is { } desktop)
        {
            Dispatcher.UIThread.UnhandledException += (_, e) =>
            {
                LauncherLog.Write("unexpected error: " + e.Exception);
                e.Handled = true;
                if (desktop.MainWindow is { IsVisible: true } w) _ = MessageDialog.Show(w, e.Exception.ToString(), "SWGB Modern - unexpected error");
                else desktop.Shutdown(1);
            };
            desktop.MainWindow = new MainWindow();
            if (!OperatingSystem.IsWindows())
                _ = Program.Listen(() =>
                {
                    if (desktop.MainWindow is not { } w) return;
                    if (w.WindowState == WindowState.Minimized) w.WindowState = WindowState.Normal;
                    w.Activate();
                });
        }
        base.OnFrameworkInitializationCompleted();
    }
}

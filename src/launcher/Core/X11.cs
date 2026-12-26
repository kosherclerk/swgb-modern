using System.IO;
using System.Runtime.InteropServices;
using System.Text;

namespace SWGBModern.Core;

/// <summary>
/// Monitors and windows on Linux, as the game sees them: Wine draws through X11, on a Wayland
/// desktop through XWayland. Both libraries are there wherever Wine is. The numbers are the
/// places of the fields in their 64-bit structures (Xrandr.h, Xutil.h).
/// </summary>
internal static class X11
{
    private const string X = "libX11.so.6", R = "libXrandr.so.2";
    [DllImport(X)] private static extern IntPtr XOpenDisplay(string? name);
    [DllImport(X)] private static extern int XCloseDisplay(IntPtr d);
    [DllImport(X)] private static extern nint XDefaultRootWindow(IntPtr d);
    [DllImport(X)] private static extern int XFree(IntPtr p);
    [DllImport(X)] private static extern nint XInternAtom(IntPtr d, string name, bool onlyIfExists);
    [DllImport(X)] private static extern int XGetWindowProperty(IntPtr d, nint window, nint property, nint offset, nint length, bool delete, nint wanted, out nint type, out int format, out nuint count, out nuint left, out IntPtr data);
    private delegate int ErrorHandler(IntPtr d, IntPtr error);
    [DllImport(X)] private static extern IntPtr XSetErrorHandler(IntPtr handler);
    [DllImport(R)] private static extern IntPtr XRRGetMonitors(IntPtr d, nint window, bool active, out int count);
    [DllImport(R)] private static extern void XRRFreeMonitors(IntPtr m);
    [DllImport(R)] private static extern IntPtr XRRGetScreenResourcesCurrent(IntPtr d, nint window);
    [DllImport(R)] private static extern void XRRFreeScreenResources(IntPtr r);
    [DllImport(R)] private static extern IntPtr XRRGetOutputInfo(IntPtr d, IntPtr resources, nint output);
    [DllImport(R)] private static extern void XRRFreeOutputInfo(IntPtr i);
    [DllImport(R)] private static extern IntPtr XRRGetCrtcInfo(IntPtr d, IntPtr resources, nint crtc);
    [DllImport(R)] private static extern void XRRFreeCrtcInfo(IntPtr i);

    // A window that closes while it is asked about is an error, and X11 ends the program at one unless told otherwise.
    private static readonly ErrorHandler Ignore = (_, _) => 0;
    private static readonly IntPtr IgnorePointer = Marshal.GetFunctionPointerForDelegate(Ignore);

    private static T? With<T>(Func<IntPtr, nint, T> work)
    {
        IntPtr d = IntPtr.Zero, before = IntPtr.Zero;
        try
        {
            d = XOpenDisplay(null);
            if (d == IntPtr.Zero) return default;
            before = XSetErrorHandler(IgnorePointer);
            return work(d, XDefaultRootWindow(d));
        }
        catch (Exception e) when (e is DllNotFoundException or EntryPointNotFoundException) { return default; }
        finally { if (d != IntPtr.Zero) { XCloseDisplay(d); XSetErrorHandler(before); } }
    }

    public sealed record Output(bool Primary, int W, int H, int Hz, List<(int W, int H)> Modes);

    /// <summary>The monitors, the primary one first. Empty without X11.</summary>
    public static List<Output> Monitors() => With((d, root) =>
    {
        var list = new List<Output>();
        IntPtr resources = XRRGetScreenResourcesCurrent(d, root), monitors = XRRGetMonitors(d, root, true, out int count);
        try
        {
            if (monitors == IntPtr.Zero) return list;
            var modes = new Dictionary<nint, (int W, int H, int Hz)>();
            if (resources != IntPtr.Zero)
                for (int i = 0, n = Marshal.ReadInt32(resources, 48); i < n; i++)
                {
                    var m = Marshal.ReadIntPtr(resources, 56) + i * 80;
                    double clock = Marshal.ReadInt64(m, 16), total = (double)Marshal.ReadInt32(m, 32) * Marshal.ReadInt32(m, 48);
                    modes[Marshal.ReadIntPtr(m)] = (Marshal.ReadInt32(m, 8), Marshal.ReadInt32(m, 12), total > 0 ? (int)Math.Round(clock / total) : 60);
                }
            for (int i = 0; i < count; i++)
            {
                var m = monitors + i * 56;
                int hz = 60; var own = new List<(int, int)>();
                if (resources != IntPtr.Zero && Marshal.ReadInt32(m, 16) > 0 && XRRGetOutputInfo(d, resources, Marshal.ReadIntPtr(Marshal.ReadIntPtr(m, 48))) is var o && o != IntPtr.Zero)
                {
                    for (int k = 0, n = Marshal.ReadInt32(o, 80); k < n; k++)
                        if (modes.TryGetValue(Marshal.ReadIntPtr(Marshal.ReadIntPtr(o, 88), k * 8), out var mode)) own.Add((mode.W, mode.H));
                    if (Marshal.ReadIntPtr(o, 8) is var crtc && crtc != 0 && XRRGetCrtcInfo(d, resources, crtc) is var c && c != IntPtr.Zero)
                    {
                        if (modes.TryGetValue(Marshal.ReadIntPtr(c, 24), out var now)) hz = now.Hz;
                        XRRFreeCrtcInfo(c);
                    }
                    XRRFreeOutputInfo(o);
                }
                list.Add(new(Marshal.ReadInt32(m, 8) != 0, Marshal.ReadInt32(m, 28), Marshal.ReadInt32(m, 32), hz, own));
            }
        }
        finally { if (monitors != IntPtr.Zero) XRRFreeMonitors(monitors); if (resources != IntPtr.Zero) XRRFreeScreenResources(resources); }
        return list.OrderByDescending(m => m.Primary).ToList();
    }) ?? [];

    /// <summary>Whether a program has a window. Wine writes the program's file name into WM_CLASS. Null without X11.</summary>
    public static bool? HasWindow(params string[] programs) => With<bool?>((d, root) =>
    {
        foreach (var window in Longs(Property(d, root, "_NET_CLIENT_LIST")))
        {
            var names = Encoding.UTF8.GetString(Property(d, window, "WM_CLASS")).Split('\0');
            if (names.Any(n => programs.Contains(n, StringComparer.OrdinalIgnoreCase))) return true;
        }
        return false;
    });

    private static IEnumerable<nint> Longs(byte[] data) { for (int i = 0; i + 8 <= data.Length; i += 8) yield return (nint)BitConverter.ToInt64(data, i); }

    private static byte[] Property(IntPtr d, nint window, string name)
    {
        if (XGetWindowProperty(d, window, XInternAtom(d, name, false), 0, 4096, false, 0, out _, out int format, out nuint count, out _, out var data) != 0 || data == IntPtr.Zero) return [];
        var bytes = new byte[(int)count * (format == 32 ? 8 : format / 8)];      // "32 bits" are longs here
        Marshal.Copy(data, bytes, 0, bytes.Length);
        XFree(data);
        return bytes;
    }
}

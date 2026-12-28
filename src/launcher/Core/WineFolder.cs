using System.IO;

namespace SWGBModern.Core;

/// <summary>
/// Whether the game can run in a Wine folder, and a new one if it can't. Wine doesn't add its 32-bit part to a
/// folder that was made without it. Only the launcher's own folder is ever replaced: one that the player chose
/// with WINEPREFIX can hold other programs. What talks to Wine comes as parameters, so the tests need none.
/// </summary>
public static class WineFolder
{
    public static bool Made(string folder) => File.Exists(Path.Combine(folder, "system.reg"));

    /// <param name="players">The player chose this folder.</param>
    /// <param name="runs">Tries a 32-bit program in the folder.</param>
    /// <param name="make">Makes the folder and tries the same.</param>
    /// <param name="idle">Waits until no program uses the folder any more.</param>
    public static bool Check(string folder, bool players, Func<bool> runs, Func<bool> make, Action idle)
    {
        if (players)
        {
            bool there = Directory.Exists(folder);
            if (Made(folder) ? runs() : make()) return true;
            if (!there) Delete(folder, idle);                    // made just now. Kept, it would fail again after the missing part is installed
            return false;
        }
        Restore(folder, idle);
        if (!Made(folder))
        {
            if (make()) return true;
            Delete(folder, idle); return false;
        }
        if (runs()) return true;
        idle(); Directory.Move(folder, Aside(folder));
        bool works = false;
        try { works = make(); }
        finally { if (!works) Restore(folder, idle); }           // also when the player cancels
        if (works) Keep(Aside(folder), folder);
        return works;
    }

    /// <summary>Moves the launcher's own folder out of the way. It stays there until the next time.</summary>
    public static void PutAside(string folder, bool players, Action idle)
    {
        if (players) throw new InvalidOperationException("The Wine folder of the player is never replaced.");
        idle();
        if (Directory.Exists(folder)) Keep(folder, folder);
    }

    private static string Aside(string folder) => folder + ".before";

    private static void Keep(string from, string folder)
    {
        var old = folder + ".old";
        if (Directory.Exists(old)) Directory.Delete(old, true);
        Directory.Move(from, old);
    }

    /// <summary>Puts the folder back that Check moved, now or before the launcher was ended in the middle of it.</summary>
    private static void Restore(string folder, Action idle)
    {
        if (!Directory.Exists(Aside(folder))) return;
        Delete(folder, idle);
        Directory.Move(Aside(folder), folder);
    }

    private static void Delete(string folder, Action idle)
    {
        idle();
        if (Directory.Exists(folder)) Directory.Delete(folder, true);
    }
}

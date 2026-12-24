using System.IO;

namespace SWGBModern.Core;

/// <summary>
/// The game and its mods spell their files as they like ("Data", "DATA", "data"). Windows finds
/// them in any spelling, and so does the game under Wine. Linux itself does not, so there the
/// real spelling is looked up.
/// </summary>
public static class GamePath
{
    /// <summary>For Directory.EnumerateFiles: like the plain call, but in any spelling.</summary>
    public static readonly EnumerationOptions AnyCase = new() { MatchCasing = MatchCasing.CaseInsensitive, MatchType = MatchType.Win32, AttributesToSkip = 0, IgnoreInaccessible = false };

    /// <summary>The path in the spelling that exists. Parts that don't exist stay as given.</summary>
    public static string Of(string dir, params string[] parts)
    {
        var path = Path.Combine([dir, .. parts]);
        if (OperatingSystem.IsWindows() || Path.Exists(path)) return path;
        path = dir;
        foreach (var name in parts.SelectMany(p => p.Split('/', '\\')).Where(p => p.Length > 0))
        {
            var next = Path.Combine(path, name);
            if (!Path.Exists(next) && Directory.Exists(path))
                try { next = Directory.EnumerateFileSystemEntries(path).FirstOrDefault(e => Path.GetFileName(e).Equals(name, StringComparison.OrdinalIgnoreCase)) ?? next; }
                catch (Exception e) when (e is IOException or UnauthorizedAccessException) { }
            path = next;
        }
        return path;
    }
}

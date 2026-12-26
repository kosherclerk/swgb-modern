using System.IO;

namespace SWGBModern.Core;

public static class Unpacked
{
    /// <summary>The folder with the unpacked system libraries of this launcher, which .NET adds to its search path.</summary>
    public static string? Own => (AppContext.GetData("NATIVE_DLL_SEARCH_DIRECTORIES") as string)?.Split(Path.PathSeparator)
        .FirstOrDefault(d => d.Contains(Path.DirectorySeparatorChar + ".net" + Path.DirectorySeparatorChar + "SWGBModern" + Path.DirectorySeparatorChar));

    /// <summary>.NET unpacks every version into a folder of its own, %TEMP%\.net\SWGBModern\(id) or ~/.net/SWGBModern/(id), and never deletes one.
    /// own: that of this version. Anywhere else nothing is deleted.</summary>
    public static void DeleteOld(string own)
    {
        try
        {
            var mine = new DirectoryInfo(Path.TrimEndingDirectorySeparator(own));
            if (mine.Parent is not { Name: "SWGBModern", Parent.Name: ".net" } all) return;
            foreach (var d in all.GetDirectories())
                if (d.Name != mine.Name) try { d.Delete(true); } catch (Exception e) when (e is IOException or UnauthorizedAccessException) { }
        }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException) { }
    }
}

using System.IO;

namespace SWGBModern.Core;

public static class Unpacked
{
    /// <summary>.NET unpacks every version into a folder of its own, %TEMP%\.net\SWGBModern\(id), and never deletes one.
    /// own: that of this version. Anywhere else nothing is deleted.</summary>
    public static void DeleteOld(string own)
    {
        try
        {
            var mine = new DirectoryInfo(own.TrimEnd('\\'));
            if (mine.Parent is not { Name: "SWGBModern", Parent.Name: ".net" } all) return;
            foreach (var d in all.GetDirectories())
                if (d.Name != mine.Name) try { d.Delete(true); } catch (Exception e) when (e is IOException or UnauthorizedAccessException) { }
        }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException) { }
    }
}

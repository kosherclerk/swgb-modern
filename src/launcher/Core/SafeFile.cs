using System.IO;
using System.Text;

namespace SWGBModern.Core;

public static class SafeFile
{
    /// <summary>
    /// Writes beside the file and swaps it in: a full disk, a crash or a power cut
    /// leaves the old file, not half of a new one, and the running game never
    /// reads a settings file that is only partly written.
    /// </summary>
    public static void WriteText(string path, string text) => WriteBytes(path, new UTF8Encoding(false).GetBytes(text));

    /// <summary>tries: more than one for a file that a virus scanner or the game that just ended may still hold.</summary>
    public static void WriteBytes(string path, byte[] bytes, int tries = 1)
    {
        var temp = path + ".new";
        try
        {
            File.WriteAllBytes(temp, bytes);
            for (int i = 1; ; i++)
            {
                try { File.Move(temp, path, true); return; }
                catch (Exception e) when (i < tries && e is IOException or UnauthorizedAccessException) { Thread.Sleep(300); }
            }
        }
        catch { try { File.Delete(temp); } catch { } throw; }
    }
}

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

    public static void WriteBytes(string path, byte[] bytes)
    {
        var temp = path + ".new";
        try
        {
            File.WriteAllBytes(temp, bytes);
            File.Move(temp, path, true);
        }
        catch { try { File.Delete(temp); } catch { } throw; }
    }
}

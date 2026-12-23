using System.IO;
using System.Text;

namespace SWGBModern.Core;

/// <summary>
/// GOG's win32.dll plays the CD music from files; Clone Campaigns and Expanding Fronts
/// load it, the base game does not. Its version of 2014 hands all other functions on to
/// "system32\\winmm", a name with a folder. Windows 10 and 11 can loop forever over such
/// a name while they load the program: no window, one core busy. The version of 2015
/// does not do this. The old file stays as it is: the launcher starts a copy of the
/// program that loads a corrected file under another name (Installer.Program).
/// </summary>
public static class CdMusicFile
{
    public const string Name = "win32.dll";
    /// <summary>The corrected file. As long as the old name, which it replaces in the copy of the program; audiofix.cpp knows it too.</summary>
    public const string OwnName = "swgbm.dll";

    /// <summary>The folder for the manifest beside the program, see Installer.RedirectMusicFile.</summary>
    public const string Assembly = "SWGBModern.Music";
    private const string Head = "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\r\n<assembly xmlns=\"urn:schemas-microsoft-com:asm.v1\" manifestVersion=\"1.0\">";
    private const string Identity = "<assemblyIdentity type=\"win32\" name=\"" + Assembly + "\" version=\"1.0.0.0\" processorArchitecture=\"x86\"/>";
    public const string AssemblyManifest = Head + Identity + "<file name=\"" + Name + "\"/></assembly>\r\n";
    public const string ProgramManifest = Head + "<dependency><dependentAssembly>" + Identity + "</dependentAssembly></dependency></assembly>\r\n";

    /// <summary>Makes a program load the corrected file. False if it does not name the old one exactly once.</summary>
    public static bool Rename(byte[] program)
    {
        ReadOnlySpan<byte> old = "WIN32.dll\0"u8;
        int at = program.AsSpan().IndexOf(old);
        if (at < 0 || program.AsSpan(at + old.Length).IndexOf(old) >= 0) return false;
        Encoding.ASCII.GetBytes(OwnName).CopyTo(program, at);
        return true;
    }

    /// <summary>The same file with the folder left out ("winmm"), or null if there is nothing to change.</summary>
    public static byte[]? Fixed(byte[] file)
    {
        var data = (byte[])file.Clone();
        bool changed = false;
        try
        {
            int U(int at) => BitConverter.ToInt32(data, at);
            int pe = U(0x3C);
            if (U(pe) != 0x4550 || BitConverter.ToUInt16(data, pe + 24) != 0x10B) return null;     // 32-bit programs only
            int sections = BitConverter.ToUInt16(data, pe + 6), table = pe + 24 + BitConverter.ToUInt16(data, pe + 20);
            int At(int rva)
            {
                for (int i = 0, s = table; i < sections; i++, s += 40)
                    if (rva >= U(s + 12) && rva - U(s + 12) < U(s + 16)) return rva - U(s + 12) + U(s + 20);
                throw new InvalidDataException();
            }
            int exports = U(pe + 120), size = U(pe + 124);
            if (exports == 0) return null;
            int count = U(At(exports) + 20), functions = At(U(At(exports) + 28));
            for (int i = 0; i < count; i++)
            {
                int rva = U(functions + i * 4);
                if (rva < exports || rva >= exports + size) continue;       // a function of its own, not one handed on
                int start = At(rva), end = Array.IndexOf(data, (byte)0, start);
                int folder = Encoding.ASCII.GetString(data, start, end - start).LastIndexOf('\\') + 1;
                if (folder == 0) continue;
                BitConverter.GetBytes(rva + folder).CopyTo(data, functions + i * 4);     // the name begins behind the folder
                changed = true;
            }
        }
        catch (Exception e) when (e is InvalidDataException or ArgumentException or IndexOutOfRangeException) { return null; }
        return changed ? data : null;
    }

    public static byte[]? FixedIn(string gameDir)
    {
        var file = Path.Combine(gameDir, Name);
        return File.Exists(file) ? Fixed(File.ReadAllBytes(file)) : null;
    }
}

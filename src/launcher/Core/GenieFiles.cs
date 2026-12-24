using System.IO;
using System.IO.Compression;
using System.Security.Cryptography;
using System.Text;

namespace SWGBModern.Core;

/// <summary>
/// Checks the game's data files before they are used. Mods for Age of Empires II
/// use the same file names and a very similar format, and an interrupted
/// download looks fine from outside: the game just crashes with either.
/// Format notes: https://rtsmuseum.com/docs/en/swgb-formats
/// </summary>
public static class GenieFiles
{
    /// <summary>What is wrong with the file, or null if nothing is (or it is of another kind).</summary>
    public static string? Problem(string path)
    {
        try
        {
            var name = Path.GetFileName(path);
            if (name.EndsWith(".drs", StringComparison.OrdinalIgnoreCase)) return DrsProblem(path);
            if (name.StartsWith("genie", StringComparison.OrdinalIgnoreCase) && name.EndsWith(".dat", StringComparison.OrdinalIgnoreCase)) return DatProblem(path);
            return null;
        }
        catch (Exception e) when (e is IOException or InvalidDataException or UnauthorizedAccessException) { return T("cannot be read"); }
    }

    // 60 bytes copyright, "1.00", "swbg" + 8 zeros, table count, offset of the
    // first file; per table: extension, offset, count; per file: id, offset, size.
    private static string? DrsProblem(string path)
    {
        using var f = File.OpenRead(path);
        using var r = new BinaryReader(f);
        if (f.Length < 84) return T("is not complete");
        var head = r.ReadBytes(76);
        if (Encoding.ASCII.GetString(head, 64, 4) != "swbg")
            return Encoding.ASCII.GetString(head, 40, 9) == "1.00tribe" ? T("is for Age of Empires II, not for this game") : T("is not a Galactic Battlegrounds archive");
        uint tables = r.ReadUInt32();
        r.ReadUInt32();
        if (tables is 0 or > 16) return T("is damaged");
        for (uint t = 0; t < tables; t++)
        {
            f.Position = 84 + t * 12 + 4;
            if (f.Position + 8 > f.Length) return T("is not complete");
            uint at = r.ReadUInt32(), count = r.ReadUInt32();
            if (at + (long)count * 12 > f.Length) return T("is not complete");
            f.Position = at;
            for (uint i = 0; i < count; i++)
            {
                r.ReadUInt32();
                long start = r.ReadUInt32(), size = r.ReadUInt32();
                if (start + size > f.Length) return T("is not complete");
            }
        }
        return null;
    }

    private static string? DatProblem(string path)
    {
        using var f = File.OpenRead(path);
        using var z = new DeflateStream(f, CompressionMode.Decompress);
        var ver = new byte[8];
        z.ReadExactly(ver);
        var s = Encoding.ASCII.GetString(ver).TrimEnd('\0');
        return s == "VER 5.9" ? null : s.StartsWith("VER ") ? F($"is for another game ({s})") : T("is damaged");
    }

    /// <summary>
    /// A short code of the rules a version plays by (units, costs, AI and map
    /// data). Multiplayer runs the same simulation on every computer, so all
    /// players must have the same one or the game goes out of sync.
    /// </summary>
    public static string RulesCode(string gameDir, GameVariant variant)
    {
        string[] names = variant switch
        {
            GameVariant.BaseGame => ["genie.dat", "gamedata.drs"],
            GameVariant.CloneCampaigns => ["genie_x1.dat", "gamedata.drs", "gamedata_x1.drs"],
            _ => ["genie_x2.dat", "gamedata.drs", "gamedata_x1.drs", "gamedata_x2.drs"],
        };
        using var sha = IncrementalHash.CreateHash(HashAlgorithmName.SHA256);
        foreach (var n in names)
        {
            var p = Path.Combine(gameDir, "Data", n);
            sha.AppendData(Encoding.ASCII.GetBytes(n + "\n"));
            if (!File.Exists(p)) continue;
            using Stream f = File.OpenRead(p);
            try
            {
                // what the file says, not how a tool packed it
                using Stream s = n.EndsWith(".dat") ? new DeflateStream(f, CompressionMode.Decompress) : f;
                sha.AppendData(SHA256.HashData(s));
            }
            catch (InvalidDataException) { sha.AppendData("damaged"u8); }
        }
        var h = Convert.ToHexString(sha.GetHashAndReset());
        return h[..4] + "-" + h[4..8];
    }
}

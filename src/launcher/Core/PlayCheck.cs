using System.IO;
using System.IO.Compression;
using System.Security.Cryptography;
using System.Text;
using System.Text.RegularExpressions;

namespace SWGBModern.Core;

/// <summary>
/// Everything that must be the same for all players of a network game, as one
/// line of text to send to each other: SWGBM1-CC-(6 digits for each part)-(check
/// digits). Every PC runs the same simulation, so a difference in the program or
/// its data ends in "out of sync". Holds nothing about the player or the PC.
/// </summary>
public sealed record PlayCheck(GameVariant Variant, IReadOnlyList<string> Parts)
{
    private const string Missing = "000000";
    private static readonly Dictionary<GameVariant, string> Short = new() { [GameVariant.CloneCampaigns] = "CC", [GameVariant.BaseGame] = "GB", [GameVariant.ExpandingFronts] = "EF" };

    // The program's code, then files in Data, then for EF the DLL that holds most of its changes.
    private static string[] Files(GameVariant v) => v switch
    {
        GameVariant.BaseGame => ["Battlegrounds.exe", "genie.dat", "gamedata.drs"],
        GameVariant.CloneCampaigns => ["battlegrounds_x1.exe", "genie_x1.dat", "gamedata.drs", "gamedata_x1.drs"],
        _ => ["battlegrounds_x2.exe", "genie_x2.dat", "gamedata.drs", "gamedata_x1.drs", "gamedata_x2.drs", "efpatch.dll"],
    };

    // The files of the GOG release, to say whose are changed.
    private static readonly Dictionary<string, string> Originals = new() { ["genie.dat"] = "17F98F", ["genie_x1.dat"] = "3CC544", ["gamedata.drs"] = "CB64DC", ["gamedata_x1.drs"] = "7B34F1" };

    // The code of Steam's programs is encrypted in the file. Once started it is the same as GOG's.
    private static readonly Dictionary<string, string> SameCode = new() { ["4593A0"] = "DE798A", ["79C4AA"] = "35DD18" };

    public static PlayCheck Of(string gameDir, GameVariant variant) => new(variant, Files(variant).Select(n =>
    {
        var path = Path.Combine(gameDir, n.EndsWith(".dat") || n.EndsWith(".drs") ? "Data" : "", n);
        if (!File.Exists(path)) return Missing;
        var hash = n.EndsWith(".exe") ? SHA256.HashData(Code(path)) : n.EndsWith(".dat") ? Unpacked(path) : Whole(path);
        var part = Convert.ToHexString(hash)[..6];
        return n.EndsWith(".exe") ? SameCode.GetValueOrDefault(part, part) : part;
    }).ToList());

    private static byte[] Whole(string path) { using var f = File.OpenRead(path); return SHA256.HashData(f); }

    // what the file says, not how a tool packed it
    private static byte[] Unpacked(string path)
    {
        try { using var s = new DeflateStream(File.OpenRead(path), CompressionMode.Decompress); return SHA256.HashData(s); }
        catch (InvalidDataException) { return Whole(path); }
    }

    // Only the first section, the program's code: icons, signatures and the 4 GB flag make no difference.
    private static byte[] Code(string path)
    {
        var b = File.ReadAllBytes(path);
        try
        {
            int pe = BitConverter.ToInt32(b, 0x3C), section = pe + 24 + BitConverter.ToUInt16(b, pe + 20);
            return b.AsSpan(BitConverter.ToInt32(b, section + 20), BitConverter.ToInt32(b, section + 16)).ToArray();
        }
        catch (Exception e) when (e is ArgumentException or IndexOutOfRangeException) { return b; }
    }

    public override string ToString()
    {
        var text = $"SWGBM1-{Short[Variant]}-{string.Concat(Parts)}";
        return text + "-" + Digits(text);
    }

    private static string Digits(string text) => Convert.ToHexString(SHA256.HashData(Encoding.ASCII.GetBytes(text)))[..4];

    /// <summary>Finds the code in a pasted message. Null if there is none; an error text if it is not complete.</summary>
    public static PlayCheck? Read(string message, out string? problem)
    {
        problem = null;
        var m = Regex.Match(Regex.Replace(message, @"\s+", "").ToUpperInvariant(), @"SWGBM(\d+)-([A-Z]{2})-([0-9A-F]+)-([0-9A-F]{4})");
        if (!m.Success)
        {
            if (message.Trim() != "") problem = T("This isn't a complete code. Copy the whole line that starts with SWGBM.");
            return null;
        }
        var variant = Short.FirstOrDefault(s => s.Value == m.Groups[2].Value);
        if (m.Groups[1].Value != "1" || variant.Value == null) { problem = T("This code comes from another version of SWGB Modern. Both players need the same version to compare."); return null; }
        var parts = m.Groups[3].Value.Chunk(6).Select(c => new string(c)).ToList();
        if (Digits($"SWGBM1-{m.Groups[2].Value}-{m.Groups[3].Value}") != m.Groups[4].Value || parts.Count != Files(variant.Key).Length)
        {
            problem = T("This code is incomplete or has a typo. Copy it again.");
            return null;
        }
        return new PlayCheck(variant.Key, parts);
    }

    /// <summary>What keeps the two from playing together, in words. Empty: nothing.</summary>
    public List<string> Differences(PlayCheck other)
    {
        if (Variant != other.Variant)
            return [F($"You selected {GameExecutable.VariantName(Variant)}, but the other player uses {GameExecutable.VariantName(other.Variant)}. All players need the same game.")];
        var list = new List<string>();
        var files = Files(Variant);
        for (int i = 0; i < files.Length; i++)
        {
            string mine = Parts[i], theirs = other.Parts[i], n = files[i];
            if (mine == theirs) continue;
            var what = n switch
            {
                "efpatch.dll" => T("Your versions of Expanding Fronts are different"),
                _ when n.EndsWith(".exe") => T("Your game programs are different, usually because one of you has another version of the game"),
                _ when n.EndsWith(".dat") => F($"The units and rules are different ({n})"),
                _ => F($"The AI and map data is different ({n})"),
            };
            Originals.TryGetValue(n, out var original);
            var who = mine == Missing ? T(" The file is missing on your PC.") : theirs == Missing ? T(" The file is missing on the other PC.")
                : original == null || (mine != original && theirs != original) ? ""
                : mine == original ? T(" Yours is the original file, the other player's is changed.") : T(" The other player has the original file, yours is changed.");
            list.Add(what + "." + who);
        }
        return list;
    }
}

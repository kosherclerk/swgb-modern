using System.IO;
using System.IO.Compression;
using System.Text;

namespace SWGBModern.Core;

/// <summary>A command and its key. Name: number of its text in the game's language files, below 0 for an unused entry.</summary>
public sealed class Hotkey
{
    public int Key;                          // Windows key code, 251-255 for mouse buttons and wheel, 0 for none
    public int Name;
    public bool Ctrl, Alt, Shift;
    public byte Rest;
    public bool SameKey(Hotkey o) => Key != 0 && Key == o.Key && Ctrl == o.Ctrl && Alt == o.Alt && Shift == o.Shift;
    public void Take(Hotkey o) => (Key, Ctrl, Alt, Shift) = (o.Key, o.Ctrl, o.Alt, o.Shift);
}

/// <summary>
/// The game's hotkey file, which its own Options > Hotkeys screen writes too:
/// player1.hki in the game folder, player1.hk2 for Expanding Fronts. Compressed
/// (deflate), then: version 1.0, number of groups, and for each group the number
/// of hotkeys and 12 bytes for each.
/// </summary>
public sealed class Hotkeys
{
    private float _version = 1;
    public List<List<Hotkey>> Groups { get; } = new();

    /// <summary>The player's file, or the game's defaults if there is none. Groups and hotkeys an older file lacks come from the defaults.</summary>
    public static Hotkeys Load(string path, GameVariant variant)
    {
        var all = Default(variant);
        if (!File.Exists(path)) return all;
        var own = Read(File.ReadAllBytes(path));
        for (int g = own.Groups.Count; g < all.Groups.Count; g++) own.Groups.Add(all.Groups[g]);
        for (int g = 0; g < all.Groups.Count; g++) own.Groups[g].AddRange(all.Groups[g].Skip(own.Groups[g].Count));
        return own;
    }

    public static Hotkeys Default(GameVariant variant) => Read(Convert.FromBase64String(variant switch
    {
        GameVariant.CloneCampaigns => CloneCampaigns, GameVariant.BaseGame => BaseGame, _ => ExpandingFronts,
    }));

    private static Hotkeys Read(byte[] file)
    {
        try
        {
            using var r = new BinaryReader(new DeflateStream(new MemoryStream(file), CompressionMode.Decompress));
            var h = new Hotkeys { _version = r.ReadSingle() };
            int groups = r.ReadInt32();
            if (groups is < 1 or > 100) throw new InvalidDataException(T("This is not a hotkey file."));
            for (int g = 0; g < groups; g++)
            {
                int n = r.ReadInt32();
                if (n is < 0 or > 1000) throw new InvalidDataException(T("The hotkey file is damaged."));
                var list = new List<Hotkey>(n);
                for (int i = 0; i < n; i++)
                    list.Add(new Hotkey { Key = r.ReadInt32(), Name = r.ReadInt32(), Ctrl = r.ReadByte() != 0, Alt = r.ReadByte() != 0, Shift = r.ReadByte() != 0, Rest = r.ReadByte() });
                h.Groups.Add(list);
            }
            return h;
        }
        catch (EndOfStreamException) { throw new InvalidDataException(T("The hotkey file is damaged.")); }
    }

    public void Save(string path)
    {
        var m = new MemoryStream();
        using (var w = new BinaryWriter(new DeflateStream(m, CompressionLevel.Optimal, true)))
        {
            w.Write(_version); w.Write(Groups.Count);
            foreach (var g in Groups)
            {
                w.Write(g.Count);
                foreach (var k in g) { w.Write(k.Key); w.Write(k.Name); w.Write(k.Ctrl); w.Write(k.Alt); w.Write(k.Shift); w.Write(k.Rest); }
            }
        }
        SafeFile.WriteBytes(path, m.ToArray());
    }

    /// <summary>The hotkey files of a game folder, one for each player. The first is there even before the game has made it.</summary>
    public static List<(string Label, string Path)> Players(string dir, GameVariant variant)
    {
        var extension = variant == GameVariant.ExpandingFronts ? ".hk2" : ".hki";
        var numbers = Directory.EnumerateFiles(dir, "player*" + extension, GamePath.AnyCase)
            .Select(f => int.TryParse(Path.GetFileNameWithoutExtension(f)["player".Length..], out var n) ? n : 0).Where(n => n > 0).Append(1).Distinct().Order();
        var only = OnlyPlayer(GamePath.Of(dir, variant == GameVariant.BaseGame ? "player.nfx" : "player.nf1"));
        return numbers.Select(n => (only.Number == n ? F($"{only.Name} (player {n})") : F($"Player {n}"), GamePath.Of(dir, $"player{n}{extension}"))).ToList();
    }

    // The list of players: "1.06", a number, how many, which one, then for each its
    // number, its name and settings of varying size. So only one player's name can be read.
    private static (int Number, string Name) OnlyPlayer(string path)
    {
        try
        {
            using var r = new BinaryReader(new DeflateStream(File.OpenRead(path), CompressionMode.Decompress));
            r.ReadInt64();
            if (r.ReadInt32() != 1) return default;
            r.ReadInt32();
            int number = r.ReadInt32();
            var name = new List<byte>();
            for (byte b; name.Count < 60 && (b = r.ReadByte()) != 0;) name.Add(b);
            return name.Count == 0 ? default : (number, Encoding.Latin1.GetString(name.ToArray()));
        }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException or InvalidDataException) { return default; }
    }

    // As the game's own files were with nothing changed.
    private const string BaseGame =
            "3ZRbT1NBFIUPclVRxKjRNzGIt8RnNSqIgHBGLAiWUhBvEG7R0BahtqCof8voD1Oja8FqZtmAryY2WZ3vnDN7z96z90yS7PR2JklyAuqHjodk95eFOsSPobNi/n7hV88T9KE5D6Fz4jHoivgJdFU8DZ" +
            "0W34fOiB9AA+keX4duiEegW+JJ6JTmP4LaQ5xzUHz/Kx+DbmpfVqHb4tfQHfFXKCP+btzN+oh/Gp+HxsXDrL/4hzHrPQFuwNjFmuj9BdZZXGItrZ8Gw9581m9IPMqai7nWsJj9MSKmu1Q8BQXxEHtN" +
            "zB4dFRf4vE+/Vtjjiu0LtJXGOTWmz2nawtEAhrx8ZqAZMft11vip5jOGOTH78pn4oNrR/8t95nCteb3nXi2IixiqyqsKbduZ2dGcNgzv9b4MfRQzvQ/ibzw3lnuNGXO/8rpHWY0+yz/viHG9551xEb" +
            "or+0tQr7gH6hNfpq/07/fHv+IO5sNzpL1hf3WLuQdlxZ1nrno/yD/r6x67x9pCvKMOBzsrYtY8Z3U7JOa+XrP7tjPEfjwpzkGbiqdVsVb1zBw20hh3i639znJotrgrafTbGqJf2h8x+6O2Nw22B02W" +
            "U1+IcTSGuF6XuFl+36Qx303zu2XrFdLotyhuke8F+zZvd1HJzu+Y1S9ja5TFjfo2Y/Z58zsrbpK/OdvXVzbvudm/MBvOW7dvU2aTtThz6Z/xrJnNotks181btbO0YjZL4tr5zSrf9rqe514sWr2WrK" +
            "bL1ncrVsc168GCmEPR9rpk/bAu5t3xVsx7bcNqsNubZl+xtT+FmAuft5Xbbw==";
    private const string CloneCampaigns =
            "3ZTpT1NBFMUfsooguBH9JoZFMfGzO4i0tDNCWbSUgrhB2KKhLUJtQVH/LaN/mBq9B04zhxfgq4lNTt+vr3Pv3G0mivYGL0RR1GkaNp310f4na+ogT5kuk/H5Y584T8MH1zwxXSFPmG6Qn5kGyLOmS+" +
            "THpi7yqGnEHfAt021y2nSX/NR0kevHTW1kd0J8/yu3m+4w8XXTffJb0wPyd1OG/FO4B/0h/xa+apokp9B/8i9h9HvauM6e3egJ319Dn8kl9FLmKeEP1qN/SfIYek7GXiky5iNNhjtHnjF5chKzRsaM" +
            "jpEL+H3EvFYw44ztm2nHhTU1hs9Z2JqjEXvk6TNjmiNjXueFn3M9YlggYy5fkI/rHfy/PmIN9lrke9RqiVy0R5V5VU27cmb2uKbFHh/5vmz6LGfjE/kHzo3kXmPEPMy8HkHSo6/0jztiku9xth1nAP" +
            "dHr+khffWbBsl9piHydfh1J98l/4o7kBvOFOuEWeshox5lxp1HrnyfwJfMeJ/caS0+3FenvZwbMvqfkx6eIqPGN+XuPefDbJ4n50zbjKeZsVb5GzlsuRB3k+z9QXJolLgrLvht9sEv7FvF/ozUpk5q" +
            "0CA5DfkQR70P+3WTG+n3nQv5bovfHdmv4ILfIrmJvpfkv0W5l0pyliekfxnZo0xu4H9zYp8Xv/Mu1Cjpgg18L0iN34jNS/H1yh3eZ1P+mxGbrMScI9fTZkNslsVmNbZuXc7VmtiskGvnOsvc22Lzj7" +
            "osS+9WpL+rMoNr0tMNmccCGY+i1L0ks7FJxp3ynoz7bkv6sT+nYl8R+y8Sxz3JC793Y3kmYvUZlZqkpI5p8l8=";
    private const string ExpandingFronts =
            "3ZZJT1RBFIVf00A3g8wgqDFiEKfEtTOIzdD1ZBJlFgdAQKJhbqRBGVYuXftXjP4CfpED3tMcrNME2ZLYyeF9/brqVt2hbhEEm01VQRCUm1pMJWGQ+fSbSsmPTbVkfPbsc5j7TGUc88hUR+4xXSU/NV" +
            "0jD5mqyQ9NNeR2U8Lt8w3TTXLSdJv8xFTF8V2m4tCP/10GigTjx+z1f+VTpluM0azpLvmt6R75m6mb/EO4Abki/xK+YOold6AWyD+Fkfs+h6gHQT3yw/cXkXPyIvIqtdUa7o9HLtvIncg/GWt1kFEr" +
            "STLMOfKAKSS3oe7IqNdO8jy+H1G7a6h37u2rad35MQcMm0NhppyChD2GabPbNEJG7Y4KP+N47GGMjBp9Tv5X7mD/1RFjsNYE3yNWk+QFe6TpV9q0Iednk2Pi9vjA96umLTLc+0j+jjMkvh8w9txCvx" +
            "5AkqMd2ke/6OV7nHPn/m7/xM8C6nyPvQD5zTQ4Y9RVhIw955SDIhlfomTUcy4ZMc8jow7zyYhDjIyQxcmwX0BG3ArJyG8RGbVRTMb5umS6z7hfNjWRG03N5CvIgTu+B58Uz6H30B+ctxIyarSUjPNf" +
            "Rl5COsjLxhXkFeNKcgo9ngz71cwZ7NeQYf80GfZrybBfR4b9M2TYP0uG/XPkCtQxfOCZQF9pICOHq4z7MHLF9634I/2sUe6yeOjvqYJQeiQZtTAo5zWHjBq8Lndueej7UAV50JRy/g59Xe3P66dKf8" +
            "/G+D5Gf9KcAz9XnPctX/b3XvzME9/WnF87xvcFnF8o84skfhGJU6743Rz6fURDv169+L0b9bH8ktjnPK73zvlYpWS9ddnHvPPrLZDjXHNSfpuQ+2tRen6P5L5b1lgVn0YSfr+p89l7HBG7w7LeqPO2" +
            "JhJ+vV02zVx+H5P8jMv8F2L3pctec0l+G5A5/eLXoKz/metHOX9O5k/J/BmXPW5Wxk3LuC72hByO65c8t/G34kN9A/uYknHTEt8Zqf03Uidzcg7myXgsSM4Wpd6WyOjXy2TcqSuhj3mm9mX+mszfln" +
            "3ccd5HfN+Q/0e3yQf3Zavz9vG9XeLWIXFLSk5cwttHX9gS+zvkPw==";
}

/// <summary>The names of hotkeys and their groups, in the game's own language.</summary>
public sealed class HotkeyNames
{
    private readonly List<StringTable> _files = new();
    private static readonly int[] GroupNames = { 20000, 20001, 20002, 20003, 20016, 20017, 20004, 20007, 20008, 20009, 20010, 20011, 20012, 20013, 20014, 20015, 20005, 20018, 20019, 20020 };

    public HotkeyNames(string dir, GameVariant variant)
    {
        var files = new List<string> { "language.dll" };
        if (variant != GameVariant.BaseGame) files.Insert(0, "language_x1.dll");
        if (variant == GameVariant.ExpandingFronts) { files.Insert(0, "language_x2.dll"); files.Add("efpatch.dll"); }
        foreach (var f in files.Select(f => GamePath.Of(dir, f)).Where(File.Exists)) _files.Add(new StringTable(File.ReadAllBytes(f)));
    }

    private string? Text(int id) => _files.Select(f => f.Text(id)).FirstOrDefault(t => !string.IsNullOrEmpty(t));

    public string Command(Hotkey k) => Text(k.Name) ?? F($"Command {k.Name}");
    public string Group(int g) => (g < GroupNames.Length ? Text(GroupNames[g]) : null) ?? F($"Group {g + 1}");
}

/// <summary>Reads the texts of a DLL without loading it, so it works on Linux too. They lie in blocks of 16, each a length and UTF-16.</summary>
public sealed class StringTable
{
    private const int Strings = 6;       // RT_STRING
    private readonly byte[] _file;
    private readonly Dictionary<int, int> _blocks = new();     // number -> place in the file

    public StringTable(byte[] file)
    {
        _file = file;
        try
        {
            int pe = U(0x3C), sections = BitConverter.ToUInt16(file, pe + 6), optional = pe + 24, table = optional + BitConverter.ToUInt16(file, pe + 20);
            int resources = U(optional + (BitConverter.ToUInt16(file, optional) == 0x20B ? 112 : 96) + 16);       // the third directory
            if (U(pe) != 0x4550 || resources == 0) return;
            int At(int rva)
            {
                for (int i = 0, s = table; i < sections; i++, s += 40)
                    if (rva >= U(s + 12) && rva - U(s + 12) < U(s + 16)) return rva - U(s + 12) + U(s + 20);
                throw new InvalidDataException();
            }
            int root = At(resources);
            // three levels: kind, number, language; the highest bit marks a folder
            IEnumerable<(int Id, int To)> Folder(int at)
            {
                int n = BitConverter.ToUInt16(file, at + 12) + BitConverter.ToUInt16(file, at + 14);
                for (int i = 0; i < n; i++) yield return (U(at + 16 + i * 8), root + (U(at + 20 + i * 8) & 0x7FFFFFFF));
            }
            foreach (var kind in Folder(root).Where(k => k.Id == Strings))
                foreach (var block in Folder(kind.To))
                    foreach (var language in Folder(block.To).Take(1)) _blocks[block.Id] = At(U(language.To));
        }
        catch (Exception e) when (e is InvalidDataException or ArgumentException or IndexOutOfRangeException) { }      // damaged: without texts
    }

    private int U(int at) => BitConverter.ToInt32(_file, at);

    public string? Text(int id)
    {
        if (!_blocks.TryGetValue(id / 16 + 1, out int at)) return null;
        try
        {
            for (int i = 0; i < id % 16; i++) at += 2 + 2 * BitConverter.ToUInt16(_file, at);
            return Encoding.Unicode.GetString(_file, at + 2, 2 * BitConverter.ToUInt16(_file, at));
        }
        catch (ArgumentException) { return null; }
    }
}

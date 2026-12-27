using System.Buffers.Binary;
using System.IO;
using System.IO.Compression;
using System.Text;

namespace SWGBModern.Core;

/// <summary>
/// Reads Microsoft's cabinet files, also inside a self-extracting program. Only for the Linux setup:
/// cabextract is often not installed there, and Wine's own tools can't take single files out.
/// Compression: none, MSZIP and LZX.
/// </summary>
public static class Cabinet
{
    private const int FrameSize = 0x8000;

    /// <summary>The files whose names are wanted (compared in lower case, without folders). Files that aren't there are missing in the result.</summary>
    public static Dictionary<string, byte[]> Extract(byte[] data, IReadOnlyCollection<string> wanted)
    {
        try
        {
            for (int at = 0; (at = Find(data, at)) >= 0; at += 4)
                if (Read(data.AsSpan(at), wanted) is { Count: > 0 } found) return found;
        }
        catch (Exception e) when (e is ArgumentException or IndexOutOfRangeException or EndOfStreamException or OverflowException) { throw new InvalidDataException("a damaged cabinet", e); }
        return [];
    }

    // a self-extracting program has its cabinet somewhere behind its code
    private static int Find(byte[] data, int from)
    {
        while (from < data.Length)
        {
            int i = data.AsSpan(from).IndexOf("MSCF\0\0\0\0"u8);
            if (i < 0 || from + i + 36 > data.Length) return -1;
            from += i;
            var h = data.AsSpan(from);
            if (h[24] == 3 && h[25] == 1 && U32(h, 8) <= h.Length && U32(h, 16) < U32(h, 8)) return from;     // version 1.3, and it fits
            from += 4;
        }
        return -1;
    }

    private static uint U32(ReadOnlySpan<byte> s, int at) => BinaryPrimitives.ReadUInt32LittleEndian(s[at..]);
    private static int U16(ReadOnlySpan<byte> s, int at) => BinaryPrimitives.ReadUInt16LittleEndian(s[at..]);

    private static Dictionary<string, byte[]> Read(ReadOnlySpan<byte> cab, IReadOnlyCollection<string> wanted)
    {
        int folders = U16(cab, 26), files = U16(cab, 28), flags = U16(cab, 30), at = 36, moreFolder = 0, moreData = 0;
        if ((flags & 4) != 0) { moreFolder = cab[38]; moreData = cab[39]; at = 40 + U16(cab, 36); }
        if ((flags & 3) != 0) throw new InvalidDataException("a cabinet in several parts");
        var folder = new (int Start, int Blocks, int Kind)[folders];
        for (int i = 0; i < folders; i++, at += 8 + moreFolder) folder[i] = ((int)U32(cab, at), U16(cab, at + 4), U16(cab, at + 6));
        var take = new List<(string Name, int Folder, int Start, int Size)>();
        at = (int)U32(cab, 16);
        for (int i = 0; i < files; i++)
        {
            var name = cab[(at + 16)..]; name = name[..name.IndexOf((byte)0)];
            var plain = Encoding.Latin1.GetString(name).Replace('\\', '/').ToLowerInvariant();
            plain = plain[(plain.LastIndexOf('/') + 1)..];
            if (wanted.Contains(plain)) take.Add((plain, U16(cab, at + 8), checked((int)U32(cab, at + 4)), checked((int)U32(cab, at))));
            at += 17 + name.Length;
        }
        var found = new Dictionary<string, byte[]>();
        foreach (var of in take.GroupBy(f => f.Folder))
        {
            var (start, blocks, kind) = folder[of.Key];
            var all = Unpack(cab, start, blocks, kind, moreData, of.Max(f => f.Start + f.Size));
            foreach (var f in of) found[f.Name] = all.AsSpan(f.Start, f.Size).ToArray();
        }
        return found;
    }

    /// <summary>The first `need` bytes of a folder: its files one after another.</summary>
    private static byte[] Unpack(ReadOnlySpan<byte> cab, int at, int blocks, int kind, int moreData, int need)
    {
        var result = new byte[need + FrameSize];
        int done = 0;
        var lzx = (kind & 15) == 3 ? new Lzx((kind >> 8) & 31) : null;
        for (int b = 0; b < blocks && done < need; b++)
        {
            int packed = U16(cab, at + 4), size = U16(cab, at + 6);
            if (size > FrameSize) throw new InvalidDataException("a damaged cabinet");
            var data = cab.Slice(at + 8 + moreData, packed);
            var to = result.AsSpan(done, size);
            switch (kind & 15)
            {
                case 0: data[..size].CopyTo(to); break;
                case 1: Inflate(data, result.AsSpan(Math.Max(0, done - FrameSize), Math.Min(done, FrameSize)), to); break;
                case 3: lzx!.Frame(data, to); break;
                default: throw new InvalidDataException($"cabinet compression {kind & 15} isn't supported");
            }
            done += size;
            at += 8 + moreData + packed;
        }
        return done >= need ? result : throw new InvalidDataException("a cabinet that ends too early");
    }

    /// <summary>MSZIP: "CK" and a deflate stream that can point back into the 32 KB before it. A block of those, stored, goes first.</summary>
    private static void Inflate(ReadOnlySpan<byte> data, ReadOnlySpan<byte> before, Span<byte> to)
    {
        if (data.Length < 2 || data[0] != 'C' || data[1] != 'K') throw new InvalidDataException("a damaged cabinet");
        using var s = new MemoryStream();
        if (before.Length > 0)
        {
            ReadOnlySpan<byte> stored = [0, (byte)before.Length, (byte)(before.Length >> 8), (byte)~before.Length, (byte)(~before.Length >> 8)];
            s.Write(stored); s.Write(before);
        }
        s.Write(data[2..]); s.Position = 0;
        using var z = new DeflateStream(s, CompressionMode.Decompress);
        z.ReadExactly(new byte[before.Length]);
        z.ReadExactly(to);
    }

    /// <summary>LZX as in [MS-PATCH], with the frames of cabinets: each starts at a whole 16-bit word.</summary>
    private sealed class Lzx
    {
        private static readonly int[] Slots = [30, 32, 34, 36, 38, 42, 50];     // for windows of 2^15 to 2^21 bytes
        private static readonly int[] Extra = new int[51], Base = new int[51];
        static Lzx()
        {
            for (int i = 0; i < 51; i++) Extra[i] = i < 4 ? 0 : Math.Min(17, i / 2 - 1);
            for (int i = 1; i < 51; i++) Base[i] = Base[i - 1] + (1 << Extra[i - 1]);
        }

        private readonly byte[] _window;
        private readonly int _main;
        private readonly byte[] _mainLengths, _lengthLengths = new byte[249];
        private Codes _mainCodes = new([]), _lengthCodes = new([]), _alignedCodes = new([]);
        private int _pos, _r0 = 1, _r1 = 1, _r2 = 1, _kind, _left, _x86Size, _written;
        private bool _begun, _odd;

        public Lzx(int bits)
        {
            if (bits is < 15 or > 21) throw new InvalidDataException("a damaged cabinet");
            _window = new byte[1 << bits];
            _main = 256 + 8 * Slots[bits - 15];
            _mainLengths = new byte[_main];
        }

        public void Frame(ReadOnlySpan<byte> data, Span<byte> to)
        {
            var r = new Bits(data);
            if (!_begun) { _begun = true; if (r.Take(1) != 0) _x86Size = r.Take(16) << 16 | r.Take(16); }
            int mask = _window.Length - 1, start = _pos;
            for (int todo = to.Length; todo > 0;)
            {
                if (_left == 0) Block(ref r);
                int run = Math.Min(todo, _left);
                if (_kind == 3)
                {
                    for (int i = 0; i < run; i++) _window[_pos++ & mask] = r.Byte();
                    _left -= run; todo -= run;
                    if (_left == 0 && _odd) { r.Byte(); _odd = false; }
                    continue;
                }
                while (run > 0)
                {
                    int m = _mainCodes.Next(ref r);
                    if (m < 256) { _window[_pos++ & mask] = (byte)m; run--; _left--; todo--; continue; }
                    m -= 256;
                    int length = m & 7, slot = m >> 3, back;
                    if (length == 7) length += _lengthCodes.Next(ref r);
                    length += 2;
                    if (slot == 0) back = _r0;
                    else if (slot == 1) { back = _r1; _r1 = _r0; _r0 = back; }
                    else if (slot == 2) { back = _r2; _r2 = _r0; _r0 = back; }
                    else
                    {
                        int extra = Extra[slot];
                        back = Base[slot] - 2 + (_kind == 2 && extra >= 3 ? (extra > 3 ? r.Take(extra - 3) << 3 : 0) + _alignedCodes.Next(ref r) : r.Take(extra));
                        _r2 = _r1; _r1 = _r0; _r0 = back;
                    }
                    if (length > todo || back > _window.Length) throw new InvalidDataException("a damaged cabinet");
                    for (int i = 0; i < length; i++, _pos++) _window[_pos & mask] = _window[(_pos - back) & mask];
                    run -= length; _left -= length; todo -= length;
                    if (_left < 0) throw new InvalidDataException("a damaged cabinet");
                }
            }
            for (int i = 0; i < to.Length; i++) to[i] = _window[(start + i) & mask];
            _pos &= mask;
            Calls(to);
        }

        private void Block(ref Bits r)
        {
            _kind = r.Take(3);
            _left = r.Take(16) << 8; _left |= r.Take(8);
            if (_kind == 3)
            {
                r.ToWord();
                _r0 = r.Int(); _r1 = r.Int(); _r2 = r.Int();
                _odd = (_left & 1) != 0;
                return;
            }
            if (_kind is not (1 or 2)) throw new InvalidDataException("a damaged cabinet");
            if (_kind == 2)
            {
                var aligned = new byte[8];
                for (int i = 0; i < 8; i++) aligned[i] = (byte)r.Take(3);
                _alignedCodes = new(aligned);
            }
            Lengths(ref r, _mainLengths.AsSpan(0, 256)); Lengths(ref r, _mainLengths.AsSpan(256));
            Lengths(ref r, _lengthLengths);
            _mainCodes = new(_mainLengths); _lengthCodes = new(_lengthLengths);
        }

        // as differences from the block before
        private static void Lengths(ref Bits r, Span<byte> l)
        {
            var pre = new byte[20];
            for (int i = 0; i < 20; i++) pre[i] = (byte)r.Take(4);
            var codes = new Codes(pre);
            for (int i = 0; i < l.Length;)
            {
                int c = codes.Next(ref r), n = 1, v;
                if (c == 17) { n = 4 + r.Take(4); v = 0; }
                else if (c == 18) { n = 20 + r.Take(5); v = 0; }
                else if (c == 19) { n = 4 + r.Take(1); v = (l[i] + 17 - codes.Next(ref r)) % 17; }
                else v = (l[i] + 17 - c) % 17;
                if (i + n > l.Length) throw new InvalidDataException("a damaged cabinet");
                l.Slice(i, n).Fill((byte)v); i += n;
            }
        }

        // The targets of x86 calls were made absolute before packing, so that the same ones repeat.
        private void Calls(Span<byte> to)
        {
            int at = _written; _written += to.Length;
            if (_x86Size == 0 || at >= 0x40000000 || to.Length <= 10) return;
            for (int i = 0; i < to.Length - 10; i++)
            {
                if (to[i] != 0xE8) continue;
                var where = to.Slice(i + 1, 4);
                int target = BinaryPrimitives.ReadInt32LittleEndian(where), here = at + i;
                if (target >= -here && target < _x86Size) BinaryPrimitives.WriteInt32LittleEndian(where, target >= 0 ? target - here : target + _x86Size);
                i += 4;
            }
        }
    }

    /// <summary>Little-endian 16-bit words, each read from its highest bit on.</summary>
    private ref struct Bits(ReadOnlySpan<byte> data)
    {
        private readonly ReadOnlySpan<byte> _data = data;
        private int _at, _count;
        private uint _bits;       // the next ones, at the top

        private void Fill()
        {
            while (_count <= 16)
            {
                uint w = _at + 1 < _data.Length ? (uint)(_data[_at] | _data[_at + 1] << 8) : 0;    // zeros behind the end: Peek looks further than the data goes
                if (_at > _data.Length + 8) throw new InvalidDataException("a damaged cabinet");
                _at += 2; _bits |= w << (16 - _count); _count += 16;
            }
        }
        public int Peek() { Fill(); return (int)(_bits >> 16); }
        public void Skip(int n) { _bits <<= n; _count -= n; }
        public int Take(int n) { if (n == 0) return 0; if (n > 16) return Take(n - 16) << 16 | Take(16); Fill(); int v = (int)(_bits >> (32 - n)); Skip(n); return v; }

        // An uncompressed block starts at the next whole word. When a word has just ended, a whole one is left out.
        public void ToWord() { Fill(); Skip(_count % 16 == 0 ? 16 : _count % 16); _at -= _count / 8; _count = 0; _bits = 0; }
        public byte Byte() { if (_count > 0) { _at -= _count / 8; _count = 0; _bits = 0; } return _at < _data.Length ? _data[_at++] : throw new InvalidDataException("a damaged cabinet"); }
        public int Int() => Byte() | Byte() << 8 | Byte() << 16 | Byte() << 24;
    }

    /// <summary>A Huffman code given by the length of each symbol's code.</summary>
    private sealed class Codes
    {
        private readonly int _bits;
        private readonly int[] _table;      // symbol << 5 | length

        public Codes(ReadOnlySpan<byte> lengths)
        {
            foreach (var l in lengths) _bits = Math.Max(_bits, l);
            _table = new int[1 << _bits];
            int at = 0;
            for (int l = 1; l <= _bits; l++)
                for (int s = 0; s < lengths.Length; s++)
                {
                    if (lengths[s] != l) continue;
                    int n = 1 << (_bits - l);
                    if (at + n > _table.Length) throw new InvalidDataException("a damaged cabinet");
                    _table.AsSpan(at, n).Fill(s << 5 | l); at += n;
                }
        }

        public int Next(ref Bits r)
        {
            int e = _table[r.Peek() >> (16 - _bits)];
            if (e == 0) throw new InvalidDataException("a damaged cabinet");
            r.Skip(e & 31);
            return e >> 5;
        }
    }
}

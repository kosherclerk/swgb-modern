"""What the games of a match send, by kind of message.   usage: netpackets.py <folder> [seconds] [-v]
Start the match with SWGBM_PACKETS=<folder> (agent.cpp). Counted are the last seconds (20) of each game.
-v also shows a part of the packets, one per line: ms, to which port, size, bytes. Bytes per second include
the 28 that every packet has for IP and UDP."""
import collections
import glob
import os
import struct
import sys

SIZE = 128


def read(path):
    data = open(path, 'rb').read()
    return [(at, port, size, data[i + 16:i + 16 + min(size, 112)]) for i in range(0, len(data) - SIZE + 1, SIZE) for at, port, size in [struct.unpack_from('<dII', data, i)]]


def kind(data):
    return '%s' % (chr(data[8]) if 32 < data[8] < 127 else '%02x' % data[8]) if len(data) > 8 else '-'


if __name__ == '__main__':
    folder = sys.argv[1]; seconds = next((float(a) for a in sys.argv[2:] if a[0].isdigit()), 20)
    for path in sorted(glob.glob(os.path.join(folder, '*.bin'))):
        rows = read(path)
        if not rows: continue
        end = rows[-1][0] - 2000; rows = [r for r in rows if end - seconds * 1000 < r[0] <= end]
        kinds, seen = collections.defaultdict(lambda: [0, 0, 0, set()]), set()
        for at, port, size, data in rows:
            k = kinds[{0: '', 2: 'stream ', 4: 'WSASendTo '}[port >> 16 & 6] + kind(data)]; k[0] += 1; k[1] += size + 28; k[3].add(size)
            if (port, data) in seen: k[2] += 1
            seen.add((port, data))
        print('%s: %.0f packets/s, %.0f B/s, %d of %d lost on the line' % (os.path.basename(path), len(rows) / seconds, sum(r[2] + 28 for r in rows) / seconds, sum(r[1] >> 16 & 1 for r in rows), len(rows)))
        for name, (n, b, again, sizes) in sorted(kinds.items(), key=lambda x: -x[1][0]):
            print('   %-10s %6.1f/s %6.0f B/s, %5.1f/s of them the same again, sizes %s' % (name, n / seconds, b / seconds, again / seconds, sorted(sizes)[:8]))
        if '-v' in sys.argv:
            for at, port, size, data in rows[:70]: print('   %9.1f %5d %4d  %s' % (at - rows[0][0], port, size, data.hex(' ', 4)))

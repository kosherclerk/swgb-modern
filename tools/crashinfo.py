#!/usr/bin/env python3
"""Reads the minidumps the mod writes (SWGBModern/logs/crash dumps/*.dmp) without a debugger.

    python tools/crashinfo.py <dump> [ddraw.map or ddraw-v<version>.map.gz]

Prints the exception, the registers, the bytes at the faulting address, every
thread's instruction pointer and the return addresses found on the crashed
thread's stack. With the ddraw.map of the same build, addresses inside ddraw.dll
are resolved to functions. For a release it is among its files on GitHub (since 2.1.2),
for a build of your own in build/out. The log's CRASH line says which version it was.
"""
import bisect
import gzip
import re
import struct
import sys


class Dump:
    def __init__(self, path):
        self.d = open(path, 'rb').read()
        if self.d[:4] != b'MDMP':
            sys.exit('not a minidump')
        count, rva = struct.unpack_from('<II', self.d, 8)
        self.streams = {}
        for i in range(count):
            kind, size, at = struct.unpack_from('<III', self.d, rva + i * 12)
            self.streams.setdefault(kind, []).append((size, at))
        self.modules = self._modules()
        self.memory = self._memory()

    def _string(self, at):
        n = struct.unpack_from('<I', self.d, at)[0]
        return self.d[at + 4:at + 4 + n].decode('utf-16-le', 'replace')

    def _modules(self):
        out = []
        for _, at in self.streams.get(4, []):
            for i in range(struct.unpack_from('<I', self.d, at)[0]):
                o = at + 4 + i * 108
                base, size = struct.unpack_from('<QI', self.d, o)
                out.append((base, size, self._string(struct.unpack_from('<I', self.d, o + 20)[0]).split('\\')[-1]))
        return out

    def _memory(self):
        out = []
        for _, at in self.streams.get(5, []):
            for i in range(struct.unpack_from('<I', self.d, at)[0]):
                out.append(struct.unpack_from('<QII', self.d, at + 4 + i * 16))
        for _, at in self.streams.get(9, []):
            n, off = struct.unpack_from('<QQ', self.d, at)
            for i in range(n):
                start, size = struct.unpack_from('<QQ', self.d, at + 16 + i * 16)
                out.append((start, size, off))
                off += size
        return out

    def read(self, addr, n):
        for start, size, at in self.memory:
            if start <= addr and addr + n <= start + size:
                return self.d[at + addr - start:at + addr - start + n]
        return None

    def module(self, addr):
        for base, size, name in self.modules:
            if base <= addr < base + size:
                return name, addr - base
        return None

    def threads(self):
        for _, at in self.streams.get(3, []):
            for i in range(struct.unpack_from('<I', self.d, at)[0]):
                o = at + 4 + i * 48
                tid = struct.unpack_from('<I', self.d, o)[0]
                yield tid, struct.unpack_from('<I', self.d, o + 44)[0]


REGS = 'gs fs es ds edi esi ebx edx ecx eax ebp eip cs efl esp ss'.split()


def context(d, at):   # x86 CONTEXT: flags, Dr0-7, FloatSave, then these
    return dict(zip(REGS, struct.unpack_from('<16I', d, at + 4 + 24 + 112)))


def load_map(path):
    syms = []
    for line in (gzip.open if path.endswith('.gz') else open)(path, 'rt', encoding='utf-8', errors='replace'):
        m = re.match(r'^([0-9a-f]{8}) [0-9a-f]{8}\s+\d+\s+(\S.*)$', line)
        if m and not re.match(r'^([A-Za-z]:|\.|/)', m.group(2)):
            syms.append((int(m.group(1), 16), m.group(2).strip()))
    syms.sort()
    return [a for a, _ in syms], syms


def main():
    dump = Dump(sys.argv[1])
    table = load_map(sys.argv[2]) if len(sys.argv) > 2 else None

    def name(addr):
        m = dump.module(addr)
        if not m:
            return '%08x (no module)' % addr
        text = '%08x %s+%x' % (addr, m[0], m[1])
        if table and m[0].lower() == 'ddraw.dll':
            i = bisect.bisect_right(table[0], m[1]) - 1
            if i >= 0:
                text += '  ' + table[1][i][1][:90]
        return text

    crashed = None
    for _, at in dump.streams.get(6, []):
        crashed = struct.unpack_from('<I', dump.d, at)[0]
        code, _, _, addr, count = struct.unpack_from('<IIQQI', dump.d, at + 8)
        info = struct.unpack_from('<15Q', dump.d, at + 40)[:count]
        print('exception %08x in thread %d at %s' % (code, crashed, name(addr)))
        if code == 0xC0000005 and count >= 2:
            print('  %s address %08x' % ({0: 'reading', 1: 'writing', 8: 'executing'}.get(info[0], '?'), info[1]))
        regs = context(dump.d, struct.unpack_from('<I', dump.d, at + 8 + 156)[0])
        print('  ' + ' '.join('%s=%08x' % (r, regs[r]) for r in 'eax ebx ecx edx esi edi ebp esp eip'.split()))
        code_bytes = dump.read(regs['eip'], 16)
        print('  code: %s' % (code_bytes.hex(' ') if code_bytes else 'not in the dump'))
        print('  stack:')
        shown = 0
        for k in range(0, 0x3000, 4):
            b = dump.read(regs['esp'] + k, 4)
            if not b or shown >= 48:
                break
            v = struct.unpack('<I', b)[0]
            if dump.module(v):
                print('    +%04x %s' % (k, name(v)))
                shown += 1
    print('threads:')
    for tid, ctx in dump.threads():
        print('  %6d%s eip %s' % (tid, ' *' if tid == crashed else '  ', name(context(dump.d, ctx)['eip'])))


if __name__ == '__main__':
    main()

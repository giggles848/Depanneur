#!/usr/bin/env python3
"""Make a theme pack (.dtp) from a finished Wii Menu theme and the menu file it was made from.

    python3 tools/theme_pack.py MENU.app THEME.csm OUT.dtp

The pack holds only what the theme changes; Depanneur takes everything else from the menu file on the Wii.
It is built back with the app's own code (source/themebuild.c, needs gcc and zlib) and every piece is compared
with the theme: the result has to be the same file, byte for byte, or no pack is written. Pack layout: see source/themebuild.c."""
import ctypes, hashlib, os, struct, subprocess, sys, tempfile, zlib

SRC = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'source')

def unlz(d):
    n = int.from_bytes(d[5:8], 'little'); o = bytearray(); i = 8
    while len(o) < n:
        flags = d[i]; i += 1
        for bit in range(8):
            if len(o) >= n: break
            if flags & (0x80 >> bit):
                a, b = d[i], d[i + 1]; i += 2
                for _ in range((a >> 4) + 3): o.append(o[-(((a & 15) << 8 | b) + 1)])
            else: o.append(d[i]); i += 1
    return bytes(o[:n])

def unash(d):
    size = int.from_bytes(d[4:8], 'big') & 0xFFFFFF
    def reader(pos):
        bit = [pos * 8]
        def get(n):
            v = 0
            for _ in range(n):
                v = v << 1 | (d[bit[0] >> 3] >> (7 - (bit[0] & 7)) & 1); bit[0] += 1
            return v
        return get
    def tree(get, width):
        if get(1):
            left = tree(get, width); return (left, tree(get, width))
        return get(width)
    def walk(get, node):
        while isinstance(node, tuple): node = node[get(1)]
        return node
    sym, dis = reader(12), reader(int.from_bytes(d[8:12], 'big'))
    st, dt = tree(sym, 9), tree(dis, 11)
    out = bytearray()
    while len(out) < size:
        c = walk(sym, st)
        if c < 256: out.append(c)
        else:
            back = walk(dis, dt) + 1
            for _ in range((c & 0xFF) + 3): out.append(out[-back])
    return bytes(out[:size])

def opened(d):
    """Contents of a file, decompressed if it is compressed."""
    if len(d) > 16 and d[:4] == b'ASH0': return unash(d)
    if len(d) > 8 and d[:5] == b'LZ77\x10': return unlz(d)
    return d

def is_archive(d): return len(d) > 32 and d[:4] == b'\x55\xaa\x38\x2d'

def parse(d):
    """A U8 archive as (node table, name table, [(node index, path, bytes) for each file])."""
    root = struct.unpack_from('>I', d, 4)[0]
    count = struct.unpack_from('>I', d, root + 8)[0]
    head = struct.unpack_from('>I', d, 8)[0]
    nodes, strings = d[root:root + count * 12], d[root + count * 12:root + head]
    found, stack = [], []
    for i in range(1, count):
        a, off, size = struct.unpack_from('>III', nodes, i * 12)
        name = strings[a & 0xFFFFFF:].split(b'\0')[0].decode('latin-1')
        while stack and i >= stack[-1][0]: stack.pop()
        path = '/'.join([x[1] for x in stack] + [name])
        if a >> 24: stack.append((size, name))
        else: found.append((i, path, d[off:off + size]))
    return nodes, strings, found

def index(d, prefix='', depth=0, out=None):
    """Every file in the menu at every depth: path -> (bytes as stored, contents). Same paths as themebuild.c."""
    out = {} if out is None else out
    for _, path, raw in parse(d)[2]:
        key = prefix + '/' + path if prefix else path
        data = opened(raw); out[key] = (raw, data)
        if depth < 2 and is_archive(data): index(data, key, depth + 1, out)
    return out

def s(text):
    b = text.encode('latin-1'); return struct.pack('>H', len(b)) + b

def delta(new, old):
    """Operations that make `new` out of literal bytes (1) and stretches of `old` (2); 0 ends."""
    block, seen = 24, {}
    for i in range(0, len(old) - block + 1, 8): seen.setdefault(old[i:i + block], i)
    ops, lit, i = bytearray(), 0, 0
    def flush(end):
        if end > lit: ops.extend(struct.pack('>BI', 1, end - lit) + new[lit:end])
    while i + block <= len(new):
        j = seen.get(new[i:i + block])
        if j is None: i += 1; continue
        a, b = i, j
        while a > lit and b > 0 and new[a - 1] == old[b - 1]: a -= 1; b -= 1
        n = i - a + block
        while a + n < len(new) and b + n < len(old) and new[a + n] == old[b + n]: n += 1
        flush(a); ops.extend(struct.pack('>BII', 2, b, n)); i = lit = a + n
    flush(len(new))
    return bytes(ops) + b'\0'

class Packer:
    def __init__(self, menu):
        self.menu = index(menu)
        self.by_raw = {}; self.by_data = {}
        for key, (raw, data) in sorted(self.menu.items()):
            self.by_raw.setdefault(raw, key); self.by_data.setdefault(data, key)

    def entry(self, raw, path, depth=0):
        key = self.by_raw.get(raw)
        if key is not None: return b'\0' + s(key)
        data = opened(raw)
        if raw[:5] == b'LZ77\x10':
            tokens, tail = lz_tokens(raw)
            wrap = struct.pack('>BI', 1, len(tokens)) + tokens + struct.pack('>I', len(tail)) + tail
        else: data, wrap = raw, b'\0'
        key = self.by_data.get(data)
        if key is not None:
            return b'\2' + wrap + s(key) + struct.pack('>BII', 2, 0, len(data)) + b'\0'
        if depth < 3 and is_archive(data):
            parts = pieces(data)
            if parts:
                return b'\1' + wrap + struct.pack('>I', len(parts)) + b''.join(
                    self.entry(part, path if name is None else (path + '/' + name if path else name), depth + (name is not None))
                    if name is not None else literal(part) for name, part in parts)
        base = path if path in self.menu else ''
        return b'\2' + wrap + s(base) + delta(data, self.menu[base][1] if base else b'')

def literal(b):
    """A stretch of an archive that is not a file (its tables and padding)."""
    return b'\2\0' + s('') + (struct.pack('>BI', 1, len(b)) + b if b else b'') + b'\0'

def pieces(d):
    """An archive cut into its files and the stretches between them, in the order they sit; None if files overlap."""
    spans = []
    nodes = parse(d)[0]
    for i, path, raw in parse(d)[2]:
        spans.append((struct.unpack_from('>I', nodes, i * 12 + 4)[0], path, raw))
    out, at = [], 0
    for off, path, raw in sorted(spans):
        if not raw: continue
        if off < at: return None
        if off > at: out.append((None, d[at:off]))
        out.append((path, raw)); at = off + len(raw)
    if at < len(d): out.append((None, d[at:]))
    return out

def lz_tokens(d):
    """The choices an LZ77 compressor made (which bytes were copies), so the same file can be written again."""
    n = int.from_bytes(d[5:8], 'little'); tokens = bytearray(); done, i = 0, 8
    while done < n:
        flags = d[i]; i += 1; tokens.append(flags)
        for bit in range(8):
            if done >= n: break
            if flags & (0x80 >> bit): tokens += d[i:i + 2]; done += (d[i] >> 4) + 3; i += 2
            else: done += 1; i += 1
    return bytes(tokens), d[i:]

def build(menu, pack, tmp):
    """Run themebuild.c on the PC and return the theme it makes."""
    lib = os.path.join(tmp, 'tb.so')
    if not os.path.exists(lib):
        subprocess.run(['gcc', '-O2', '-shared', '-fPIC', '-I', SRC, os.path.join(SRC, 'themebuild.c'),
                        os.path.join(SRC, 'sha256.c'), '-o', lib, '-lz'], check=True)
    f = ctypes.CDLL(lib).theme_build
    f.restype = ctypes.c_void_p
    f.argtypes = [ctypes.c_char_p, ctypes.c_size_t, ctypes.c_char_p, ctypes.c_size_t,
                  ctypes.POINTER(ctypes.c_size_t), ctypes.c_char_p, ctypes.c_size_t]
    n = ctypes.c_size_t(); err = ctypes.create_string_buffer(200)
    p = f(menu, len(menu), pack, len(pack), ctypes.byref(n), err, len(err))
    if not p: raise SystemExit('build failed: ' + err.value.decode())
    return ctypes.string_at(p, n.value)

def main(menu_path, theme_path, out_path):
    menu, theme = open(menu_path, 'rb').read(), open(theme_path, 'rb').read()
    tree = Packer(menu).entry(theme, '')
    pack = (b'DTPK' + struct.pack('>I', 2) + hashlib.sha256(menu).digest() + hashlib.sha256(theme).digest() +
            struct.pack('>II', len(theme), len(tree)) + zlib.compress(tree, 9))
    with tempfile.TemporaryDirectory() as tmp:
        if build(menu, pack, tmp) != theme: raise SystemExit('the rebuilt theme is not the same file, no pack written')
    open(out_path, 'wb').write(pack)
    print('%s: pack %.2f MB, theme %.2f MB, identical to the original' % (os.path.basename(out_path), len(pack) / 1e6, len(theme) / 1e6))

if __name__ == '__main__':
    if len(sys.argv) != 4: raise SystemExit(__doc__)
    main(*sys.argv[1:])

"""Camelot's CRA archive: a game's whole RomFS in one file (magic 'CRA.'),
its files scrambled and listed only in the game's code. A reader for
o2n_shextract.py.

Ported from nxnative's dm/gfx/tools/cra.py, which documents the format and
the game it was found in. MIT, Copyright (c) 2026 seedds: see
LICENSE-nxnative.txt here. Only the layout of the Switch 2 generation is
ported.

The archive starts with a table of chunks that nothing here needs. The file
table is in the read-only data of the game's NRO (the module its main loads
with nn::ro), found by the code that reads it (index_of):
  - one i16 per file, then records at table + i16[i] + 18 i + 2 count:
    +0 u16 how far back the record with the path's prefix is, +2 u8 the
    prefix's length, +3 i8 a suffix's index (-1: none), +4 u32 size ^
    0xff00ff00, +8 u40 offset ^ 0xff00ff00ff, +0xd the rest of the path up to
    a zero. A character is stored as (i - c) & 0x7f, i the index of the
    record that holds it. '$' in a path stands for the folder that holds it.
    The suffixes are a table of pointers in the data segment;
  - a checksum per file after the records: the high and low word of the sum
    of one word of each 16-byte block, xored. read() checks it, so a wrong
    mask or layout does not pass silently.
Each file is scrambled in 16-byte blocks with a mask made from fixed
constants and the first 4 characters of its last path element (up to a '.'
or '_'); the mask's low 3 bits pick one of 8 variants. Most files are NARC containers (BTAF offsets,
GMIF data); each member is packed by the kind in its first byte (undo).
"""
import struct
import zlib

try:
    import lz4.block as _lz4
except ImportError:
    _lz4 = None

MAGIC = b"CRA."


class Error(ValueError):
    pass


def _crc_tables(poly):
    t = [[0] * 256 for _ in range(8)]
    for i in range(256):
        c = i
        for _ in range(8):
            c = (c >> 1) ^ (poly if c & 1 else 0)
        t[0][i] = c
    for k in range(1, 8):
        for i in range(256):
            t[k][i] = (t[k - 1][i] >> 8) ^ t[0][t[k - 1][i] & 0xff]
    return t


CRC32, CRC32C = _crc_tables(0xedb88320), _crc_tables(0x82f63b78)
M64 = (1 << 64) - 1
VARIANT_MASK = (0x11111111, 0x22222223, 0x33333333, 0x44444445,
                0x55555555, 0x66666667, 0x77777777, 0x88888889)


def _crc64(tab, c, v):
    """The crc32x / crc32cx instruction: no inversion before or after."""
    x = c ^ v
    return (tab[7][x & 0xff] ^ tab[6][x >> 8 & 0xff] ^ tab[5][x >> 16 & 0xff] ^
            tab[4][x >> 24 & 0xff] ^ tab[3][x >> 32 & 0xff] ^ tab[2][x >> 40 & 0xff] ^
            tab[1][x >> 48 & 0xff] ^ tab[0][x >> 56])


def _le(s):
    return int.from_bytes(s, "little")


def _stem(path):
    """Up to 4 characters of the last path element, up to its first '.' or
    '_', as a big-endian number."""
    e = path.rsplit("/", 1)[-1]
    n = min((i for i in (e.find("."), e.find("_"), 4) if i >= 0), default=4)
    return int.from_bytes(e[:n].encode("latin1"), "big")


def mask(path):
    k = _crc64(CRC32, _stem(path), _le(b"UseUrSk1"))
    a = _crc64(CRC32, _crc64(CRC32, 0xffffffff, _le(b"Nintendo")), _le(b"/CAMELOT"))
    return (a ^ _crc64(CRC32, k, _le(b"lls4G00d")) ^ 0x02052636) & 0xffffffff


def unscramble(path, raw):
    """The file's blocks unscrambled, and the sum its checksum comes from. A
    variant takes a block's low (bit 1 clear) or high word, uses CRC-32 (bit
    2 clear) or CRC-32C, and writes its two results low word first (bit 0
    clear) or high word first."""
    w = mask(path)
    v = w & 7
    t0, t1, t2, t3, t4, t5, t6, t7 = CRC32C if v & 4 else CRC32
    mul = (w & 0xfffffffe ^ VARIANT_MASK[v]) << 32 | 1
    n = len(raw) // 16
    q = struct.unpack("<%dQ" % (2 * n), raw[:n * 16])
    out = [0] * (2 * n)
    total = 0
    src, oth = (1, 0) if v & 2 else (0, 1)
    a, b = (1, 0) if v & 1 else (0, 1)
    for i in range(0, 2 * n, 2):
        s = q[i + src]
        x = s ^ w
        m = (t7[x & 0xff] ^ t6[x >> 8 & 0xff] ^ t5[x >> 16 & 0xff] ^ t4[x >> 24 & 0xff] ^
             t3[x >> 32 & 0xff] ^ t2[x >> 40 & 0xff] ^ t1[x >> 48 & 0xff] ^ t0[x >> 56]) * mul & M64
        e = q[i + oth] ^ (m >> 3)
        out[i + a] = ~(m ^ (s << 32)) & M64
        out[i + b] = e
        total += e
    return struct.pack("<%dQ" % (2 * n), *out), total & M64


def _crc_raw(t, x):
    """The table expression unscramble uses: the CRC of the 8 bytes of x,
    linear in x."""
    return (t[7][x & 0xff] ^ t[6][x >> 8 & 0xff] ^ t[5][x >> 16 & 0xff] ^ t[4][x >> 24 & 0xff] ^
            t[3][x >> 32 & 0xff] ^ t[2][x >> 40 & 0xff] ^ t[1][x >> 48 & 0xff] ^ t[0][x >> 56])


_HIGH_INV = {}


def _high_inverse(t):
    """Byte tables of the inverse of h -> _crc_raw(t, h << 32), a bijection of
    32-bit values (a CRC of 32 data bits): GF(2) elimination on its columns."""
    if id(t) in _HIGH_INV:
        return _HIGH_INV[id(t)]
    rows = [(_crc_raw(t, 1 << (32 + i)), 1 << i) for i in range(32)]
    done = []
    for bit in range(32):
        k = next((j for j, r in enumerate(rows) if r[0] >> bit & 1), None)
        if k is None:
            raise Error("the scramble's CRC is not invertible")
        v, c = rows.pop(k)
        rows = [(r ^ v, rc ^ c) if r >> bit & 1 else (r, rc) for r, rc in rows]
        done = [(r ^ v, rc ^ c) if r >> bit & 1 else (r, rc) for r, rc in done]
        done.append((v, c))
    inv = [0] * 32
    for v, c in done:
        inv[v.bit_length() - 1] = c
    tabs = []
    for k in range(4):
        tab = [0] * 256
        for b in range(256):
            x = 0
            for j in range(8):
                if b >> j & 1:
                    x ^= inv[8 * k + j]
            tab[b] = x
        tabs.append(tab)
    _HIGH_INV[id(t)] = tabs
    return tabs


def scramble(path, plain):
    """unscramble's inverse: the stored blocks of plain (a multiple of 16
    bytes) for a file at path."""
    if len(plain) % 16:
        raise Error("scramble takes whole 16-byte blocks")
    w = mask(path)
    v = w & 7
    t = CRC32C if v & 4 else CRC32
    k = (w & 0xfffffffe ^ VARIANT_MASK[v]) & 0xffffffff
    mul = k << 32 | 1
    i0, i1, i2, i3 = _high_inverse(t)
    n = len(plain) // 16
    p = struct.unpack("<%dQ" % (2 * n), plain)
    q = [0] * (2 * n)
    src, oth = (1, 0) if v & 2 else (0, 1)
    a, b = (1, 0) if v & 1 else (0, 1)
    for i in range(0, 2 * n, 2):
        r = ~p[i + a] & M64
        c = r & 0xffffffff
        lo = ((r >> 32) ^ (c * k)) & 0xffffffff
        x = c ^ _crc_raw(t, lo ^ w)
        s = (i0[x & 0xff] ^ i1[x >> 8 & 0xff] ^ i2[x >> 16 & 0xff] ^ i3[x >> 24]) << 32 | lo
        q[i + src] = s
        q[i + oth] = p[i + b] ^ ((c * mul & M64) >> 3)
    return struct.pack("<%dQ" % (2 * n), *q)


def sum_word(path):
    """Which 64-bit word of a plain block (0 or 1) the checksum sums."""
    return 0 if mask(path) & 1 else 1


def _text_end(nro):
    if nro[0x10:0x14] != b"NRO0":
        raise Error("not an NRO")
    return struct.unpack_from("<I", nro, 0x24)[0] & ~3


def _adrp_add(w, i, reg):
    """The address adrp + add build in reg at instructions i, i + 1, or None."""
    a, b = w[i], w[i + 1]
    if a & 0x9f00001f != 0x90000000 | reg or b & 0xffc003ff != 0x91000000 | reg << 5 | reg:
        return None
    hi = (a >> 5 & 0x7ffff) << 2 | a >> 29 & 3
    if hi & 1 << 20:
        hi -= 1 << 21
    return (i * 4 & ~0xfff) + (hi << 12) + (b >> 10 & 0xfff)


def index_of(nro):
    """Where the file table, the checksums and the suffixes are, from the code
    that reads them: adrp + add xA, table; mov w, #0x12; ldrsh [xA, wI, sxtw
    #1]; madd; mov w, #(2 count) for the table; adrp + add x, checksums; mov
    x8, #'UseU...' for the checksums; adrp + add x, suffixes; ldr x, [x, x,
    lsl #3] right after the ldrsb of a record's +3 for the suffixes."""
    end = _text_end(nro)
    w = struct.unpack_from("<%dI" % (end // 4), nro)
    table = sums = names = None
    count = 0
    for i in range(3, len(w) - 3):
        c = w[i]
        if (table is None and c & 0xffe0fc00 == 0x78e0d800 and
                w[i - 1] & 0xffffffe0 == 0x52800240 and w[i + 1] & 0xffe08000 == 0x1b000000 and
                w[i + 2] & 0xffe00000 == 0x52800000):
            a = _adrp_add(w, i - 3, c >> 5 & 31)
            if a is not None:
                table, count = a, (w[i + 2] >> 5 & 0xffff) // 2
        elif sums is None and c & 0xffffffe0 == 0xd28e6aa0 and w[i + 1] & 0xffffffe0 == 0xf2aaaca0:
            for k in range(i - 3, i):
                for reg in range(31):
                    a = _adrp_add(w, k, reg)
                    if a is not None:
                        sums = a
    if table is None or sums is None:
        raise Error("this NRO has no CRA file table (or another layout of it)")
    for i in range(len(w) - 5):
        if (w[i] & 0xfffffc00 == 0x39c00c00 and w[i + 1] & 0xff000000 == 0x37000000 and
                w[i + 2] & 0xfffffc00 == 0x92401c00):
            for reg in range(31):
                a = _adrp_add(w, i + 3, reg)
                if a is not None and w[i + 5] & 0xffe0fc00 == 0xf8607800:
                    names = a
    return table, count, sums, names


class Index:
    """The file table of the archive this NRO's code reads."""

    def __init__(self, nro):
        self.d = nro
        self.table, self.count, self.sums, self.names = index_of(nro)

    def _rec(self, i):
        return self.table + struct.unpack_from("<h", self.d, self.table + i * 2)[0] + i * 18 + self.count * 2

    def name(self, i):
        d = self.d
        r = self._rec(i)
        need = d[r + 2]
        out = bytearray(need)
        if need:
            k = i - struct.unpack_from("<H", d, r)[0]
            while True:
                s = self._rec(k)
                have = min(need, d[s + 2])
                for j in range(need - have):
                    out[have + j] = (k - d[s + 0xd + j]) & 0x7f
                need = have
                if not need:
                    break
                k -= struct.unpack_from("<H", d, s)[0]
        o = r + 0xd
        while d[o]:
            out.append((i - d[o]) & 0x7f)
            o += 1
        sfx = d[r + 3]
        if sfx < 0x80 and self.names is not None:
            o = struct.unpack_from("<Q", d, self.names + sfx * 8)[0]
            while d[o]:
                out.append((sfx - d[o]) & 0x7f)
                o += 1
        parts = []
        for c in out.decode("latin1").split("/"):
            parts.append(c.replace("$", parts[-1]) if parts else c)
        return "/".join(parts)

    def files(self):
        """(index, path, size, offset, checksum) of every file; the empty first
        record is left out."""
        out = []
        for i in range(self.count):
            r = self._rec(i)
            size = struct.unpack_from("<I", self.d, r + 4)[0] ^ 0xff00ff00
            if not size:
                continue
            off = (struct.unpack_from("<Q", self.d, r + 8)[0] & 0xffffffffff) ^ 0xff00ff00ff
            out.append((i, self.name(i), size, off, struct.unpack_from("<I", self.d, self.sums + i * 4)[0]))
        return out


def read(f, entry):
    """A file's bytes from the open archive, unscrambled and checked. The
    checksum covers whole blocks; the last block's tail is padding."""
    _i, path, size, off, want = entry
    f.seek(off)
    plain, total = unscramble(path, f.read((size + 15) & ~15))
    if ((total >> 32) ^ total) & 0xffffffff != want:
        raise Error("%s: the checksum differs" % path)
    return plain[:size]


def head(f, entry):
    """A file's first block, unscrambled: its magic, to leave out what holds
    no shaders without unscrambling the rest."""
    _i, path, _size, off, _want = entry
    f.seek(off)
    return unscramble(path, f.read(16))[0]


def narc_members(d, where="NARC"):
    if d[:4] != b"NARC" or len(d) < 16:
        raise Error("%s: not a NARC" % where)
    o, n = struct.unpack_from("<HH", d, 0xc)
    if o < 16:
        raise Error("%s: NARC sections overlap the header" % where)
    secs = {}
    for _ in range(n):
        if o + 8 > len(d):
            raise Error("%s: a section past the end" % where)
        s = struct.unpack_from("<I", d, o + 4)[0]
        if s < 8 or o + s > len(d):
            raise Error("%s: a NARC section size at %#x is wrong" % (where, o))
        secs[d[o:o + 4]] = (o, s)
        o += s
    if b"BTAF" not in secs or b"GMIF" not in secs:
        raise Error("%s: no BTAF or GMIF" % where)
    fat, size = secs[b"BTAF"]
    image, image_size = secs[b"GMIF"]
    if size < 12:
        raise Error("%s: NARC BTAF header cut short" % where)
    count = struct.unpack_from("<I", d, fat + 8)[0]
    if count > (size - 12) // 8:
        raise Error("%s: NARC BTAF member table cut short" % where)
    out = []
    for i in range(count):
        a, b = struct.unpack_from("<II", d, fat + 12 + 8 * i)
        if not a <= b <= image_size - 8:
            raise Error("%s: member %d past the GMIF end" % (where, i))
        out.append(d[image + 8 + a:image + 8 + b])
    return out


def lz_undo(d, at):
    """Kinds 0x50 and 0x60: flag bytes, each negated and read from its high
    bit (1 a match, 0 a literal); a flag byte 0 is 8 literals; a distance 0
    ends."""
    out = bytearray()
    n = len(d)
    while at < n:
        f = d[at]
        at += 1
        if not f:
            out += d[at:at + 8]
            at += 8
            continue
        f = -f & 0xff
        for bit in range(7, -1, -1):
            if not f >> bit & 1:
                out.append(d[at])
                at += 1
                continue
            lo, hi = d[at], d[at + 1]
            dist = lo >> 4 | hi << 4
            if not dist:
                return bytes(out)
            ln = lo & 0xf
            if ln > 1:
                at += 2
            elif ln == 1:
                ln = d[at + 2] + 0x11 + (d[at + 3] << 8) + 0xff
                at += 4
            else:
                ln = d[at + 2] + 0x10
                at += 3
            s = len(out) - dist
            if s < 0:
                raise Error("an LZ distance before the start")
            for k in range(ln):
                out.append(out[s + k])
    return bytes(out)


def undo(d, zstd_decompress):
    """A member unpacked by the kind in its first byte, as the game does;
    anything else is the member itself. zstd_decompress(bytes) -> bytes or
    None (no zstd module)."""
    if not d:
        return d
    k = d[0]
    if k == 0x4d and d[:4] == b"MMMM":  # chunks: u32 total, u32 count, u32 length each, 16-aligned
        _total, n = struct.unpack_from("<II", d, 4)
        at = (12 + 4 * n + 15) & ~15
        out = []
        for i in range(n):
            s = struct.unpack_from("<I", d, 12 + 4 * i)[0]
            out.append(undo(d[at:at + s], zstd_decompress))
            at += (s + 15) & ~15
        return b"".join(out)
    if k == 0x94 and len(d) >= 8:
        size = struct.unpack_from("<I", d, 4)[0]
        if _lz4 is None:
            raise Error("an LZ4 member and no lz4 module")
        return _lz4.decompress(d[8:], uncompressed_size=size)
    if k == 0x5a and d[:4] == b"Z\0\0\0":
        z = zstd_decompress(d[8:])
        if z is None:
            raise Error("a zstd member and no zstd module")
        return z
    if k == 0x50 and len(d) >= 8:
        return lz_undo(d, 8)
    if k == 0x60 and len(d) >= 4:
        return lz_undo(d, 4)
    if k in (0x70, 0x80) and len(d) >= 0x10:
        return d[0x10:]
    if k in (0, 0x10, 0x20, 0x30) and len(d) >= 0x10:
        try:
            return zlib.decompress(d[0x10:], -15 if k == 0x30 else 47)
        except zlib.error:
            return d  # a member that only starts with such a byte
    return d


SKIP_HEADS = (b"FSTM", b"\x1aE\xdf\xa3")  # sound streams and WebM movies: no shaders

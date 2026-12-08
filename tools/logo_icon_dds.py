"""Writes Interface/DovaStash/logo-icon.dds: the master's icon in the icon rows (overlay, QuickLoot).

The 256 px tools/logo.dds shrunk to icon size by Scaleform aliases its thin lines, so the rows use this 64 px copy:
an area-averaged (alpha-weighted) downscale of logo.dds with a full mip chain. stdlib only.

    python -I tools/logo_icon_dds.py
"""
import pathlib
import struct

ROOT = pathlib.Path(__file__).resolve().parent.parent
SRC = ROOT / "tools/logo.dds"  # the 256 px logo; not shipped since the list menus went (Prisma UI only)
DST = ROOT / "dist/Data/Interface/DovaStash/logo-icon.dds"
SIZE = 64


def read_top(path):
    data = path.read_bytes()
    height, width = struct.unpack_from("<II", data, 12)
    if struct.unpack_from("<I", data, 88)[0] != 32:
        raise SystemExit(f"{path}: expected uncompressed 32-bit BGRA")
    px = data[128:128 + width * height * 4]
    return data[:128], width, height, [tuple(px[i:i + 4]) for i in range(0, len(px), 4)]


def shrink(pixels, width, height, factor):
    """Area average over factor x factor blocks, colour weighted by alpha (no dark fringes)."""
    out = []
    w, h = width // factor, height // factor
    for y in range(h):
        for x in range(w):
            sb = sg = sr = sa = 0
            for dy in range(factor):
                row = (y * factor + dy) * width
                for dx in range(factor):
                    b, g, r, a = pixels[row + x * factor + dx]
                    sb += b * a
                    sg += g * a
                    sr += r * a
                    sa += a
            n = factor * factor
            if sa:
                out.append((round(sb / sa), round(sg / sa), round(sr / sa), round(sa / n)))
            else:
                out.append((0, 0, 0, 0))
    return out, w, h


def main():
    header, width, height, pixels = read_top(SRC)
    if width != height or width % SIZE:
        raise SystemExit(f"{SRC}: {width}x{height} is not a multiple of {SIZE}")
    level, w, h = shrink(pixels, width, height, width // SIZE)
    levels = [level]
    while w > 1:
        level, w, h = shrink(level, w, h, 2)
        levels.append(level)
    head = bytearray(header)
    struct.pack_into("<IIII", head, 12, SIZE, SIZE, SIZE * 4, 0)
    struct.pack_into("<I", head, 28, len(levels))
    struct.pack_into("<I", head, 8, struct.unpack_from("<I", head, 8)[0] | 0x20000)  # DDSD_MIPMAPCOUNT
    body = b"".join(bytes(c for p in lvl for c in p) for lvl in levels)
    DST.write_bytes(bytes(head) + body)
    print(f"{DST.relative_to(ROOT)}: {SIZE}x{SIZE}, {len(levels)} mips")


if __name__ == "__main__":
    main()

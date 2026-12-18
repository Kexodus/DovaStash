#!/usr/bin/env python3
"""esm_dump.py - stdlib-only reader for Skyrim SE plugin files (.esm/.esp/.esl).

Built for Dova Stash template authors: find a home's cell and the form IDs of its containers,
in the exact "Plugin.esm|0x00ABCDEF" notation Dova Stash uses (plugin file + LOCAL form id).

Subcommands (all print JSON to stdout):
  keywords        list keyword EditorIDs -> form ref       (--filter SUBSTR, --check EDID ...)
  cells           find cells whose EditorID/name contains a substring
  cell            dump one cell: header info + every container reference in it
  ref             describe one placed reference (base, cell, flags, position)
  keyword-usage   count items (per record type) carrying the given keywords
  check           validate Dova Stash template/layout + category JSON files against the plugins
  plugins         show the resolved load order (masters, light/localized flags)

Run `python -I esm_dump.py <subcommand> -h` for options. See tools/README.md. `--mo2 <instance> --profile <name>`
reads the load order of an MO2 profile, its plugins from the mod folders (as the editor does).
"""

from __future__ import annotations

import argparse
import json
import math
import mmap
import os
import re
import struct
import sys
import zlib
from pathlib import Path

DEFAULT_DATA_DIRS = [
    os.environ.get("DOVASTASH_SKYRIM_DATA", ""),
    r"C:\Program Files (x86)\Steam\steamapps\common\Skyrim Special Edition\Data",
    r"E:\SteamLibrary\steamapps\common\Skyrim Special Edition\Data",
    r"D:\SteamLibrary\steamapps\common\Skyrim Special Edition\Data",
]
BASE_MASTERS = ["Skyrim.esm", "Update.esm", "Dawnguard.esm", "HearthFires.esm", "Dragonborn.esm"]

ITEM_TYPES = ["WEAP", "ARMO", "AMMO", "ALCH", "INGR", "BOOK", "SCRL", "SLGM", "MISC", "KEYM", "LIGH"]

REC_FLAG_DELETED = 0x20
REC_FLAG_PERSISTENT = 0x400
REC_FLAG_INITIALLY_DISABLED = 0x800
REC_FLAG_COMPRESSED = 0x40000
TES4_FLAG_MASTER = 0x1
TES4_FLAG_LOCALIZED = 0x80
TES4_FLAG_LIGHT = 0x200

CELL_FLAGS = {
    0x0001: "Interior",
    0x0002: "HasWater",
    0x0004: "CantTravelFromHere",
    0x0008: "NoLODWater",
    0x0020: "PublicArea",
    0x0040: "HandChanged",
    0x0080: "ShowSky",
    0x0100: "UseSkyLighting",
}
ECZN_FLAGS = {0x01: "NeverResets", 0x02: "MatchPCBelowMinLevel", 0x04: "DisableCombatBoundary"}
CONT_FLAG_RESPAWNS = 0x02

HDR = struct.Struct("<4sIIIIHH")  # type, size, flags, formid, vc, version, unknown  (24 bytes)


# --------------------------------------------------------------------------------------------
# LZ4 frame decoder (SE BSAs compress with LZ4 frames). Pure Python, used only for small files.
# --------------------------------------------------------------------------------------------
def _lz4_block(src: bytes, out: bytearray) -> None:
    i, n = 0, len(src)
    while i < n:
        token = src[i]
        i += 1
        lit = token >> 4
        if lit == 15:
            while True:
                b = src[i]
                i += 1
                lit += b
                if b != 255:
                    break
        out += src[i:i + lit]
        i += lit
        if i >= n:
            break
        off = src[i] | (src[i + 1] << 8)
        i += 2
        mlen = token & 15
        if mlen == 15:
            while True:
                b = src[i]
                i += 1
                mlen += b
                if b != 255:
                    break
        mlen += 4
        start = len(out) - off
        if off >= mlen:
            out += out[start:start + mlen]
        else:
            while mlen > 0:
                chunk = out[start:start + min(off, mlen)]
                out += chunk
                mlen -= len(chunk)


def lz4_frame_decompress(data: bytes) -> bytes:
    if struct.unpack_from("<I", data, 0)[0] != 0x184D2204:
        raise ValueError("not an LZ4 frame")
    flg = data[4]
    pos = 6
    if flg & 0x08:
        pos += 8  # content size
    if flg & 0x01:
        pos += 4  # dict id
    pos += 1  # header checksum
    out = bytearray()
    block_checksum = bool(flg & 0x10)
    while True:
        bsize = struct.unpack_from("<I", data, pos)[0]
        pos += 4
        if bsize == 0:
            break
        raw = bsize & 0x80000000
        bsize &= 0x7FFFFFFF
        blk = data[pos:pos + bsize]
        pos += bsize
        if raw:
            out += blk
        else:
            _lz4_block(blk, out)
        if block_checksum:
            pos += 4
    return bytes(out)


# --------------------------------------------------------------------------------------------
# BSA (v104/v105) reader - just enough to pull Strings files out of archives.
# --------------------------------------------------------------------------------------------
class BSA:
    def __init__(self, path: Path):
        self.path = path
        self.files: dict[str, tuple[int, int, bool]] = {}  # lowercase "folder\\file" -> (offset, size, compressed)
        with open(path, "rb") as f:
            hdr = f.read(36)
            magic, ver, foff, aflags, nfolders, nfiles, tfolderlen, tfilelen = struct.unpack_from("<4sIIIIIII", hdr)
            if magic != b"BSA\0" or ver not in (103, 104, 105):
                raise ValueError(f"unsupported BSA {path}")
            self.version = ver
            self.compressed_default = bool(aflags & 0x4)
            self.embed_names = bool(aflags & 0x100) and ver != 103
            frec = 24 if ver == 105 else 16
            f.seek(foff)
            folders = []
            for _ in range(nfolders):
                rec = f.read(frec)
                count = struct.unpack_from("<I", rec, 8)[0]
                folders.append(count)
            entries = []  # (folder_name, size, offset)
            for count in folders:
                ln = f.read(1)[0]
                fname = f.read(ln).rstrip(b"\0").decode("cp1252", "replace")
                for _ in range(count):
                    rec = f.read(16)
                    _h, size, off = struct.unpack_from("<QII", rec)
                    entries.append((fname, size, off))
            names = f.read(tfilelen).split(b"\0")
            for (folder, size, off), name in zip(entries, names):
                comp = self.compressed_default
                if size & 0x40000000:
                    comp = not comp
                key = (folder + "\\" + name.decode("cp1252", "replace")).lower()
                self.files[key] = (off, size & 0x3FFFFFFF, comp)

    def read(self, key: str) -> bytes | None:
        ent = self.files.get(key.lower().replace("/", "\\"))
        if not ent:
            return None
        off, size, comp = ent
        with open(self.path, "rb") as f:
            f.seek(off)
            blob = f.read(size)
        p = 0
        if self.embed_names:
            p = 1 + blob[0]
        if comp:
            orig = struct.unpack_from("<I", blob, p)[0]
            payload = blob[p + 4:]
            if self.version == 105:
                data = lz4_frame_decompress(payload)
            else:
                data = zlib.decompress(payload)
            return data[:orig]
        return blob[p:]


def parse_strings_file(raw: bytes, length_prefixed: bool) -> dict[int, str]:
    count, _size = struct.unpack_from("<II", raw, 0)
    base = 8 + count * 8
    out = {}
    for k in range(count):
        sid, off = struct.unpack_from("<II", raw, 8 + k * 8)
        p = base + off
        if length_prefixed:
            ln = struct.unpack_from("<I", raw, p)[0]
            s = raw[p + 4:p + 4 + ln]
        else:
            e = raw.find(b"\0", p)
            s = raw[p:e]
        s = s.rstrip(b"\0")
        try:
            out[sid] = s.decode("utf-8")
        except UnicodeDecodeError:
            out[sid] = s.decode("cp1252", "replace")
    return out


# --------------------------------------------------------------------------------------------
# Plugin file
# --------------------------------------------------------------------------------------------
class Record:
    __slots__ = ("plugin", "type", "flags", "fid", "offset", "_subs")

    def __init__(self, plugin, rtype, flags, fid, offset):
        self.plugin = plugin
        self.type = rtype
        self.flags = flags
        self.fid = fid
        self.offset = offset
        self._subs = None

    @property
    def key(self):
        return self.plugin.resolve(self.fid)

    def subrecords(self) -> list[tuple[str, bytes]]:
        if self._subs is None:
            self._subs = self.plugin.read_subrecords(self.offset)
        return self._subs

    def get(self, sig: str) -> bytes | None:
        for t, d in self.subrecords():
            if t == sig:
                return d
        return None

    def get_all(self, sig: str) -> list[bytes]:
        return [d for t, d in self.subrecords() if t == sig]

    def edid(self) -> str | None:
        d = self.get("EDID")
        return cstr(d) if d is not None else None


def cstr(b: bytes) -> str:
    b = b.split(b"\0", 1)[0]
    try:
        return b.decode("utf-8")
    except UnicodeDecodeError:
        return b.decode("cp1252", "replace")


class Plugin:
    def __init__(self, path: Path, lang: str, data_dir: Path, localization: dict[str, Path] | None = None):
        self.path = path
        self.name = path.name
        self.lang = lang
        self.data_dir = data_dir
        self._localization = localization if localization is not None else {}
        self._fh = open(path, "rb")
        self.mm = mmap.mmap(self._fh.fileno(), 0, access=mmap.ACCESS_READ)
        rtype, size, flags, fid, *_ = HDR.unpack_from(self.mm, 0)
        if rtype != b"TES4":
            raise ValueError(f"{path} is not a TES4 plugin")
        self.header_flags = flags
        self.masters: list[str] = []
        for t, d in self._parse_subs(bytes(self.mm[24:24 + size])):
            if t == "MAST":
                self.masters.append(cstr(d))
        self.localized = bool(flags & TES4_FLAG_LOCALIZED)
        self.light = bool(flags & TES4_FLAG_LIGHT) or path.suffix.lower() == ".esl"
        self.top: dict[str, tuple[int, int]] = {}  # record type -> (offset, size) of top-level GRUP
        pos = 24 + size
        end = len(self.mm)
        while pos < end:
            t, gsize, label = struct.unpack_from("<4sI4s", self.mm, pos)
            if t != b"GRUP":
                raise ValueError(f"{self.name}: expected top-level GRUP at {pos:#x}")
            self.top[label.decode("ascii", "replace")] = (pos, gsize)
            pos += gsize
        self._strings: dict[str, dict[int, str] | None] = {}

    # ---- form ids -------------------------------------------------------------------------
    def resolve(self, fid: int) -> tuple[str, int]:
        """File-local form id -> (owning plugin name, local id). The key is load-order independent."""
        idx = fid >> 24
        if idx < len(self.masters):
            return (self.masters[idx], fid & 0xFFFFFF)
        return (self.name, (fid & 0xFFF) if self.light else (fid & 0xFFFFFF))

    # ---- raw record access ----------------------------------------------------------------
    @staticmethod
    def _parse_subs(data: bytes) -> list[tuple[str, bytes]]:
        out = []
        p, n = 0, len(data)
        big = None
        while p + 6 <= n:
            t = data[p:p + 4].decode("ascii", "replace")
            sz = data[p + 4] | (data[p + 5] << 8)
            p += 6
            if t == "XXXX":
                big = struct.unpack_from("<I", data, p)[0]
                p += sz
                continue
            if big is not None:
                sz, big = big, None
            out.append((t, data[p:p + sz]))
            p += sz
        return out

    def read_subrecords(self, offset: int) -> list[tuple[str, bytes]]:
        _t, size, flags = struct.unpack_from("<4sII", self.mm, offset)
        data = self.mm[offset + 24:offset + 24 + size]
        if flags & REC_FLAG_COMPRESSED:
            data = zlib.decompress(data[4:])
        return self._parse_subs(data)

    def walk(self, start: int, end: int, descend=None):
        """Yield ('REC', Record) and ('GRUP', offset, size, label_bytes, group_type) for items in
        [start, end). Groups are entered when descend(label, gtype) is truthy, otherwise skipped."""
        mm = self.mm
        pos = start
        while pos < end:
            t, size, flags, fid = struct.unpack_from("<4sIII", mm, pos)
            if t == b"GRUP":
                label = mm[pos + 8:pos + 12]
                gtype = struct.unpack_from("<i", mm, pos + 12)[0]
                yield ("GRUP", pos, size, label, gtype)
                if descend is not None and descend(label, gtype):
                    yield from self.walk(pos + 24, pos + size, descend)
                pos += size
            else:
                yield ("REC", Record(self, t.decode("ascii", "replace"), flags, fid, pos))
                pos += 24 + size

    def top_records(self, rtype: str):
        g = self.top.get(rtype)
        if not g:
            return
        off, size = g
        for item in self.walk(off + 24, off + size, descend=lambda l, gt: False):
            if item[0] == "REC" and item[1].type == rtype:
                yield item[1]

    # ---- strings --------------------------------------------------------------------------
    def strings(self, kind: str = "strings") -> dict[int, str] | None:
        if kind in self._strings:
            return self._strings[kind]
        stem = self.path.stem
        fname = f"{stem}_{self.lang}.{kind}"
        table = None
        loose = self._localization.get("strings/" + fname.casefold(), self.data_dir / "Strings" / fname)
        if loose.exists():
            table = parse_strings_file(loose.read_bytes(), kind != "strings")
        else:
            for cand in _bsa_candidates(self.data_dir, stem):
                bsa = _open_bsa(self._localization.get(cand.name.casefold(), cand))
                if bsa is None:
                    continue
                raw = bsa.read("strings\\" + fname.lower())
                if raw:
                    table = parse_strings_file(raw, kind != "strings")
                    break
        self._strings[kind] = table
        return table

    def lstring(self, data: bytes | None) -> str | None:
        if data is None:
            return None
        if not self.localized:
            return cstr(data)
        if len(data) < 4:
            return None
        sid = struct.unpack_from("<I", data, 0)[0]
        if sid == 0:
            return ""
        table = self.strings("strings")
        if table is None or sid not in table:
            return f"<lstring {sid:#010x} in {self.path.stem}_{self.lang}.STRINGS (not found)>"
        return table[sid]


_BSA_CACHE: dict[Path, BSA | None] = {}


def _open_bsa(path: Path) -> BSA | None:
    if path not in _BSA_CACHE:
        try:
            _BSA_CACHE[path] = BSA(path) if path.exists() else None
        except (OSError, ValueError, struct.error):
            _BSA_CACHE[path] = None
    return _BSA_CACHE[path]


def _bsa_candidates(data_dir: Path, stem: str) -> list[Path]:
    c = [data_dir / f"{stem}.bsa", data_dir / f"{stem} - Main.bsa", data_dir / f"{stem} - Interface.bsa",
         data_dir / f"{stem} - Strings.bsa", data_dir / "Skyrim - Interface.bsa"]
    seen, out = set(), []
    for p in c:
        if p not in seen:
            seen.add(p)
            out.append(p)
    return out


# --------------------------------------------------------------------------------------------
# Load order (later plugins override earlier ones)
# --------------------------------------------------------------------------------------------
def fmt_ref(key: tuple[str, int]) -> str:
    return f"{key[0]}|0x{key[1]:08X}"


def parse_ref(s: str) -> tuple[str, int]:
    plugin, _, fid = s.partition("|")
    if not fid:
        raise ValueError(f"bad form ref {s!r} (expected 'Plugin.esm|0x00ABCDEF')")
    return (plugin, int(fid, 16))


def keyeq(a: tuple[str, int], b: tuple[str, int]) -> bool:
    return a[1] == b[1] and a[0].lower() == b[0].lower()


def kl(key: tuple[str, int]) -> tuple[str, int]:
    return (key[0].lower(), key[1])


class LoadOrder:
    def __init__(self, data_dir: Path, names: list[str], lang: str, localization: dict[str, Path] | None = None):
        self.data_dir = data_dir
        self.plugins: list[Plugin] = []
        for n in names:
            p = Path(n)
            if not p.is_absolute():
                p = data_dir / n
            if not p.exists():
                print(f"warning: plugin {n} not found, skipped", file=sys.stderr)
                continue
            pl = Plugin(p, lang, data_dir, localization)
            pl.name = Path(n).name  # keep the caller's casing (Windows file names are case-insensitive)
            self.plugins.append(pl)
        self._index: dict[str, dict[tuple[str, int], Record]] = {}

    def index(self, rtype: str) -> dict[tuple[str, int], Record]:
        """Winning (last-loaded) top-level record of the given type, keyed by lowercase form key."""
        if rtype not in self._index:
            idx = {}
            for pl in self.plugins:
                for rec in pl.top_records(rtype):
                    idx[kl(rec.key)] = rec
            self._index[rtype] = idx
        return self._index[rtype]

    def lookup(self, key: tuple[str, int], types: list[str]) -> Record | None:
        for t in types:
            r = self.index(t).get(kl(key))
            if r is not None:
                return r
        return None

    def describe(self, key: tuple[str, int], types: list[str]) -> dict:
        r = self.lookup(key, types)
        d = {"form": fmt_ref(key)}
        if r is not None:
            d["type"] = r.type
            d["editorId"] = r.edid()
            full = r.plugin.lstring(r.get("FULL"))
            if full:
                d["name"] = full
        return d

    # ---- cells ----------------------------------------------------------------------------
    def iter_cells(self, pl: Plugin):
        """Yield (Record, worldspace_key_or_None) for every CELL record in the plugin; skips children."""
        if "CELL" in pl.top:
            off, size = pl.top["CELL"]
            for item in pl.walk(off + 24, off + size, descend=lambda l, gt: gt in (2, 3)):
                if item[0] == "REC" and item[1].type == "CELL":
                    yield item[1], None
        if "WRLD" in pl.top:
            off, size = pl.top["WRLD"]
            world = None
            for item in pl.walk(off + 24, off + size, descend=lambda l, gt: gt in (1, 4, 5)):
                if item[0] == "REC":
                    if item[1].type == "WRLD":
                        world = item[1].key
                    elif item[1].type == "CELL":
                        yield item[1], world

    def find_cell_children(self, pl: Plugin, cell_key) -> list[tuple[int, int, int]]:
        """Return [(offset, size, gtype)] of the persistent/temporary children groups of the cell."""
        out = []
        for top in ("CELL", "WRLD"):
            if top not in pl.top:
                continue
            off, size = pl.top[top]
            for item in pl.walk(off + 24, off + size, descend=lambda l, gt: gt in (1, 2, 3, 4, 5)):
                if item[0] == "GRUP" and item[4] == 6:
                    label_fid = struct.unpack("<I", item[3])[0]
                    if keyeq(pl.resolve(label_fid), cell_key):
                        g_off, g_size = item[1], item[2]
                        for sub in pl.walk(g_off + 24, g_off + g_size, descend=None):
                            if sub[0] == "GRUP" and sub[4] in (8, 9, 10):
                                out.append((sub[1], sub[2], sub[4]))
        return out

    def cell_record(self, cell_key) -> tuple[Record | None, object]:
        win, world = None, None
        for pl in self.plugins:
            for rec, w in self.iter_cells(pl):
                if keyeq(rec.key, cell_key):
                    win, world = rec, w
        return win, world

    def cell_refs(self, cell_key, types=("REFR",)) -> dict[tuple[str, int], tuple[Record, int]]:
        """Placed references of a cell (later plugins override earlier ones). For exterior cells this
        includes the worldspace's persistent references whose position falls inside the cell's grid square
        (the game stores those in the worldspace's persistent cell, not under the cell itself)."""
        refs: dict[tuple[str, int], tuple[Record, int]] = {}
        for pl in self.plugins:
            for g_off, g_size, gtype in self.find_cell_children(pl, cell_key):
                for item in pl.walk(g_off + 24, g_off + g_size, descend=None):
                    if item[0] == "REC" and item[1].type in types:
                        refs[kl(item[1].key)] = (item[1], gtype)
        crec, world = self.cell_record(cell_key)
        xclc = crec.get("XCLC") if crec is not None else None
        if world and xclc and len(xclc) >= 8:
            gx, gy = struct.unpack_from("<ii", xclc, 0)
            for rec in self.world_persistent_refs(world):
                pos = rec.get("DATA")
                if pos and len(pos) >= 8:
                    x, y = struct.unpack_from("<ff", pos, 0)
                    if math.floor(x / 4096.0) == gx and math.floor(y / 4096.0) == gy:
                        refs[kl(rec.key)] = (rec, 8)
        return refs

    def world_persistent_refs(self, world_key):
        """Winning REFR records stored in the worldspace's persistent cell, across the load order."""
        cache = self.__dict__.setdefault("_wpr", {})
        k = kl(world_key)
        if k in cache:
            return cache[k]
        win: dict[tuple[str, int], Record] = {}
        for pl in self.plugins:
            if "WRLD" not in pl.top:
                continue
            off, size = pl.top["WRLD"]
            for item in pl.walk(off + 24, off + size, descend=None):
                if item[0] != "GRUP" or item[4] != 1:
                    continue
                if not keyeq(pl.resolve(struct.unpack("<I", item[3])[0]), world_key):
                    continue
                for sub in pl.walk(item[1] + 24, item[1] + item[2], descend=None):
                    if sub[0] == "GRUP" and sub[4] == 6:  # children of the persistent cell (direct child)
                        for g in pl.walk(sub[1] + 24, sub[1] + sub[2], descend=None):
                            if g[0] == "GRUP" and g[4] == 8:
                                for r in pl.walk(g[1] + 24, g[1] + g[2], descend=None):
                                    if r[0] == "REC" and r[1].type == "REFR":
                                        win[kl(r[1].key)] = r[1]
        cache[k] = list(win.values())
        return cache[k]

    def ref_cells(self) -> dict[tuple[str, int], tuple[tuple[str, int], Record]]:
        """Placed REFR -> (key of the cell whose children group holds it, the REFR record), winning records in
        load order. Built once, on first use: it walks every cell and worldspace in the load order."""
        if "_ref_cells" not in self.__dict__:
            idx = {}
            for pl in self.plugins:
                for top in ("CELL", "WRLD"):
                    if top not in pl.top:
                        continue
                    off, size = pl.top[top]
                    cell = None
                    for item in pl.walk(off + 24, off + size, descend=lambda l, gt: True):
                        if item[0] == "GRUP" and item[4] == 6:
                            cell = pl.resolve(struct.unpack("<I", item[3])[0])
                        elif item[0] == "REC" and item[1].type == "REFR" and cell is not None:
                            idx[kl(item[1].key)] = (cell, item[1])
            self._ref_cells = idx
        return self._ref_cells

    def exterior_cells(self) -> dict[tuple, Record]:
        """(worldspace key, grid x, grid y) -> the exterior CELL record of that grid square (winning records)."""
        if "_ext_cells" not in self.__dict__:
            idx = {}
            for pl in self.plugins:
                for rec, world in self.iter_cells(pl):
                    if world is None:
                        continue
                    xclc = rec.get("XCLC")
                    if not xclc or len(xclc) < 8:
                        continue
                    gx, gy = struct.unpack_from("<ii", xclc, 0)
                    idx[(kl(world), gx, gy)] = rec
            self._ext_cells = idx
        return self._ext_cells


# --------------------------------------------------------------------------------------------
# Decoders
# --------------------------------------------------------------------------------------------
def flags_list(value: int, table: dict[int, str]) -> list[str]:
    out = [name for bit, name in table.items() if value & bit]
    unknown = value & ~sum(table)
    if unknown:
        out.append(f"0x{unknown:X}")
    return out


def decode_cell(lo: LoadOrder, rec: Record, world) -> dict:
    pl = rec.plugin
    d = {
        "cell": fmt_ref(rec.key),
        "editorId": rec.edid(),
        "name": pl.lstring(rec.get("FULL")),
        "definedIn": pl.name,
        "worldspace": fmt_ref(world) if world else None,
    }
    data = rec.get("DATA")
    if data:
        fl = data[0] | ((data[1] << 8) if len(data) > 1 else 0)
        d["flags"] = flags_list(fl, CELL_FLAGS)
        d["interior"] = bool(fl & 1)
    xclc = rec.get("XCLC")
    if world and xclc and len(xclc) >= 8:
        d["grid"] = list(struct.unpack_from("<ii", xclc, 0))  # exterior cell: its grid square in the worldspace
    xown = rec.get("XOWN")
    d["owner"] = lo.describe(pl.resolve(struct.unpack_from("<I", xown)[0]), ["FACT", "NPC_"]) if xown else None
    xlcn = rec.get("XLCN")
    if xlcn:
        loc = lo.describe(pl.resolve(struct.unpack_from("<I", xlcn)[0]), ["LCTN"])
        lrec = lo.lookup(parse_ref(loc["form"]), ["LCTN"])
        if lrec is not None:
            loc["keywords"] = keyword_edids(lo, lrec)
        d["location"] = loc
    else:
        d["location"] = None
    xezn = rec.get("XEZN")
    if xezn:
        ez = lo.describe(pl.resolve(struct.unpack_from("<I", xezn)[0]), ["ECZN"])
        erec = lo.lookup(parse_ref(ez["form"]), ["ECZN"])
        if erec is not None:
            ed = erec.get("DATA")
            if ed and len(ed) >= 11:
                ez["flags"] = flags_list(ed[10], ECZN_FLAGS)
                ez["minLevel"] = ed[9]
        d["encounterZone"] = ez
    else:
        d["encounterZone"] = None
    return d


def keyword_edids(lo: LoadOrder, rec: Record) -> list[str]:
    kw = rec.get("KWDA")
    if not kw:
        return []
    out = []
    kidx = lo.index("KYWD")
    for i in range(len(kw) // 4):
        key = rec.plugin.resolve(struct.unpack_from("<I", kw, i * 4)[0])
        k = kidx.get(kl(key))
        out.append((k.edid() if k else None) or fmt_ref(key))
    return out


def decode_cont(rec: Record) -> dict:
    d = {"base": fmt_ref(rec.key), "baseEditorId": rec.edid(), "baseName": rec.plugin.lstring(rec.get("FULL"))}
    data = rec.get("DATA")
    fl = data[0] if data else 0
    d["respawns"] = bool(fl & CONT_FLAG_RESPAWNS)
    d["baseFlags"] = fl
    d["initialItems"] = len(rec.get_all("CNTO"))
    scripts = vmad_scripts(rec.get("VMAD"))
    if scripts:
        d["baseScripts"] = scripts
    return d


def vmad_scripts(vmad: bytes | None) -> list[str]:
    """Names of the Papyrus scripts attached via VMAD (fragments ignored)."""
    return [name for name, _props in vmad_decode(vmad)]


def vmad_decode(vmad: bytes | None) -> list[tuple[str, dict]]:
    """Scripts attached via VMAD with the properties set on this record: name -> value. Object values are
    raw form ids of this plugin (resolve them with Plugin.resolve); arrays are lists. Fragments ignored."""
    out: list[tuple[str, dict]] = []
    if not vmad or len(vmad) < 6:
        return out
    try:
        version, obj_format, count = struct.unpack_from("<hhH", vmad, 0)
        p = 6

        def wstr(p):
            ln = struct.unpack_from("<H", vmad, p)[0]
            return vmad[p + 2:p + 2 + ln].decode("cp1252", "replace"), p + 2 + ln

        def obj(p):
            fid = struct.unpack_from("<I", vmad, p + (0 if obj_format == 1 else 4))[0]
            return ("form", fid), p + 8

        for _ in range(count):
            name, p = wstr(p)
            if version >= 4:
                p += 1
            props = {}
            out.append((name, props))
            nprops = struct.unpack_from("<H", vmad, p)[0]
            p += 2
            for _ in range(nprops):
                pname, p = wstr(p)
                ptype = vmad[p]
                p += 2 if version >= 4 else 1
                if ptype == 1:
                    props[pname], p = obj(p)
                elif ptype == 2:
                    props[pname], p = wstr(p)
                elif ptype == 3:
                    props[pname] = struct.unpack_from("<i", vmad, p)[0]
                    p += 4
                elif ptype == 4:
                    props[pname] = struct.unpack_from("<f", vmad, p)[0]
                    p += 4
                elif ptype == 5:
                    props[pname] = bool(vmad[p])
                    p += 1
                elif ptype in (11, 12, 13, 14, 15):
                    n = struct.unpack_from("<I", vmad, p)[0]
                    p += 4
                    vals = []
                    for _ in range(n):
                        if ptype == 11:
                            v, p = obj(p)
                        elif ptype == 12:
                            v, p = wstr(p)
                        elif ptype == 13:
                            v, p = struct.unpack_from("<i", vmad, p)[0], p + 4
                        elif ptype == 14:
                            v, p = struct.unpack_from("<f", vmad, p)[0], p + 4
                        else:
                            v, p = bool(vmad[p]), p + 1
                        vals.append(v)
                    props[pname] = vals
                else:
                    return out  # unknown property type: stop, keep what we have
        return out
    except (struct.error, IndexError):
        return out


def _removed_by_mod(rec: Record) -> bool:
    """Static markers of xEdit undelete-and-disable, as in game::IsUndeletedRef (DESIGN §9.1)."""
    xesp = rec.get("XESP")
    if xesp and len(xesp) >= 8 and xesp[4] & 1:
        if kl(rec.plugin.resolve(struct.unpack_from("<I", xesp)[0])) == ("skyrim.esm", 0x14):
            return True
    data = rec.get("DATA")
    return bool(rec.flags & REC_FLAG_INITIALLY_DISABLED and data and len(data) >= 12
                and struct.unpack_from("<f", data, 8)[0] < -29000)


def _starts_disabled(rec: Record, cell_refs: dict | None, depth: int = 0) -> bool | None:
    """Whether the ref is disabled when the game starts: own 'initially disabled' flag, else derived
    from its enable-parent chain (only resolvable when the parent is in the same cell)."""
    if rec.flags & REC_FLAG_INITIALLY_DISABLED:
        return True
    xesp = rec.get("XESP")
    if not xesp:
        return False
    if depth > 16 or cell_refs is None:
        return None
    parent = cell_refs.get(kl(rec.plugin.resolve(struct.unpack_from("<I", xesp, 0)[0])))
    if parent is None:
        return None
    pd = _starts_disabled(parent[0], cell_refs, depth + 1)
    if pd is None:
        return None
    opposite = len(xesp) >= 8 and bool(struct.unpack_from("<I", xesp, 4)[0] & 1)
    return (not pd) if opposite else pd


def decode_ref(lo: LoadOrder, rec: Record, base_types: list[str], cell_refs: dict | None = None) -> dict | None:
    pl = rec.plugin
    name = rec.get("NAME")
    if not name:
        return None
    base_key = pl.resolve(struct.unpack_from("<I", name)[0])
    base = lo.lookup(base_key, base_types)
    if base is None:
        return None
    d = {"ref": fmt_ref(rec.key), "refEditorId": rec.edid(), "definedIn": pl.name, "baseType": base.type}
    if base.type == "CONT":
        d.update(decode_cont(base))
    else:
        d.update({"base": fmt_ref(base.key), "baseEditorId": base.edid(),
                  "baseName": base.plugin.lstring(base.get("FULL"))})
    d["initiallyDisabled"] = bool(rec.flags & REC_FLAG_INITIALLY_DISABLED)
    d["persistent"] = bool(rec.flags & REC_FLAG_PERSISTENT)
    d["deleted"] = bool(rec.flags & REC_FLAG_DELETED)
    xesp = rec.get("XESP")
    if xesp:
        parent_key = pl.resolve(struct.unpack_from("<I", xesp, 0)[0])
        eflags = struct.unpack_from("<I", xesp, 4)[0] if len(xesp) >= 8 else 0
        ep = {"ref": fmt_ref(parent_key), "oppositeOfParent": bool(eflags & 1), "popIn": bool(eflags & 2)}
        parent = cell_refs.get(kl(parent_key)) if cell_refs is not None else None
        if parent is not None:
            prec = parent[0]
            ep["editorId"] = prec.edid()
            pname = prec.get("NAME")
            if pname:
                ep["base"] = fmt_ref(prec.plugin.resolve(struct.unpack_from("<I", pname)[0]))
            ep["initiallyDisabled"] = bool(prec.flags & REC_FLAG_INITIALLY_DISABLED)
        else:
            ep["inThisCell"] = False
        d["enableParent"] = ep
    else:
        d["enableParent"] = None
    d["startsDisabled"] = _starts_disabled(rec, cell_refs)
    if _removed_by_mod(rec):
        d["removedByMod"] = True
        d["startsDisabled"] = True
    xown = rec.get("XOWN")
    if xown:
        d["owner"] = lo.describe(pl.resolve(struct.unpack_from("<I", xown)[0]), ["FACT", "NPC_"])
    ref_scripts = vmad_scripts(rec.get("VMAD"))
    if ref_scripts:
        d["refScripts"] = ref_scripts
    xlck = rec.get("XLCK")
    if xlck:
        d["lockLevel"] = xlck[0]
    pos = rec.get("DATA")
    if pos and len(pos) >= 24:
        x, y, z, rx, ry, rz = struct.unpack_from("<6f", pos)
        d["position"] = [round(x, 1), round(y, 1), round(z, 1)]
        d["rotationZDeg"] = round(math.degrees(rz), 1)
    return d


def default_load_order(data_dir: Path) -> list[str]:
    names = [n for n in BASE_MASTERS if (data_dir / n).exists()]
    ccc = data_dir.parent / "Skyrim.ccc"
    cc: list[str] = []
    if ccc.exists():
        for line in ccc.read_text(encoding="utf-8", errors="replace").splitlines():
            line = line.strip()
            if line and (data_dir / line).exists():
                cc.append(line)
    present = sorted(p.name for p in data_dir.iterdir()
                     if p.name.lower().startswith("cc") and p.suffix.lower() in (".esm", ".esl"))
    lower = {c.lower() for c in cc}
    cc += [p for p in present if p.lower() not in lower]
    # Keep the canonical casing from Skyrim.ccc (e.g. "ccBGSSSE001-Fish.esm"): that is how the game
    # and other plugins' master lists name the file, even when Steam stored it in lower case.
    return names + cc


def build_load_order(args) -> LoadOrder:
    data_dir = None
    if args.data:
        data_dir = Path(args.data)
    else:
        for c in DEFAULT_DATA_DIRS:
            if c and (Path(c) / "Skyrim.esm").exists():
                data_dir = Path(c)
                break
    if data_dir is None or not data_dir.exists():
        sys.exit("Skyrim Data directory not found; pass --data or set DOVASTASH_SKYRIM_DATA")
    if args.plugins:
        names = [n.strip() for n in args.plugins.split(",") if n.strip()]
    elif args.vanilla_only:
        names = [n for n in BASE_MASTERS if (data_dir / n).exists()]
    else:
        names = default_load_order(data_dir)
    localization = {}
    if getattr(args, "mo2", None) or getattr(args, "profile", None):
        instance = Path(args.mo2 or os.environ.get("DOVASTASH_MO2") or DEFAULT_MO2)
        names = mo2_load_order(instance, args.profile, data_dir, names, localization=localization)
    names += args.add or []
    return LoadOrder(data_dir, names, args.lang, localization)


def cell_never_resets(lo: LoadOrder, cell_key) -> bool:
    """The cell's encounter zone has the NeverResets flag (what the plugin checks before using a respawning container)."""
    crec, _world = lo.cell_record(cell_key)
    xezn = crec.get("XEZN") if crec is not None else None
    if not xezn:
        return False
    erec = lo.lookup(crec.plugin.resolve(struct.unpack_from("<I", xezn)[0]), ["ECZN"])
    ed = erec.get("DATA") if erec is not None else None
    return bool(ed and len(ed) >= 11 and ed[10] & 0x01)


DEFAULT_MO2 = r"E:\modding\Kexodus Skyrim"  # the developer's instance, as in stress_loot.py and tools/autotest/run.ps1


def _index_localization(root: Path, files: dict[str, Path]) -> None:
    """First MO2 winner per virtual path. A translation can live in a different mod than its plugin."""
    if not root.is_dir():
        return
    for path in root.iterdir():
        name = path.name.casefold()
        if name.endswith(".bsa") and path.is_file():
            files.setdefault(name, path)
        elif name == "strings" and path.is_dir():
            for table in path.iterdir():
                if table.suffix.casefold() in (".strings", ".dlstrings", ".ilstrings") and table.is_file():
                    files.setdefault("strings/" + table.name.casefold(), table)


def mo2_load_order(instance: Path, profile: str | None, data_dir: Path, base: list[str],
                   *, localization: dict[str, Path] | None = None) -> list[str]:
    """The load order an MO2 profile gives the game, as the editor reads it: `base` (the game's own masters and
    Creation Club files) then the profile's enabled plugins (plugins.txt, in order), each taken from the overwrite
    folder or the highest-priority enabled mod that has it (modlist.txt, top wins), else from the game's Data."""
    if not (instance / "ModOrganizer.ini").exists():
        sys.exit(f"No MO2 instance at {instance}: set DOVASTASH_MO2 or pass --mo2 <instance folder>")
    if not profile:
        sys.exit("--mo2 needs --profile <name> (a folder under profiles)")
    pdir = instance / "profiles" / profile
    if not (pdir / "modlist.txt").exists():
        sys.exit(f"MO2 profile {profile!r} not found ({pdir / 'modlist.txt'})")
    mods_dir = instance / "mods"
    for line in (instance / "ModOrganizer.ini").read_text(encoding="utf-8", errors="replace").splitlines():
        if line.startswith("mod_directory="):  # an instance that keeps its mods elsewhere
            value = line.split("=", 1)[1].strip().replace("%BASE_DIR%", str(instance)).removeprefix("@ByteArray(").removesuffix(")")
            if value:
                mods_dir = Path(value)
    roots = [instance / "overwrite"]
    for line in (pdir / "modlist.txt").read_text(encoding="utf-8-sig", errors="replace").splitlines():
        if line.startswith("+"):
            roots.append(mods_dir / line[1:].strip())
    if localization is not None:
        # Share one index across the load order instead of probing every mod for every localized name.
        for root in roots:
            _index_localization(root, localization)
    enabled = []
    plugins_txt = pdir / "plugins.txt"
    if plugins_txt.exists():
        for line in plugins_txt.read_text(encoding="utf-8-sig", errors="replace").splitlines():
            if line.startswith("*") and line[1:].strip():
                enabled.append(line[1:].strip())

    def resolve(name: str) -> str:
        for root in roots:
            p = root / name
            if p.exists():
                return str(p)
        return name

    seen = {Path(n).name.lower() for n in base}
    names = [resolve(n) for n in base]
    for n in enabled:
        if n.lower() not in seen:
            seen.add(n.lower())
            names.append(resolve(n))
    return names


# --------------------------------------------------------------------------------------------
# Commands
# --------------------------------------------------------------------------------------------
def cmd_plugins(lo: LoadOrder, args):
    return [{"plugin": p.name, "masters": p.masters, "light": p.light, "localized": p.localized,
             "master": bool(p.header_flags & TES4_FLAG_MASTER)} for p in lo.plugins]


def cmd_keywords(lo: LoadOrder, args):
    idx = lo.index("KYWD")
    by_edid = {}
    for rec in idx.values():
        e = rec.edid()
        if e:
            by_edid[e.lower()] = (e, fmt_ref(rec.key), rec.plugin.name)
    if args.check:
        res = {"found": {}, "missing": []}
        for name in args.check:
            for n in name.split(","):
                n = n.strip()
                if not n:
                    continue
                hit = by_edid.get(n.lower())
                if hit:
                    res["found"][hit[0]] = hit[1]
                else:
                    res["missing"].append(n)
        return res
    f = (args.filter or "").lower()
    return {e: ref for e, ref, _ in sorted(by_edid.values()) if f in e.lower()}


def cmd_cells(lo: LoadOrder, args):
    needle = args.query.lower()
    hits = {}
    for pl in lo.plugins:
        for rec, world in lo.iter_cells(pl):
            e = rec.edid() or ""
            match = needle in e.lower()
            name = None
            if not match and args.names and rec.get("FULL") is not None:
                name = pl.lstring(rec.get("FULL")) or ""
                match = needle in name.lower()
            if match:
                k = kl(rec.key)
                hits[k] = {"cell": fmt_ref(rec.key), "editorId": e or None,
                           "name": name if name is not None else pl.lstring(rec.get("FULL")),
                           "worldspace": fmt_ref(world) if world else None,
                           "lastOverride": pl.name}
    return list(hits.values())


def resolve_cell_arg(lo: LoadOrder, s: str):
    if "|" in s:
        return parse_ref(s)
    for pl in lo.plugins:
        for rec, _w in lo.iter_cells(pl):
            if (rec.edid() or "").lower() == s.lower():
                return rec.key
    sys.exit(f"cell {s!r} not found (use the 'cells' subcommand to search)")


def cmd_cell(lo: LoadOrder, args):
    key = resolve_cell_arg(lo, args.cell)
    rec, world = lo.cell_record(key)
    if rec is None:
        sys.exit(f"cell {fmt_ref(key)} not found in the load order")
    out = decode_cell(lo, rec, world)
    base_types = ["CONT"] + [t.strip().upper() for t in (args.with_types or "").split(",") if t.strip()]
    refs = lo.cell_refs(key)
    rows = []
    for rrec, gtype in refs.values():
        d = decode_ref(lo, rrec, base_types, refs)
        if d is None:
            continue
        if d["deleted"] and not args.include_deleted:
            continue
        rows.append(d)
    rows.sort(key=lambda r: (r["baseType"] != "CONT", r.get("baseName") or "", r["ref"]))
    out["containers"] = [r for r in rows if r["baseType"] == "CONT"]
    # Multi-cell homes (DESIGN 6.7): from the home's other cells, only persistent references can be reached.
    for r in out["containers"]:
        r["reachableFromOtherCells"] = r["persistent"]
    out["persistentCount"] = sum(1 for r in out["containers"] if r["persistent"])
    # Fronts: activators whose default linked ref (XLKR, no keyword) is a container in this cell open that
    # container (shelves and racks in front of a hidden chest). Dova Stash binds the container behind them.
    by_ref = {r["ref"]: r for r in out["containers"]}
    for rrec, _gtype in refs.values():
        name = rrec.get("NAME")
        if not name or rrec.flags & REC_FLAG_DELETED:
            continue
        base = lo.lookup(rrec.plugin.resolve(struct.unpack_from("<I", name)[0]), ["ACTI"])
        if base is None:
            continue
        for xlkr in rrec.get_all("XLKR"):
            if len(xlkr) < 8 or struct.unpack_from("<I", xlkr, 0)[0] != 0:
                continue
            target = by_ref.get(fmt_ref(rrec.plugin.resolve(struct.unpack_from("<I", xlkr, 4)[0])))
            if target is not None:
                target.setdefault("openedBy", []).append({
                    "ref": fmt_ref(rrec.key), "baseEditorId": base.edid(),
                    "baseName": base.plugin.lstring(base.get("FULL"))})
    out["containerCount"] = len(out["containers"])
    out["respawningCount"] = sum(1 for r in out["containers"] if r.get("respawns"))
    others = [r for r in rows if r["baseType"] != "CONT"]
    if others:
        out["otherRefs"] = others
    displays = find_displays(lo, key, args.include_deleted)
    if displays:
        out["displays"] = displays
        counts = {}
        for d in displays:
            counts[d["kind"]] = counts.get(d["kind"], 0) + 1
        out["displayCounts"] = counts
    furniture, doors = find_furniture_and_doors(lo, refs, args.include_deleted)
    out["furniture"] = furniture
    out["furnitureCount"] = len(furniture)
    out["doors"] = doors
    out["doorCount"] = len(doors)
    return out


def _cell_info(lo: LoadOrder, cell_key, cache: dict) -> tuple[dict, tuple | None]:
    """(summary of a cell, its worldspace key or None for an interior). Summary: cell, editorId, name,
    worldspace and grid (exterior cells only)."""
    if cell_key not in cache:
        crec, world = lo.cell_record(cell_key)
        grid = None
        if crec is not None and world is not None:
            xclc = crec.get("XCLC")
            if xclc and len(xclc) >= 8:
                grid = list(struct.unpack_from("<ii", xclc, 0))
        cache[cell_key] = ({"cell": fmt_ref(cell_key), "editorId": crec.edid() if crec else None,
                            "name": crec.plugin.lstring(crec.get("FULL")) if crec else None,
                            "worldspace": fmt_ref(world) if world else None, "grid": grid}, world)
    return cache[cell_key]


def _leads_to(lo: LoadOrder, dest_key, group_cell, dest_rec, cache: dict) -> dict:
    """Where a door leads. The destination ref sits in group_cell's children group, which for an exterior is
    the worldspace's persistent cell; the real cell is the grid square its position falls in, so that is what
    is reported (the persistent cell only as persistentCell, when they differ)."""
    out = {"ref": fmt_ref(dest_key), "cell": None}
    if group_cell is None:
        return out
    summary, world = _cell_info(lo, group_cell, cache)
    out["cell"] = summary
    pos = dest_rec.get("DATA") if dest_rec is not None else None
    if world is not None and pos and len(pos) >= 8:
        x, y = struct.unpack_from("<ff", pos, 0)
        grid_rec = lo.exterior_cells().get((kl(world), math.floor(x / 4096.0), math.floor(y / 4096.0)))
        if grid_rec is not None:
            real, _w = _cell_info(lo, grid_rec.key, cache)
            if real["cell"] != summary["cell"]:
                out["cell"] = real
                out["persistentCell"] = summary
    return out


def find_furniture_and_doors(lo: LoadOrder, refs: dict, include_deleted=False) -> tuple[list[dict], list[dict]]:
    """Placed furniture (FURN bases, with the base's keywords: crafting stations, alchemy labs, racks) and doors
    with teleport data (DOOR bases with XTEL). A door's leadsTo is its destination ref and the cell that holds it."""
    furniture, doors = [], []
    cells = {}
    for rrec, _gtype in refs.values():
        if rrec.flags & REC_FLAG_DELETED and not include_deleted:
            continue
        name = rrec.get("NAME")
        if not name:
            continue
        base = lo.lookup(rrec.plugin.resolve(struct.unpack_from("<I", name)[0]), ["FURN", "DOOR"])
        if base is None:
            continue
        if base.type == "FURN":
            d = decode_ref(lo, rrec, ["FURN"], refs)
            furniture.append({
                "ref": fmt_ref(rrec.key), "baseEditorId": base.edid(),
                "baseName": base.plugin.lstring(base.get("FULL")),
                "keywords": keyword_edids(lo, base),
                "enableParent": d["enableParent"], "startsDisabled": d["startsDisabled"],
                "persistent": d["persistent"], "position": d.get("position")})
        else:
            xtel = rrec.get("XTEL")
            if not xtel or len(xtel) < 4:
                continue
            dest = rrec.plugin.resolve(struct.unpack_from("<I", xtel, 0)[0])
            group_cell, dest_rec = lo.ref_cells().get(kl(dest), (None, None))
            doors.append({
                "ref": fmt_ref(rrec.key), "baseEditorId": base.edid(),
                "leadsTo": _leads_to(lo, dest, group_cell, dest_rec, cells),
                "startsDisabled": _starts_disabled(rrec, refs)})
    furniture.sort(key=lambda r: (r["baseEditorId"] or "", r["ref"]))
    doors.sort(key=lambda r: r["ref"])
    return furniture, doors


DISPLAY_ITEM_TYPES = ["ARMO", "WEAP", "BOOK", "MISC", "ALCH", "INGR", "SLGM", "AMMO", "SCRL"]
RACK_TYPES = {1: "Any", 2: "Shield", 3: "NoDaggerOrBow", 4: "Dagger", 5: "LargeCase"}


# Which categories a display can take (DESIGN 8.4 "Categories on displays"; the same rule as
# src/core/src/DisplayCategories.cpp, keep the two in step): what a category can match, against what the display holds.
_W, _DAGGER, _BOW, _XBOW, _SHIELD, _WORN, _BOOK = 1, 2, 4, 8, 16, 32, 64
_ANY_WEAPON = _W | _DAGGER | _BOW | _XBOW
_WEAPTYPE_KEYWORDS = {"weaptypedagger": _DAGGER, "weaptypebow": _BOW | _XBOW, **{k: _W for k in (
    "weaptypesword", "weaptypewaraxe", "weaptypemace", "weaptypegreatsword", "weaptypebattleaxe", "weaptypewarhammer", "weaptypestaff")}}
_PIECE_KEYWORDS = {k.lower() for k in (
    "ArmorHelmet", "ArmorCuirass", "ArmorGauntlets", "ArmorBoots", "ArmorJewelry", "ClothingHead", "ClothingBody", "ClothingHands",
    "ClothingFeet", "ClothingRing", "ClothingNecklace", "ClothingCirclet", "VendorItemJewelry", "VendorItemClothing",
    "OCF_ArmorTypeHead_Main", "OCF_ArmorTypeBody_Main", "OCF_ArmorTypeHands_Main", "OCF_ArmorTypeFeet_Main", "OCF_HandTypeRing",
    "OCF_BodyTypeAmulet", "OCF_BodyTypeTorc", "OCF_BodyTypeHighNecklace", "OCF_HeadTypeCirclet", "OCF_HeadTypeCrown")}
_UNWORN_KEYWORDS = {k.lower() for k in (
    "ClothingRing", "ClothingNecklace", "OCF_HandTypeRing", "OCF_BodyTypeAmulet", "OCF_BodyTypeTorc", "OCF_BodyTypeHighNecklace")}


def _display_takes(kind, rack_type=None, crossbows=True):
    if kind == "rack":
        any_ = _W | _DAGGER | _BOW | (_XBOW if crossbows else 0)
        return {"Any": any_, "LargeCase": any_, "Shield": _SHIELD, "NoDaggerOrBow": _W, "Dagger": _DAGGER}.get(rack_type, any_ | _SHIELD)
    return {"mannequin": _WORN, "bookshelf": _BOOK}.get(kind, 0)


def _category_holds(m):
    if not m:
        return 0  # a grouping category matches nothing itself
    def low(key):
        return [str(v).lower() for v in _as_list(m.get(key, []))]
    types = {t.upper() for t in _as_list(m["formTypes"])} if "formTypes" in m else None
    weapon, armor, book = (types is None or t in types for t in ("WEAP", "ARMO", "BOOK"))
    if "weaponTypes" in m:
        armor = book = False
    if "armorTypes" in m:
        weapon = book = False
    if "bookTeaches" in m:
        weapon = armor = False
    if any(k in m for k in ("alchemy", "soulGem", "ammo")):
        weapon = armor = book = False  # potions, food, soul gems, ammo: on no display
    out = 0
    if weapon:
        w = _ANY_WEAPON
        if "weaponTypes" in m:
            w = 0
            for t in low("weaponTypes"):
                w |= {"onehanddagger": _DAGGER, "bow": _BOW, "crossbow": _XBOW, "handtohand": 0}.get(t, _W)
        anyk = low("keywordsAny")
        if anyk and all(k in _WEAPTYPE_KEYWORDS for k in anyk):
            bits = 0
            for k in anyk:
                bits |= _WEAPTYPE_KEYWORDS[k]
            w &= bits
        for k in low("keywordsAll"):
            if k in _WEAPTYPE_KEYWORDS:
                w &= _WEAPTYPE_KEYWORDS[k]
        out |= w
    if armor:
        shield = worn = True
        if "armorTypes" in m and not any(t in ("heavy", "light") for t in low("armorTypes")):
            shield = False  # shields are heavy or light armor
        for k in low("keywordsAll"):
            shield = shield and k not in _PIECE_KEYWORDS
            worn = worn and "shield" not in k and k not in _UNWORN_KEYWORDS
        if "armorshield" in low("keywordsNone"):
            shield = False
        if "keywordsAny" in m:
            anyk = low("keywordsAny")
            shield = shield and any("shield" in k or k not in _PIECE_KEYWORDS for k in anyk)
            worn = worn and any("shield" not in k and k not in _UNWORN_KEYWORDS for k in anyk)
        out |= (_SHIELD if shield else 0) | (_WORN if worn else 0)
    if book:
        out |= _BOOK
    return out


def _pattern_fits(pattern, category_defs, takes):
    """True / False, or None when the pattern matches no known category (besides groups)."""
    p, known = pattern.lower(), False
    for cid, c in category_defs.items():
        hit = p == "*" or cid == p or (p.endswith(".*") and (cid == p[:-2] or cid.startswith(p[:-1])))
        if not c.get("match") or not hit:
            continue
        known = True
        if _category_holds(c["match"]) & takes:
            return True
    return False if known else None


def _display_noun(kind, rack_type):
    if kind == "rack":
        return {"Shield": "shield rack", "Dagger": "dagger rack", "NoDaggerOrBow": "rack without daggers or bows",
                "LargeCase": "weapon case", "Any": "weapon rack"}.get(rack_type, "rack")
    return kind


def _category_name(pattern, category_defs):
    if pattern == "*":
        return "Everything"
    c = category_defs.get(pattern.lower()[:-2] if pattern.endswith(".*") else pattern.lower())
    return (c.get("name") or pattern) if c else pattern


def _scripts_with_props(lo: LoadOrder, rec: Record, base: Record) -> dict[str, dict]:
    """Script name (lower) -> properties: the base record's, overridden by the reference's. Object values are
    resolved to load-order keys."""
    merged: dict[str, dict] = {}
    for r in (base, rec):
        for name, props in vmad_decode(r.get("VMAD")):
            entry = merged.setdefault(name.lower(), {"name": name, "props": {}})
            for k, v in props.items():
                if isinstance(v, tuple):
                    v = ("form", r.plugin.resolve(v[1]))
                elif isinstance(v, list):
                    v = [("form", r.plugin.resolve(x[1])) if isinstance(x, tuple) else x for x in v]
                entry["props"][k] = v
    return merged


def _display_items(lo: LoadOrder, props: dict) -> list[dict]:
    """Playable item forms a script's properties point at (form lists expanded)."""
    items, seen = [], set()

    def add(key, depth=0):
        if kl(key) in seen:
            return
        rec = lo.lookup(key, DISPLAY_ITEM_TYPES)
        if rec is not None:
            seen.add(kl(key))
            items.append({"ref": fmt_ref(rec.key), "editorId": rec.edid(), "name": rec.plugin.lstring(rec.get("FULL"))})
            return
        flst = lo.lookup(key, ["FLST"]) if depth == 0 else None
        if flst is not None:
            for lnam in flst.get_all("LNAM"):
                add(flst.plugin.resolve(struct.unpack_from("<I", lnam)[0]), depth + 1)

    for v in props.values():
        for x in (v if isinstance(v, list) else [v]):
            if isinstance(x, tuple) and x[0] == "form":
                add(x[1])
    return items


def _is_bookshelf_script(name: str, props: dict) -> bool:
    """PlayerBookShelfContainerScript, or a home mod's copy of it (its book marker and trigger keywords)."""
    return name.lower() == "playerbookshelfcontainerscript" or ("BookShelfBook01" in props and "BookShelfTrigger01" in props)


def bookshelf_capacity(rec: Record, props: dict) -> int | None:
    """How many books the shelf shows, as its script counts them on its first cell load (CountMaxBooks): the
    markers linked with BookShelfBook01, BookShelfBook02... up to the first one missing. None if the script has
    no BookShelfBook01 keyword."""
    links = {}
    for x in rec.get_all("XLKR"):
        if len(x) >= 8:
            kw, target = struct.unpack_from("<II", x)
            if kw:
                links[kl(rec.plugin.resolve(kw))] = target
    n = 0
    for i in range(1, 19):
        v = props.get(f"BookShelfBook{i:02}")
        if not (isinstance(v, tuple) and v[0] == "form"):
            return None if i == 1 else n
        if kl(v[1]) not in links:
            return n
        n += 1
    return n


def find_displays(lo: LoadOrder, cell_key, include_deleted=False) -> list[dict]:
    """Displays Dova Stash fills (DESIGN 8.4), as far as the plugin files show them: vanilla weapon racks
    (WeaponRackActivateSCRIPT), mannequins (MannequinActivatorSCRIPT), bookshelves
    (PlayerBookShelfContainerScript and copies of it, with the number of books they show), plaques whose script
    points at items ("item"; in game it also needs a 'placed' flag, which is rarely set in the plugin) and
    containers whose script points at items ("case"; in game it also needs an OnItemAdded event)."""
    out = []
    refs = lo.cell_refs(cell_key, ("REFR", "ACHR"))
    for rec, _gtype in refs.values():
        name = rec.get("NAME")
        if not name or (rec.flags & REC_FLAG_DELETED and not include_deleted):
            continue
        base = lo.lookup(rec.plugin.resolve(struct.unpack_from("<I", name)[0]), ["ACTI", "CONT", "NPC_", "MSTT", "STAT"])
        if base is None:
            continue
        scripts = _scripts_with_props(lo, rec, base)
        if not scripts:
            continue
        d = {"ref": fmt_ref(rec.key), "baseType": base.type, "baseEditorId": base.edid(), "baseName": base.plugin.lstring(base.get("FULL"))}
        rack = scripts.get("weaponrackactivatescript")
        if rec.type == "ACHR" or base.type == "NPC_":
            if "mannequinactivatorscript" in scripts:
                out.append({**d, "kind": "mannequin", "script": scripts["mannequinactivatorscript"]["name"]})
            continue
        if rack is not None:
            props = rack["props"]
            rtype = 3 if props.get("Patch14COARacks") else props.get("RackType", 1)
            pos = rec.get("DATA")
            out.append({**d, "kind": "rack", "rackType": RACK_TYPES.get(rtype, f"unknown ({rtype})"), "script": rack["name"],
                        "_slot": (rtype, struct.unpack_from("<3f", pos) if pos and len(pos) >= 12 else None, rec.key[1])})
            continue
        shelf = next((e for e in scripts.values() if base.type == "CONT" and _is_bookshelf_script(e["name"], e["props"])), None)
        if shelf is not None:
            out.append({**d, "kind": "bookshelf", "capacity": bookshelf_capacity(rec, shelf["props"]), "script": shelf["name"]})
            continue
        for entry in scripts.values():
            items = _display_items(lo, entry["props"])
            if items:
                out.append({**d, "kind": "case" if base.type == "CONT" else "item", "script": entry["name"], "items": items})
                break
    group_plaques(out)
    out.sort(key=lambda r: (r["kind"], r.get("baseEditorId") or "", r["ref"]))
    return out


PLAQUE_REACH = 16.0  # core::kPlaqueReach


def group_plaques(displays: list[dict]) -> None:
    """Shield plaques (DESIGN 8.4, the same rule as core::GroupPlaques, keep the two in step): racks of type Shield or
    NoDaggerOrBow within PLAQUE_REACH of one another are one plaque, keyed by its shield rack (the lowest form id without
    one; two shield racks on one spot: each side rack goes to the one nearest by form id). Sets "plaque" (the key's ref)
    on each slot; drops the helper "_slot". A slot inside a display case is not judged here."""
    slots = [d for d in displays if d.get("_slot") and d["_slot"][0] in (2, 3) and d["_slot"][1] is not None]
    seen = set()
    for i, a in enumerate(slots):
        if i in seen:
            continue
        cluster, todo = [i], [i]
        seen.add(i)
        while todo:
            x = slots[todo.pop()]["_slot"][1]
            for j, b in enumerate(slots):
                if j not in seen and math.dist(x, b["_slot"][1]) <= PLAQUE_REACH:
                    seen.add(j)
                    cluster.append(j)
                    todo.append(j)
        if len(cluster) < 2:
            continue
        shields = [j for j in cluster if slots[j]["_slot"][0] == 2]
        if not shields:
            key = min(cluster, key=lambda j: slots[j]["_slot"][2])
            for j in cluster:
                slots[j]["plaque"] = slots[key]["ref"]
            continue
        owner = {j: min(shields, key=lambda s: (abs(slots[j]["_slot"][2] - slots[s]["_slot"][2]), slots[s]["_slot"][2])) for j in cluster}
        for j, s in owner.items():
            if sum(1 for o in owner.values() if o == s) >= 2:
                slots[j]["plaque"] = slots[s]["ref"]
    for d in displays:
        d.pop("_slot", None)


def cmd_ref(lo: LoadOrder, args):
    key = parse_ref(args.ref)
    want = kl(key)
    found = None
    for pl in lo.plugins:
        for top in ("CELL", "WRLD"):
            if top not in pl.top:
                continue
            off, size = pl.top[top]
            cell = None
            for item in pl.walk(off + 24, off + size, descend=lambda l, gt: True):
                if item[0] == "GRUP" and item[4] == 6:
                    cell = pl.resolve(struct.unpack("<I", item[3])[0])
                elif item[0] == "REC" and item[1].type in ("REFR", "ACHR") and kl(item[1].key) == want:
                    found = (item[1], cell)
    if not found:
        sys.exit(f"reference {args.ref} not found")
    rec, cell = found
    d = decode_ref(lo, rec, ["CONT", "FURN", "ACTI", "STAT", "MSTT", "DOOR", "LIGH", "MISC", "NPC_", "FLOR",
                              "TACT", "IDLM", "MOVS"] + ITEM_TYPES) or {"ref": fmt_ref(rec.key), "baseType": None}
    d["cell"] = fmt_ref(cell) if cell else None
    if cell:
        crec, _ = lo.cell_record(cell)
        d["cellEditorId"] = crec.edid() if crec else None
    return d


def cmd_keyword_usage(lo: LoadOrder, args):
    kidx = lo.index("KYWD")
    wanted = {}
    for n in args.keywords:
        for k in n.split(","):
            k = k.strip()
            if k:
                wanted[k.lower()] = k
    key_to_name = {}
    for rec in kidx.values():
        e = rec.edid()
        if e and e.lower() in wanted:
            key_to_name[kl(rec.key)] = e
    res = {wanted[w]: ({} if w in {v.lower() for v in key_to_name.values()} else "MISSING") for w in wanted}
    samples: dict[str, list[str]] = {}
    types = [t.strip().upper() for t in args.types.split(",")] if args.types else ITEM_TYPES
    for t in types:
        for rec in lo.index(t).values():
            kw = rec.get("KWDA")
            if not kw:
                continue
            for i in range(len(kw) // 4):
                k = kl(rec.plugin.resolve(struct.unpack_from("<I", kw, i * 4)[0]))
                name = key_to_name.get(k)
                if name:
                    res[name][t] = res[name].get(t, 0) + 1
                    s = samples.setdefault(name, [])
                    if len(s) < args.samples:
                        s.append(rec.edid() or fmt_ref(rec.key))
    return {"usage": res, "samples": samples}


# --------------------------------------------------------------------------------------------
# check: validate Dova Stash layout/template and category files against the load order
# --------------------------------------------------------------------------------------------
ENUMS = {
    "weaponTypes": ["HandToHand", "OneHandSword", "OneHandDagger", "OneHandAxe", "OneHandMace", "TwoHandSword",
                    "TwoHandAxe", "Bow", "Staff", "Crossbow"],
    "armorTypes": ["Light", "Heavy", "Clothing"],
    "bookTeaches": ["None", "Skill", "Spell"],
    "alchemy": ["Potion", "Poison", "Food"],
    "soulGem": ["Empty", "Filled"],
    "ammo": ["Arrow", "Bolt"],
}
MATCH_KEYS = {"formTypes", "keywordsAny", "keywordsAll", "keywordsNone", "forms", "formLists", "plugins",
              "weaponTypes", "armorTypes", "bookTeaches", "alchemy", "soulGem", "enchanted", "ammo",
              "nameContains", "nameNone", "categories", "any", "all", "not"}  # the last six: player filters (DESIGN 7.3)
CATEGORY_ID = re.compile(r"[a-zA-Z0-9_-]+(?:\.[a-zA-Z0-9_-]+)*")
CELLS_KEYS = {"cell", "label", "master", "note"}
LAYOUT_KEYS = {"$schema", "name", "note", "author", "version", "priority", "requires", "conflicts", "replaces", "cell", "cells", "master",
               "containers",
               "displays", "autoFill", "manualFill", "fillDisplays", "doors", "keep", "categories", "learned", "declined", "names", "basedOn", "autoDraft", "hiddenTemplates", "outfits"}
DOOR_KEYS = {"ref", "label", "restock", "note"}
# "autoFill" (DESIGN 8.4): "All", "Off", or a switch name or a list of them: a display kind, or "unique" (every display made
# for its own items, set up or not). The older "fillDisplays" ("UniquesOnly", kind names) is still read and rewritten.
FILL_DISPLAYS = {"all", "off"}
FILL_SWITCHES = ("rack", "mannequin", "item", "case", "bookshelf", "unique")
OLD_FILL_DISPLAYS = {"all", "uniquesonly", "off"}
PLAYER_ONLY_KEYS = ("learned", "declined", "basedOn", "hiddenTemplates")
KEEP_KEYS = {"inherit", "always", "never", "restock", "quotas", "rules"}
COUNTED_KEYS = {"category", "keywordsAny", "forms", "count", "note"}  # a counted keep entry or a restock target
QUOTA_KEYS = {"category", "keywordsAny", "forms", "quota", "count", "restock", "note"}  # older files' "quotas"/"rules"
KEEP_TOKENS = {"equipped", "favorited", "quest"}
SELF_SORTING_KEYS = {"plugin", "name", "note", "cells", "containers", "reason"}
PLUGIN_EXTS = (".esp", ".esm", ".esl")


def _is_plugin_name(s):
    return isinstance(s, str) and len(s) > 4 and s.lower().endswith(PLUGIN_EXTS) and not any(c in s for c in "|/\\")


CONTAINER_KEYS = {"ref", "label", "note", "categories", "ignored", "forms", "sell"}
DISPLAY_KEYS = {"ref", "kind", "label", "note", "categories", "items", "only", "set", "outfit", "ignored", "learned", "putBack"}
OUTFIT_KEYS = {"id", "name", "pieces"}
OUTFIT_ID = re.compile(r"^[a-z0-9](?:[a-z0-9-]{0,62}[a-z0-9])?$")
DISPLAY_KINDS = {"rack", "mannequin", "item", "case", "bookshelf"}


def _as_list(v):
    return v if isinstance(v, list) else [v]


def _pattern_known(cat, category_ids):
    # Same rules as the plugin: "*" is everything, "x.*" is x and everything below it, ids ignore case.
    if cat == "*":
        return True
    ids = {x.lower() for x in category_ids}
    c = cat.lower()
    if c.endswith(".*"):
        base = c[:-2]
        return any(x == base or x.startswith(base + ".") for x in ids)
    return c in ids


def _check_ref_syntax(s, where, errors):
    try:
        plugin, fid = parse_ref(s)
    except (ValueError, AttributeError):
        errors.append(f"{where}: malformed form ref {s!r} (expected 'Plugin.esm|0x00ABCDEF')")
        return None
    plugin = plugin.strip()
    if not _is_plugin_name(plugin) or not 0 <= fid <= 0xFFFFFF:
        errors.append(f"{where}: malformed form ref {s!r} (expected a plugin name and a local form id)")
        return None
    if not re.fullmatch(r"0[xX][0-9a-fA-F]+", s.split("|", 1)[1].strip()):
        errors.append(f"{where}: form id in {s!r} must be hex with a 0x prefix")
        return None
    return plugin, fid


def read_kid_keywords(paths):
    """Keyword EditorIDs that KID creates at runtime: from *_KID.ini files ('Keyword = Name|Type|...' lines; a
    directory is searched recursively) or a keyword list (one per line, first column; # comments, as
    tests/data/ocf_keywords.txt)."""
    out = set()
    for raw in paths or []:
        p = Path(raw)
        files = sorted(p.rglob("*_KID.ini")) if p.is_dir() else [p]
        for f in files:
            try:
                text = f.read_text(encoding="utf-8", errors="replace")
            except OSError:
                print(f"warning: --kid {f}: cannot read", file=sys.stderr)
                continue
            ini = f.suffix.lower() == ".ini"
            for line in text.splitlines():
                line = line.strip()
                if ini:
                    m = re.match(r"^Keyword\s*=\s*([^|;#]+)", line)
                    if m:
                        out.add(m.group(1).strip().lower())
                elif line and not line.startswith("#"):
                    out.add(line.split()[0].lower())
    return out


def keyword_warnings(lo, uses, kid_keywords, warnings):
    """A keyword no loaded plugin has never matches (DESIGN 7.2): a warning, not an error, and none for keywords KID
    creates (--kid). Returns how many were found only in the KID files."""
    kw = {(r.edid() or "").lower() for r in lo.index("KYWD").values()}
    from_kid = set()
    for where, e in uses:
        if not isinstance(e, str):
            continue
        if e.lower() in kw:
            continue
        if e.lower() in kid_keywords:
            from_kid.add(e.lower())
        else:
            warnings.append(f"{where}: keyword {e!r} is not in any loaded plugin (KID?)")
    return len(from_kid)


def check_categories(lo, doc, errors, warnings, kid_keywords=frozenset(), info=None, definitions=None):
    ids = []
    entries = doc.get("categories")
    if not isinstance(entries, list):
        errors.append("categories must be a list of category entries")
        return ids
    loaded = {p.name.lower() for p in lo.plugins}
    keyword_uses = []

    def check_match(m, where):
        if not isinstance(m, dict):
            errors.append(f"{where}: expected a match object")
            return
        types = [t.upper() for t in _as_list(m.get("formTypes", [])) if isinstance(t, str) and t.upper() in ITEM_TYPES]
        for k, v in m.items():
            field = f"{where}.{k}"
            if k.startswith(("_", "$")):
                continue
            if k not in MATCH_KEYS:
                errors.append(f"{where}: unknown predicate {k!r}")
                continue
            if k in ("all", "any", "not"):
                for j, child in enumerate(_as_list(v)):
                    check_match(child, f"{field}[{j}]" if isinstance(v, list) else field)
                continue
            if k == "enchanted":
                if not isinstance(v, bool):
                    errors.append(f"{field}: expected true or false")
                continue
            for value in _as_list(v):
                if not isinstance(value, str):
                    errors.append(f"{field}: expected a string or list of strings")
                elif k == "formTypes" and value.upper() not in ITEM_TYPES:
                    errors.append(f"{field}: unknown formType {value!r}")
                elif k in ENUMS and value.lower() not in {a.lower() for a in ENUMS[k]}:
                    errors.append(f"{field}: value {value!r} not one of {ENUMS[k]}")
                elif k in ("keywordsAny", "keywordsAll", "keywordsNone") and value:
                    keyword_uses.append((field, value))
                elif k == "categories" and value:
                    cid = value.lower().removesuffix(".*")
                    if not CATEGORY_ID.fullmatch(cid) or cid == "user" or cid.startswith("user."):
                        errors.append(f"{field}: expected a shipped category id, got {value!r}")
                elif k in ("forms", "formLists"):
                    key = _check_ref_syntax(value, field, errors)
                    if k == "forms" and key and not any(lo.index(t).get(kl(key)) for t in types or ITEM_TYPES):
                        (errors if key[0].lower() in loaded else warnings).append(
                            f"{field}: form {value} not found as {'/'.join(types or ITEM_TYPES)}")

    for i, c in enumerate(entries):
        if not isinstance(c, dict):
            errors.append(f"categories[{i}]: expected an object")
            continue
        cid = c.get("id")
        if not isinstance(cid, str) or not CATEGORY_ID.fullmatch(cid):
            errors.append(f"categories[{i}]: invalid category id {cid!r}")
            continue
        cid = cid.lower()
        where = f"category {cid}"
        if cid in ids:
            errors.append(f"{where}: duplicate id")
        ids.append(cid)
        if not c.get("name"):
            warnings.append(f"{where}: no name")
        if "priority" in c and type(c["priority"]) is not int:
            errors.append(f"{where}: priority must be an integer")
        before = len(errors)
        check_match(c.get("match", {}), f"{where}.match")
        if definitions is not None and len(errors) == before:
            definitions[cid] = c  # a later id replaces an earlier one (as the DLL merges them)
    n_kid = keyword_warnings(lo, keyword_uses, kid_keywords, warnings)
    if info is not None and n_kid:
        info["kidKeywords"] = n_kid  # found only in the KID files (--kid)
    return ids


def check_self_sorting(lo, doc, errors, warnings):
    """Homes that sort themselves (SelfSorting/*.json, DESIGN 9.1). Cells and containers (base containers, or references
    of one) are checked against the load order when their plugin is loaded."""
    homes = doc.get("homes")
    if not isinstance(homes, list):
        errors.append("'homes' must be a list")
        return {}
    for k in doc:
        if k not in ("$schema", "homes", "note"):
            warnings.append(f"unknown top-level key {k!r}")
    loaded = {p.name.lower() for p in lo.plugins}
    for i, h in enumerate(homes):
        where = f"homes[{i}]"
        if not isinstance(h, dict):
            errors.append(f"{where}: expected an object")
            continue
        if not _is_plugin_name(h.get("plugin")):
            errors.append(f"{where}: 'plugin' must be a plugin file name (.esp, .esm or .esl)")
            continue
        where = f"{where} ({h['plugin']})"
        for k in h:
            if k not in SELF_SORTING_KEYS:
                warnings.append(f"{where}: unknown key {k!r}")
        for k in ("name", "note", "reason"):
            if k in h and not isinstance(h[k], str):
                errors.append(f"{where}: {k!r} must be a string")
        for k in ("cells", "containers"):
            for j, s in enumerate(_as_list(h.get(k, []))):
                key = _check_ref_syntax(s, f"{where}.{k}[{j}]", errors)
                if not key or key[0].lower() not in loaded:
                    continue
                if k == "cells" and lo.cell_record(key)[0] is None:
                    errors.append(f"{where}.cells[{j}]: {s} is not a cell")
                if k == "containers" and lo.lookup(key, ["CONT"]) is None:
                    # Not a base container: a placed reference of one (the slow path: indexes every reference once).
                    placed = lo.ref_cells().get(kl(key))
                    name = placed[1].get("NAME") if placed else None
                    base = placed[1].plugin.resolve(struct.unpack("<I", name)[0]) if name else None
                    if base is None or lo.lookup(base, ["CONT"]) is None:
                        errors.append(f"{where}.containers[{j}]: {s} is not a container or a reference of one")
        if ("cells" in h or "containers" in h) and not _as_list(h.get("cells", [])) and not _as_list(h.get("containers", [])):
            errors.append(f"{where}: empty 'cells' and 'containers' (the DLL skips the entry)")
    return {"homes": len(homes)}


def check_keep(keep, errors, warnings, category_ids, item_refs, keyword_uses):
    """The keep block (DESIGN 8.3), as core's ParseKeepConfig reads it: "always" (strings, or {thing, "count"}), "never",
    "restock" ([{thing, "count"}]) and older files' "quotas"/"rules" (read, migrated on save). Form refs go to item_refs,
    keywords of counted entries to keyword_uses (checked against the load order by the caller)."""
    if keep is None:
        return
    if not isinstance(keep, dict):
        errors.append("keep: expected an object")
        return
    for k in keep:
        if k not in KEEP_KEYS:
            warnings.append(f"keep: unknown key {k!r}")
    if "inherit" in keep and not isinstance(keep["inherit"], bool):
        errors.append("keep.inherit must be true or false")
    def counted(q, where, keys, legacy):
        for key in q:
            if key not in keys:
                warnings.append(f"{where}: unknown key {key!r}")
        n = q.get("count", q.get("quota") if legacy else None)
        if not isinstance(n, int) or isinstance(n, bool) or n < 0:
            errors.append(f"{where}: 'count' must be an integer of 0 or more")
        if not any(x in q for x in ("category", "keywordsAny", "forms")):
            errors.append(f"{where}: needs at least one of 'category', 'keywordsAny', 'forms'")
        if legacy and "restock" in q and not isinstance(q["restock"], bool):
            errors.append(f"{where}: 'restock' must be true or false")
        if "category" in q:
            cat = q["category"]
            if not isinstance(cat, str):
                errors.append(f"{where}: 'category' must be a category pattern string")
            elif category_ids is not None and not _pattern_known(cat, category_ids):
                errors.append(f"{where}: unknown category {cat!r}")
        keyword_uses.extend((f"{where}.keywordsAny", e) for e in _as_list(q.get("keywordsAny", [])))
        for i, f in enumerate(_as_list(q.get("forms", []))):
            fk = _check_ref_syntax(f, f"{where}.forms[{i}]", errors)
            if fk:
                item_refs.append((f"{where}.forms[{i}]", fk))

    for k in ("always", "never"):
        for j, e in enumerate(_as_list(keep.get(k, []))):
            where = f"keep.{k}[{j}]"
            if k == "always" and isinstance(e, dict):
                counted(e, where, COUNTED_KEYS, False)
            elif not isinstance(e, str):
                errors.append(f"{where}: expected a string" + (" or {thing, \"count\"}" if k == "always" else ""))
            elif e.lower() in KEEP_TOKENS:
                continue
            elif "|" in e:
                fk = _check_ref_syntax(e, where, errors)
                if fk:
                    item_refs.append((where, fk))
            elif not re.fullmatch(r"\*|[a-z0-9_-]+(\.[a-z0-9_-]+)*(\.\*)?", e.lower()):
                warnings.append(f"{where}: {e!r} is not a token ({', '.join(sorted(KEEP_TOKENS))}), form ref or category pattern")
            elif category_ids is not None and not _pattern_known(e, category_ids):
                warnings.append(f"{where}: unknown category {e!r}")
    if "quotas" in keep and "rules" in keep:
        warnings.append("keep: both 'quotas' and 'rules' given (both read, saved as 'always' and 'restock')")
    for k in ("restock", "quotas", "rules"):
        rules = keep.get(k, [])
        if not isinstance(rules, list):
            errors.append(f"keep.{k}: expected a list")
            continue
        for j, q in enumerate(rules):
            where = f"keep.{k}[{j}]"
            if not isinstance(q, dict):
                errors.append(f"{where}: expected an object")
                continue
            legacy = k != "restock"
            counted(q, where, QUOTA_KEYS if legacy else COUNTED_KEYS, legacy)


def catch_all_warnings(lo, home_cells, cell_key, ref_cell, cell_refs, mk, area_masters, cell_names, warnings, info):
    """The master is only in reach in its own cell (not persistent): every other area needs a master of its own in reach
    there (an area master in that cell, or a persistent one anywhere), else a Deposit there leaves homeless items with the
    player (SortPlanner::CatchAll). An area without a single container cannot have one: listed in info instead."""
    master_cell = ref_cell.get(kl(mk), cell_key)
    for hc in home_cells:
        if kl(hc) == kl(master_cell):
            continue
        in_reach = any(kl(ref_cell.get(kl(a), c)) == kl(hc) or bool(cell_refs.get(kl(a)) and cell_refs[kl(a)][0].flags & REC_FLAG_PERSISTENT)
                       for _w, a, c in area_masters if kl(a) in cell_refs)
        if in_reach:
            continue
        name = cell_names.get(kl(hc), "cell (the main one)")
        refs = lo.cell_refs(hc)
        if not any((d := decode_ref(lo, r, ["CONT"], refs)) and d["baseType"] == "CONT" and not d["deleted"] for r, _g in refs.values()):
            info.setdefault("areasWithoutContainers", []).append(name)
            continue
        fix = 'Add "master" to this entry' if kl(hc) != kl(cell_key) else             "Make a container of this cell the master, and the master's area its own \"master\""
        warnings.append(f"{name}: no master in reach there; Deposit leaves homeless items with the player. {fix}")


# The label form of the shipped templates (tools/README.md, `datagen/`): "<Kind> (by the <landmark>)", "(by the <landmark>,
# 2)" for a repeat, "(second)" where there is no landmark, the area's name, or a short place where no landmark fits
# ("(east)", "(back room)", "(upgrade)"). What a container holds goes before its kind ("Food barrel"), never in the ().
LABEL_ORDINALS = {"second", "third", "fourth", "fifth"}
LABEL_CONTENTS_WORDS = {
    "food", "foods", "drink", "drinks", "meat", "ingredient", "ingredients", "potion", "potions", "poison", "poisons", "alchemy",
    "book", "books", "tome", "tomes", "note", "notes", "scroll", "scrolls", "weapon", "weapons", "armor", "armour", "ammo",
    "arrow", "arrows", "bolt", "bolts", "gem", "gems", "soul", "jewelry", "key", "keys", "ore", "ores", "ingot", "ingots",
    "hide", "hides", "pelt", "pelts", "leather", "clothing", "clothes", "tool", "tools", "staff", "staves", "shield", "shields",
    "curios", "valuables", "clutter", "misc", "dwemer", "torches", "lights",
}


def label_problem(label, areas=()):
    """What is wrong with a label's parentheses (LABEL_* above), or None."""
    m = re.match(r"^(?P<kind>.+?)(?: \((?P<inner>[^()]*)\))?$", label or "")
    inner = m.group("inner") if m else None
    if not inner:
        return None
    parts = [p.strip() for p in inner.split(",")]
    first = parts[0]
    for word in parts[1:]:
        if word in LABEL_ORDINALS:
            n = LABEL_ORDINAL_WORDS.index(word)
            return f"({inner}) marks a repeat with a word: use \", {n}\" (tools/README.md)"
    if first.startswith("by the ") or first in LABEL_ORDINALS or first in areas:
        return None
    words = re.findall(r"[a-z']+", first.lower())
    if any(w in LABEL_CONTENTS_WORDS for w in words):
        return f"({first}) says what it holds: put that before the kind, as in \"Food barrel\""
    if len(words) > 3:
        return f"({first}) is long for a place: a landmark (by the ...) or a word or two"
    return None


LABEL_ORDINAL_WORDS = ["", "", "second", "third", "fourth", "fifth"]


def orphan_ordinals(labelled):
    """[(where, label)] of one section -> what each repeat label lacks: '<Kind> (<inner>, N)' needs '<Kind> (<inner>)'
    (and ', N-1' when N > 2), '<Kind> (second)' needs '<Kind>', '(third)' needs '(second)' (tools/README.md: ', 2' and
    '(second)' mark repeats)."""
    labels = {label for _w, label in labelled}
    out = []
    for where, label in labelled:
        need = None
        if m := re.fullmatch(r"(.+) \(([^()]+), (\d+)\)", label):
            kind, inner, n = m.group(1), m.group(2), int(m.group(3))
            if n >= 2:
                need = f"{kind} ({inner})" if n == 2 else f"{kind} ({inner}, {n - 1})"
        elif (m := re.fullmatch(r"(.+) \(([a-z]+)\)", label)) and m.group(2) in LABEL_ORDINAL_WORDS[2:]:
            n = LABEL_ORDINAL_WORDS.index(m.group(2))
            need = m.group(1) if n == 2 else f"{m.group(1)} ({LABEL_ORDINAL_WORDS[n - 1]})"
        if need and need not in labels:
            out.append(f"{where}: label {label!r} is a repeat, but no {need!r} is listed")
    return out


def check_doors(doc, errors, warnings):
    """Marked doors (DESIGN 8.7), without game data: their shape. Returns [(where, ref key)]. Doors are soft references
    (a door of a plugin that is not loaded does nothing), so their plugins need not be in 'requires'; check_layout then
    checks that each one whose plugin is loaded is a door reference in one of the home's cells."""
    door_refs = []
    doors_val = doc.get("doors", [])
    if not isinstance(doors_val, list):
        errors.append("doors must be a list of {\"ref\", \"restock\"} entries")
        doors_val = []
    seen = set()
    for i, d in enumerate(doors_val):
        where = f"doors[{i}]"
        if not isinstance(d, dict):
            errors.append(f"{where}: expected an object with a door 'ref'")
            continue
        for k in d:
            if k not in DOOR_KEYS:
                warnings.append(f"{where}: unknown key {k!r}")
        if "restock" in d and not isinstance(d["restock"], bool):
            errors.append(f"{where}: 'restock' must be true (restock when used) or false (never)")
        elif "restock" not in d:
            warnings.append(f"{where}: no 'restock': the door follows Restock on leaving, as if it were not listed")
        key = _check_ref_syntax(d.get("ref", ""), where, errors)
        if key:
            if kl(key) in seen:
                warnings.append(f"{where}: {fmt_ref(key)} is listed twice; the first entry is used")
            seen.add(kl(key))
            door_refs.append((where, key))
    return door_refs


def check_layout(lo, doc, errors, warnings, category_ids, category_defs=None, kid_keywords=frozenset()):
    if "categories" in doc:  # the player filters a template carries (DESIGN 7.3)
        carried_ids = check_categories(lo, doc, errors, warnings, kid_keywords)
        for cid in carried_ids:
            if not cid.startswith("user."):
                errors.append(f"categories: {cid!r} is not a player filter (user.*)")
        if category_ids is not None:
            category_ids = list(category_ids) + carried_ids
    for k in doc:
        if k not in LAYOUT_KEYS:
            warnings.append(f"unknown top-level key {k!r}")
    for k in ("name", "cell", "master", "containers"):
        if k not in doc:
            errors.append(f"missing required key {k!r}")
    for k in PLAYER_ONLY_KEYS:
        if k in doc:
            warnings.append(f"{k!r} belongs in player Layouts only, not in shipped templates")
    if "autoDraft" in doc and not isinstance(doc["autoDraft"], bool):
        errors.append("autoDraft must be true or false")
    for field in ("autoFill", "manualFill"):
        if field not in doc:
            continue
        fill = doc[field]
        ok = (isinstance(fill, str) and (fill.lower() in FILL_DISPLAYS or fill.lower() in FILL_SWITCHES)) or \
             (isinstance(fill, list) and all(isinstance(k, str) and k.lower() in FILL_SWITCHES for k in fill))
        if not ok:
            errors.append(f"{field} must be \"All\", \"Off\" or a list of switches "
                          "(rack, mannequin, item, case, bookshelf, unique)")
    if "fillDisplays" in doc:
        fill = doc["fillDisplays"]
        kinds = ("rack", "mannequin", "item", "case", "bookshelf")
        ok = (isinstance(fill, str) and (fill.lower() in OLD_FILL_DISPLAYS or fill.lower() in kinds)) or \
             (isinstance(fill, list) and all(isinstance(k, str) and k.lower() in kinds for k in fill))
        if not ok:
            errors.append("fillDisplays must be \"All\", \"UniquesOnly\", \"Off\" or a list of display kinds "
                          "(rack, mannequin, item, case, bookshelf)")
        else:
            warnings.append("fillDisplays is the older name: Dova Stash reads it and writes autoFill")
    required = doc.get("requires", [])
    if not isinstance(required, list) or not all(isinstance(r, str) for r in required):
        errors.append("'requires' must be a list of plugin file names")
        required = []
    requires = [r.lower() for r in required]
    loaded = {p.name.lower() for p in lo.plugins}
    # 'conflicts' (DESIGN 6.2): plugins that rebuild the home; the template is not offered while one is loaded.
    conflicts = doc.get("conflicts", [])
    if not isinstance(conflicts, list) or not all(isinstance(c, str) for c in conflicts):
        errors.append("'conflicts' must be a list of plugin file names")
        conflicts = []
    cell_plugin = str(doc.get("cell", "")).split("|", 1)[0].strip().lower()
    for c in conflicts:
        if not _is_plugin_name(c):
            warnings.append(f"conflicts: {c!r} is not a plugin file name (.esp, .esm or .esl)")
        elif c.lower() in requires:
            warnings.append(f"conflicts: {c} is also in 'requires'; the template is never offered")
        elif c.lower() == cell_plugin:
            warnings.append(f"conflicts: {c} is the plugin of the template's own cell; the template is never offered")
        elif c.lower() in loaded:
            warnings.append(f"conflicts: {c} is in the load order, so this template is not offered in it")
    # 'replaces' (DESIGN 6.7): the retired templates whose untouched setups this one takes in ("Templates/....json").
    replaces = doc.get("replaces", [])
    if not isinstance(replaces, list) or not all(isinstance(r, str) and r.startswith("Templates/") and r.lower().endswith(".json")
                                                 for r in replaces):
        errors.append("'replaces' must be a list of template sources (\"Templates/Vanilla/LakeviewManorCellar.json\")")
    missing_plugins = [r for r in required if r.lower() not in loaded]
    if missing_plugins:
        warnings.append(f"required plugins not in the load order, refs not verified: {missing_plugins} "
                        "(--mo2 <instance> --profile <name> reads a profile's mods)")
    refs = []
    cell_key = _check_ref_syntax(doc.get("cell", ""), "cell", errors)
    # More cells of a multi-cell home (DESIGN 6.7): strings or {"cell", "label", "note"}.
    extra_cells, area_masters, cell_names = [], [], {}
    cells_val = doc.get("cells", [])
    for i, entry in enumerate(cells_val if isinstance(cells_val, list) else [cells_val]):
        where = f"cells[{i}]"
        if isinstance(entry, dict):
            for k in entry:
                if k not in CELLS_KEYS:
                    warnings.append(f"{where}: unknown key {k!r}")
            text = entry.get("cell")
        else:
            text = entry
        if not isinstance(text, str):
            errors.append(f"{where}: expected a cell form ref or an object with 'cell'")
            continue
        ck = _check_ref_syntax(text, where, errors)
        if not ck:
            continue
        if cell_key and kl(ck) == kl(cell_key):
            warnings.append(f"{where}: {fmt_ref(ck)} is the home's main cell (ignored)")
        elif any(kl(ck) == kl(e) for e in extra_cells):
            warnings.append(f"{where}: duplicate cell {fmt_ref(ck)}")
        else:
            extra_cells.append(ck)
            cell_names[kl(ck)] = f"{where} ({entry['label']})" if isinstance(entry, dict) and entry.get("label") else where
            # The area's own master: its catch-all while the home's master is out of reach (DESIGN 6.7).
            if isinstance(entry, dict) and "master" in entry:
                amk = _check_ref_syntax(entry["master"], f"{where}.master", errors) if isinstance(entry["master"], str) else None
                if not isinstance(entry["master"], str):
                    errors.append(f"{where}.master: expected a container form ref")
                if amk:
                    area_masters.append((f"{where}.master", amk, ck))
    master = doc.get("master")
    mk = _check_ref_syntax(master, "master", errors) if master else None
    if mk:
        refs.append(("master", mk, {}))
    for where, amk, _ck in area_masters:
        if mk and kl(amk) == kl(mk):
            warnings.append(f"{where}: {fmt_ref(amk)} is the home's master (ignored)")
        else:
            refs.append((where, amk, {}))
    area_names = {e["label"] for e in _as_list(cells_val) if isinstance(e, dict) and isinstance(e.get("label"), str)}
    if isinstance(doc.get("name"), str):
        area_names.add(doc["name"])
    elif "name" in doc:
        errors.append("name must be a string")

    def entries(section):
        values = doc.get(section, [])
        if not isinstance(values, list):
            errors.append(f"{section} must be a list")
            return
        for i, entry in enumerate(values):
            where = f"{section}[{i}]"
            if not isinstance(entry, dict):
                errors.append(f"{where}: expected an object")
                continue
            if "label" in entry and not isinstance(entry["label"], str):
                errors.append(f"{where}: label must be a string")
                continue
            if not all(isinstance(cat, str) for cat in _as_list(entry.get("categories", []))):
                errors.append(f"{where}: categories must be a string or a list of strings")
                continue
            yield where, entry

    seen, cats_seen, item_refs, keyword_uses = {}, {}, [], []
    for where, c in entries("containers"):
        for k in c:
            if k not in CONTAINER_KEYS:
                warnings.append(f"{where}: unknown key {k!r}")
        key = _check_ref_syntax(c.get("ref", ""), where, errors)
        if not key:
            continue
        if kl(key) in seen:
            errors.append(f"{where}: duplicate ref {c['ref']} (also {seen[kl(key)]})")
        seen[kl(key)] = where
        if mk and kl(key) == kl(mk):
            warnings.append(f"{where}: the master container is also listed in \"containers\" (its categories are used, it stays the catch-all)")
        is_area_master = any(kl(key) == kl(a) for _w, a, _c in area_masters)
        if is_area_master:
            warnings.append(f"{where}: an area master is also listed in \"containers\" (its categories are used, it stays the area's catch-all)")
        if not c.get("label"):
            warnings.append(f"{where}: no label")
        elif problem := label_problem(c["label"], area_names):
            warnings.append(f"{where}: label {c['label']!r}: {problem}")
        if c.get("ignored") and c.get("categories"):
            warnings.append(f"{where}: ignored container also has categories")
        # The sell chest (DESIGN 8.8): a boolean; inert on an ignored container, the master or an area master.
        if "sell" in c and not isinstance(c["sell"], bool):
            errors.append(f"{where}: sell must be true or false")
        elif c.get("sell") and is_area_master:
            warnings.append(f"{where}: an area master can't be the sell chest (sell ignored)")
        elif c.get("sell") and (c.get("ignored") or (mk and kl(key) == kl(mk))):
            warnings.append(f"{where}: sell has no effect on an ignored container or the master")
        for cat in _as_list(c.get("categories", [])):
            if not c.get("ignored"):
                cats_seen.setdefault(cat, []).append((where, kl(key)))
            if category_ids is not None:
                if not _pattern_known(cat, category_ids):
                    errors.append(f"{where}: unknown category {cat!r}")
        refs.append((where, key, c))
        for j, f in enumerate(_as_list(c.get("forms", []))):
            fk = _check_ref_syntax(f, f"{where}.forms[{j}]", errors)
            if fk:
                item_refs.append((f"{where}.forms[{j}]", fk))
    check_keep(doc.get("keep"), errors, warnings, category_ids, item_refs, keyword_uses)
    # Displays (DESIGN 8.4 "Displays in templates"): the display refs need their plugins in 'requires'; the items
    # and sets of racks and mannequins are soft references (skipped in games without their plugin), never required.
    display_refs, soft_refs, display_entries = [], [], []
    # The saved outfits a template carries (DESIGN 8.4): their pieces are soft references, like a mannequin's items.
    outfit_ids = None
    if "outfits" in doc:
        outfits_val = doc["outfits"]
        if not isinstance(outfits_val, list):
            errors.append("outfits must be a list of {\"id\", \"name\", \"pieces\"} entries")
            outfits_val = []
        outfit_ids = set()
        for i, o in enumerate(outfits_val):
            where = f"outfits[{i}]"
            if not isinstance(o, dict) or not isinstance(o.get("id"), str) or not OUTFIT_ID.match(o["id"]) \
                    or not isinstance(o.get("name"), str) or not o["name"].strip() or "pieces" not in o:
                errors.append(f"{where}: expected \"id\" (lower case letters, digits, '-'), \"name\" and \"pieces\"")
                continue
            for k in o:
                if k not in OUTFIT_KEYS:
                    warnings.append(f"{where}: unknown key {k!r}")
            if o["id"] in outfit_ids:
                warnings.append(f"{where}: id {o['id']!r} is listed twice; the first entry is used")
            outfit_ids.add(o["id"])
            for j, piece in enumerate(_as_list(o["pieces"])):
                pk = _check_ref_syntax(piece, f"{where}.pieces[{j}]", errors)
                if pk:
                    soft_refs.append((f"{where}.pieces[{j}]", pk))
    storage = {kl(mk)} if mk else set()
    storage |= {kl(r[1]) for r in refs if not r[0].endswith("master") and not r[2].get("ignored")}
    storage |= {kl(a) for _w, a, _c in area_masters}
    for where, d in entries("displays"):
        for k in d:
            if k not in DISPLAY_KEYS:
                warnings.append(f"{where}: unknown key {k!r}")
        if "kind" in d and str(d["kind"]).lower() not in DISPLAY_KINDS:
            errors.append(f"{where}: kind {d['kind']!r} is not one of {sorted(DISPLAY_KINDS)}")
        if isinstance(d.get("label"), str) and (problem := label_problem(d["label"], area_names)):
            warnings.append(f"{where}: label {d['label']!r}: {problem}")
        if "only" in d and not isinstance(d["only"], bool):
            errors.append(f"{where}: 'only' must be true or false")
        for cat in _as_list(d.get("categories", [])):
            if category_ids is not None and not _pattern_known(cat, category_ids):
                errors.append(f"{where}: unknown category {cat!r}")
        key = _check_ref_syntax(d.get("ref", ""), where, errors)
        if key:
            display_refs.append((where, key))
            display_entries.append((where, key, d))
            if kl(key) in storage:
                warnings.append(f"{where}: {fmt_ref(key)} is also the master or a container in use: it is storage, never filled as a display")
        for j, item in enumerate(_as_list(d.get("items", []))):
            ik = _check_ref_syntax(item, f"{where}.items[{j}]", errors)
            if ik:
                soft_refs.append((f"{where}.items[{j}]", ik))
        if d.get("only") is True and not d.get("items"):
            warnings.append(f"{where}: 'only' without 'items' does nothing")
        elif d.get("only") is True and "set" in d:
            warnings.append(f"{where}: 'only' is ignored next to 'set' (the set decides what the mannequin wears)")
        if "set" in d:
            sk = _check_ref_syntax(d["set"], f"{where}.set", errors)
            if sk:
                soft_refs.append((f"{where}.set", sk))
        if "outfit" in d:  # the saved outfit a mannequin's items are (DESIGN 8.4): its name only, the items stay
            if not isinstance(d["outfit"], str) or not OUTFIT_ID.match(d["outfit"]):
                errors.append(f"{where}: 'outfit' must be a saved outfit's id (lower case letters, digits, '-')")
            elif "set" in d or d.get("only") is not True or not d.get("items"):
                warnings.append(f"{where}: 'outfit' names the outfit its items are; it needs 'only' and 'items', and no 'set'")
            elif outfit_ids is not None and d["outfit"] not in outfit_ids:
                warnings.append(f"{where}: outfit {d['outfit']!r} is not in 'outfits': the mannequin wears its items, unnamed")
    door_refs = check_doors(doc, errors, warnings)
    for section in ("containers", "displays"):
        entries_ = doc.get(section, [])
        if isinstance(entries_, list):
            warnings.extend(orphan_ordinals([(f"{section}[{i}]", e["label"]) for i, e in enumerate(entries_)
                                             if isinstance(e, dict) and isinstance(e.get("label"), str)]))
    for k in [cell_key] + extra_cells + [r[1] for r in refs] + [r[1] for r in display_refs] + [r[1] for r in item_refs]:
        if k and k[0].lower() not in requires:
            errors.append(f"plugin {k[0]} is referenced but not listed in 'requires'")
    # Container forms and keep form refs are hard references: the item must exist (when its plugin is loaded).
    for where, key in item_refs:
        if key[0].lower() in loaded and lo.lookup(key, ITEM_TYPES) is None:
            errors.append(f"{where}: {fmt_ref(key)} is not an item ({', '.join(ITEM_TYPES)})")
    keyword_warnings(lo, keyword_uses, kid_keywords, warnings)
    optional = sorted({k[0] for _w, k in soft_refs if k[0].lower() not in requires}, key=str.lower)
    if optional:
        info_optional = {"optionalPlugins": optional}  # display items/sets: fine without them (skipped, one info log line)
    else:
        info_optional = {}
    player_layout = "learned" in doc or "declined" in doc or "basedOn" in doc

    def kind_warnings(script_kinds, script_racks=None):
        # The kind the scripts give a display wins over the entry's 'kind' (as in the DLL).
        for where, key, d in display_entries:
            kind = script_kinds.get(kl(key)) or (str(d["kind"]).lower() if "kind" in d else None)
            if kind is None:
                continue
            if category_defs and kind in ("rack", "mannequin", "bookshelf") and not d.get("ignored"):
                # Categories the display can't take (crossbow nodes are not read: crossbows count as possible).
                rack_type = (script_racks or {}).get(kl(key))
                takes = _display_takes(kind, rack_type)
                cats = _as_list(d.get("categories", []))
                unfit = [c for c in cats if _pattern_fits(c, category_defs, takes) is False]
                for c in unfit:
                    warnings.append(f"{where}: {_category_name(c, category_defs)} can't go on a {_display_noun(kind, rack_type)}"
                                    + ("; nothing goes on it" if len(unfit) == len(cats) and c == unfit[-1] else ""))
            if "set" in d and kind != "mannequin":
                warnings.append(f"{where}: 'set' is only used by mannequins (this is a {kind})")
            if kind in ("item", "case"):
                if d.get("categories"):
                    warnings.append(f"{where}: 'categories' are only used by racks, mannequins and bookshelves (this is a {kind})")
                if d.get("only") is True:
                    warnings.append(f"{where}: 'only' is for racks, mannequins and bookshelves; an item plaque or case always takes just what it is made for")
                if d.get("items") and kl(key) in script_kinds and not player_layout:
                    warnings.append(f"{where}: an {kind} display takes what its script is made for; a template's 'items' are not used")
            if kind == "bookshelf":
                for j, item in enumerate(_as_list(d.get("items", []))):
                    try:
                        ik = parse_ref(item)
                    except (ValueError, AttributeError):
                        continue
                    if ik[0].lower() in loaded and lo.lookup(ik, DISPLAY_ITEM_TYPES) is not None and lo.lookup(ik, ["BOOK"]) is None:
                        warnings.append(f"{where}.items[{j}]: {fmt_ref(ik)} is not a book; a bookshelf only takes books")

    def shared_category_warnings(starts_disabled, reach=None):
        # The same category on several containers is a fallback chain (DESIGN 7.3). Worth a word only when two of
        # them can be there at once: containers that start disabled (a Hearthfire wing's choices) are left out, and
        # in a home over several cells one that the other's cell cannot reach (not persistent, another cell).
        for cat, places in cats_seen.items():
            there = [(w, k) for w, k in places if not starts_disabled.get(k)]
            for i in range(1, len(there)):
                first = next((w for w, k in there[:i] if reach is None or reach(k, there[i][1])), None)
                if first is not None:
                    warnings.append(f"{there[i][0]}: category {cat!r} also bound at {first} (the first one there takes it)")
                    break

    info = dict(info_optional)
    if not cell_key or missing_plugins:
        # Refs not verified: which containers start disabled, and which cells reach which, are unknown, so the shared
        # category lint would warn about fallback chains that are fine (it needs the plugins loaded).
        kind_warnings({})
        return info
    crec, _world = lo.cell_record(cell_key)
    if crec is None:
        errors.append(f"cell {doc['cell']} not found")
        kind_warnings({})
        shared_category_warnings({})
        return info
    info["cellEditorId"] = crec.edid()
    info["cellName"] = crec.plugin.lstring(crec.get("FULL"))
    cell_refs = lo.cell_refs(cell_key)
    # A multi-cell home: its references may be in any of its cells. Which cell each is in decides whether the
    # other cells reach it (only persistent references, DESIGN 6.7).
    ref_cell = {k: cell_key for k in cell_refs}
    home_cells = [cell_key]
    for ck in extra_cells:
        if ck[0].lower() not in loaded:
            continue
        xrec, _xworld = lo.cell_record(ck)
        if xrec is None:
            errors.append(f"cells: cell {fmt_ref(ck)} not found")
            continue
        home_cells.append(ck)
        for k, v in lo.cell_refs(ck).items():
            cell_refs.setdefault(k, v)
            ref_cell.setdefault(k, ck)
    if len(home_cells) > 1:
        info["cellsChecked"] = len(home_cells)
        info["onlyReachableInTheirCell"] = []
    where_text = f"cell {doc['cell']}" if len(home_cells) == 1 else "any of the home's cells"
    starts_disabled = {}
    # core::TemplateFitRefs counts the master, containers (even ignored) and displays once each.
    fit_refs = {kl(k) for where, k, _ in refs if not where.startswith("cells[")}
    fit_refs.update(kl(k) for _, k in display_refs)
    removed_refs = set()
    for where, key, entry in refs:
        hit = cell_refs.get(kl(key))
        if hit is None:
            errors.append(f"{where}: {fmt_ref(key)} is not a reference in {where_text}")
            continue
        area_master_cell = next((c for w, _a, c in area_masters if w == where), None)
        if area_master_cell is not None and kl(ref_cell.get(kl(key), cell_key)) != kl(area_master_cell):
            errors.append(f"{where}: {fmt_ref(key)} is not in its area's cell {fmt_ref(area_master_cell)}")
        if len(home_cells) > 1 and area_master_cell is None and not (hit[0].flags & REC_FLAG_PERSISTENT) and (where == "master" or not entry.get("ignored")):
            crec2, _w = lo.cell_record(ref_cell[kl(key)])
            info["onlyReachableInTheirCell"].append(f"{where} {fmt_ref(key)} ({crec2.edid() if crec2 else fmt_ref(ref_cell[kl(key)])})")
        d = decode_ref(lo, hit[0], ["CONT"], cell_refs)
        if d is None:
            errors.append(f"{where}: {fmt_ref(key)} is not a container (base is not a CONT)")
            continue
        bound = where.endswith("master") or not entry.get("ignored")
        starts_disabled[kl(key)] = bool(d.get("startsDisabled"))
        if d["deleted"]:
            errors.append(f"{where}: {fmt_ref(key)} is deleted")
            removed_refs.add(kl(key))
        if d.get("removedByMod"):
            removed_refs.add(kl(key))
            if bound:
                warnings.append(f"{where}: {fmt_ref(key)} was removed by a mod. Choose another container.")
            continue
        if d["respawns"] and bound:
            # As the plugin decides (Eligibility.cpp): a respawning container is safe only in a cell that never resets.
            # A mod in the load order (the Unofficial Patch on StrongBox) can set the flag on a base the home uses.
            if cell_never_resets(lo, ref_cell.get(kl(key), cell_key)):
                warnings.append(f"{where}: {fmt_ref(key)} ({d['baseEditorId']}) respawns; accepted because its cell never resets")
            else:
                errors.append(f"{where}: {fmt_ref(key)} ({d['baseEditorId']}) RESPAWNS - never bind it")
        if bound and "PlayerBookShelfContainerScript" in d.get("baseScripts", []):
            warnings.append(f"{where}: {fmt_ref(key)} is a scripted bookshelf (it holds a few books and hands the rest back): "
                            "mark it ignored and list it under 'displays' instead")
        ep = d.get("enableParent") or {}
        divert = any(s.lower() == "byohdivertitemscript" for s in d.get("refScripts", []))
        if bound and ep.get("oppositeOfParent") and not divert:
            warnings.append(f"{where}: {fmt_ref(key)} disappears when its enable parent is enabled (house upgrade?)")
        if where.endswith("master") and d.get("startsDisabled"):
            home_master = cell_refs.get(kl(mk)) if mk else None
            if area_master_cell is not None and home_master and home_master[0].flags & REC_FLAG_PERSISTENT:
                # DESIGN 6.7: unused until built, and the home's persistent master covers the area until then.
                info.setdefault("areaMastersBuiltLater", []).append(f"{where} {fmt_ref(key)}")
            else:
                warnings.append(f"{where} {fmt_ref(key)} starts disabled (the game enables it later, e.g. when built)")
    if len(home_cells) > 1 and mk and kl(mk) in cell_refs and not (cell_refs[kl(mk)][0].flags & REC_FLAG_PERSISTENT):
        catch_all_warnings(lo, home_cells, cell_key, ref_cell, cell_refs, mk, area_masters, cell_names, warnings, info)
    def reaches(a_first, a_later):
        # From a_later's cell, is a_first usable? The same cell, or a persistent reference (HomeCells.h, JudgeReach).
        hit = cell_refs.get(a_first)
        same = ref_cell.get(a_first, cell_key) == ref_cell.get(a_later, cell_key)
        return same or bool(hit and hit[0].flags & REC_FLAG_PERSISTENT)

    shared_category_warnings(starts_disabled, reaches if len(home_cells) > 1 else None)
    info["containersChecked"] = len(refs)
    if doc.get("displays"):
        actor_refs = {}
        for hc in home_cells:
            actor_refs.update(lo.cell_refs(hc, ("REFR", "ACHR")))
        for where, key in display_refs:
            if kl(key) not in actor_refs:
                errors.append(f"{where}: {fmt_ref(key)} is not a reference in {where_text}")
            elif _removed_by_mod(actor_refs[kl(key)][0]):
                removed_refs.add(kl(key))
                warnings.append(f"{where}: {fmt_ref(key)} was removed by a mod. Choose another display.")
        for where, key in soft_refs:
            if key[0].lower() not in loaded:
                continue  # optional: skipped in games without that plugin (optionalPlugins)
            if where.endswith(".set") or ".pieces[" in where:
                if lo.lookup(key, ["ARMO"]) is None:
                    errors.append(f"{where}: {fmt_ref(key)} is not an armor piece (ARMO)")
            elif lo.lookup(key, DISPLAY_ITEM_TYPES) is None:
                errors.append(f"{where}: {fmt_ref(key)} is not an item ({', '.join(DISPLAY_ITEM_TYPES)})")
        found = [d for hc in home_cells for d in find_displays(lo, hc)]
        script_kinds = {kl(parse_ref(d["ref"])): d["kind"] for d in found}
        kind_warnings(script_kinds, {kl(parse_ref(d["ref"])): d["rackType"] for d in found if "rackType" in d})
        info["displaysChecked"] = len(doc["displays"])
    remaining = len(fit_refs - removed_refs)
    if not errors and remaining * 100 < 60 * len(fit_refs):
        warnings.insert(0, f"Only {remaining} of {len(fit_refs)} template references remain in this load order. "
                           "Automatic setup requires at least 60%.")
    for where, key in door_refs:
        if key[0].lower() not in loaded:
            continue  # soft: kept, does nothing in games without that plugin
        hit = cell_refs.get(kl(key))
        if hit is None:
            errors.append(f"{where}: {fmt_ref(key)} is not a reference in {where_text}")
            continue
        name = hit[0].get("NAME")
        base = lo.lookup(hit[0].plugin.resolve(struct.unpack_from("<I", name)[0]), ["DOOR"]) if name else None
        if base is None:
            errors.append(f"{where}: {fmt_ref(key)} is not a door (its base is not a DOOR)")
    if door_refs:
        info["doorsChecked"] = len(door_refs)
    return info


def strip_json_comments(text: str) -> str:
    """Removes // and /* */ comments outside strings, as the DLL does when it reads JSON."""
    out, i, n = [], 0, len(text)
    while i < n:
        c = text[i]
        if c == '"':
            j = i + 1
            while j < n and text[j] != '"':
                j += 2 if text[j] == "\\" else 1
            out.append(text[i:j + 1])
            i = j + 1
        elif text.startswith("//", i):
            while i < n and text[i] not in "\r\n":
                i += 1
        elif text.startswith("/*", i):
            end = text.find("*/", i + 2)
            i = n if end < 0 else end + 2
            out.append(" ")
        else:
            out.append(c)
            i += 1
    return "".join(out)


def shipped_template_conflicts(docs, results):
    """Across files: a home ships as one template (DESIGN 6.7). A cell (main or in `cells`) in two templates under a
    Templates folder (not Templates/User, the player's own) is an error on the later file; a `replaces` entry that
    still ships is an error too."""
    owner, shipped = {}, {}
    for (f, doc, _err), r in zip(docs, results):
        parts = [p.lower() for p in Path(f).parts]
        if not doc or doc.get("$schema") != "dovastash-layout-1" or "templates" not in parts or "user" in parts:
            continue
        rel = "Templates/" + "/".join(Path(f).parts[parts.index("templates") + 1:])
        shipped[rel.lower()] = r
    for (f, doc, _err), r in zip(docs, results):
        parts = [p.lower() for p in Path(f).parts]
        if not doc or doc.get("$schema") != "dovastash-layout-1" or "templates" not in parts or "user" in parts:
            continue
        cells = [doc.get("cell")] + [e.get("cell") if isinstance(e, dict) else e for e in _as_list(doc.get("cells", []))]
        for c in dict.fromkeys(c for c in cells if isinstance(c, str)):
            try:
                key = kl(parse_ref(c))
            except (ValueError, AttributeError):
                continue
            if key in owner and owner[key] != str(f):
                r["errors"].append(f"cell {c} is in {Path(owner[key]).name} and {Path(f).name}: a home ships as one template (DESIGN 6.7)")
            owner.setdefault(key, str(f))
        for old in doc.get("replaces", []) if isinstance(doc.get("replaces"), list) else []:
            if isinstance(old, str) and old.lower() in shipped:
                r["errors"].append(f"replaces {old}, which still ships")


def cmd_check(lo, args):
    files = []
    for f in args.files:
        p = Path(f)
        files += sorted(p.rglob("*.json")) if p.is_dir() else [p]
    files += [Path(c) for c in (args.categories or [])]
    docs = []
    for f in files:
        try:
            doc = json.loads(strip_json_comments(f.read_text(encoding="utf-8-sig")))
            if isinstance(doc, dict):
                docs.append((f, doc, None))
            else:
                docs.append((f, None, "expected a JSON object at the document root"))
        except (OSError, UnicodeDecodeError, json.JSONDecodeError) as e:
            docs.append((f, None, f"invalid JSON: {e}"))
    kid_paths = list(args.kid or [])
    if not kid_paths and any(f.name.lower() == "50_ocf.json" for f in files):
        for name in ("ocf_keywords.txt", "kit_keywords.txt"):  # 50_OCF.json uses OCF's keywords and two of KIT's
            default = Path(__file__).resolve().parents[1] / "tests" / "data" / name
            if default.exists():
                kid_paths.append(default)
    # KID also reads *_KID.ini from the Data folder itself.
    kid_paths += sorted(Path(lo.data_dir).glob("*_KID.ini")) if getattr(lo, "data_dir", None) else []
    kid_keywords = read_kid_keywords(kid_paths)
    # category files first, so layouts can be checked against the known category ids
    docs.sort(key=lambda t: 0 if t[1] and t[1].get("$schema") == "dovastash-categories-1" else 1)
    cats, cat_defs, results, ok = None, {}, [], True
    for f, doc, err in docs:
        errors, warnings, info = ([err] if err else []), [], {}
        if doc is not None:
            schema = doc.get("$schema")
            if schema == "dovastash-categories-1":
                ids = check_categories(lo, doc, errors, warnings, kid_keywords, info, cat_defs)
                cats = (cats or []) + ids
                info["categories"] = len(ids)
            elif schema == "dovastash-layout-1":
                info = check_layout(lo, doc, errors, warnings, cats, cat_defs, kid_keywords)
            elif schema == "dovastash-selfsorting-1":
                info = check_self_sorting(lo, doc, errors, warnings)
            else:
                errors.append(f"unknown $schema {schema!r}")
        results.append({"file": str(f), "errors": errors, "warnings": warnings, **info})
    shipped_template_conflicts(docs, results)
    ok = all(not r["errors"] for r in results)
    out = {"ok": ok, "results": results}
    if not ok:
        sys.stdout.reconfigure(encoding="utf-8")
        print(json.dumps(out, indent=2, ensure_ascii=False))
        sys.exit(1)
    return out


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--data", help="Skyrim 'Data' directory (default: $DOVASTASH_SKYRIM_DATA or common Steam paths)")
    ap.add_argument("--plugins", help="explicit comma-separated load order (overrides the default)")
    ap.add_argument("--vanilla-only", action="store_true", help="only Skyrim/Update/Dawnguard/HearthFires/Dragonborn")
    ap.add_argument("--add", action="append", metavar="PLUGIN",
                    help="append a plugin (file name in Data, or a full path, e.g. from an MO2 mod folder); repeatable")
    ap.add_argument("--lang", default="english", help="Strings language (default: english)")
    ap.add_argument("--mo2", metavar="INSTANCE", help="read the load order of an MO2 instance's profile (with --profile; "
                                                       "default: $DOVASTASH_MO2, else the developer's instance): its enabled plugins, from the mod folders")
    ap.add_argument("--profile", metavar="NAME", help="the MO2 profile for --mo2, e.g. \"Dova Stash AutoTest\"")
    ap.add_argument("--compact", action="store_true", help="single-line JSON")
    sub = ap.add_subparsers(dest="cmd", required=True)

    sub.add_parser("plugins", help="show the resolved load order")

    p = sub.add_parser("keywords", help="list keyword EditorIDs -> form ref")
    p.add_argument("--filter", help="case-insensitive substring filter")
    p.add_argument("--check", nargs="+", metavar="EDID", help="verify that these keyword EditorIDs exist")

    p = sub.add_parser("cells", help="find cells by EditorID substring")
    p.add_argument("query")
    p.add_argument("--names", action="store_true", help="also match the in-game cell name (slower)")

    p = sub.add_parser("cell", help="dump a cell and its container references")
    p.add_argument("cell", help="cell EditorID (exact) or form ref 'Plugin.esm|0x0001234'")
    p.add_argument("--with", dest="with_types", metavar="TYPES",
                   help="also list refs of these base types, e.g. FURN,ACTI (crafting stations, racks)")
    p.add_argument("--include-deleted", action="store_true")

    p = sub.add_parser("ref", help="describe one placed reference and the cell it lives in")
    p.add_argument("ref", help="form ref 'Plugin.esm|0x0001234'")

    p = sub.add_parser("keyword-usage", help="count items that carry the given keywords")
    p.add_argument("keywords", nargs="+")
    p.add_argument("--types", help="record types to scan (default: all item types)")
    p.add_argument("--samples", type=int, default=5)

    p = sub.add_parser("check", help="validate Dova Stash template/layout and category JSON files")
    p.add_argument("files", nargs="+", help="JSON files or directories (searched recursively)")
    p.add_argument("--categories", nargs="*", help="extra category files used to resolve category ids")
    p.add_argument("--kid", "--kid-keywords", dest="kid", action="append", metavar="PATH",
                   help="keywords KID creates at runtime: a *_KID.ini file, a folder searched for them, or a keyword list "
                        "(one per line); default tests/data/ocf_keywords.txt when 50_OCF.json is checked")

    args = ap.parse_args(argv)
    lo = build_load_order(args)
    fn = {"plugins": cmd_plugins, "keywords": cmd_keywords, "cells": cmd_cells, "cell": cmd_cell,
          "ref": cmd_ref, "keyword-usage": cmd_keyword_usage, "check": cmd_check}[args.cmd]
    result = fn(lo, args)
    out = json.dumps(result, ensure_ascii=False, indent=None if args.compact else 2)
    sys.stdout.reconfigure(encoding="utf-8")
    print(out)


if __name__ == "__main__":
    main()

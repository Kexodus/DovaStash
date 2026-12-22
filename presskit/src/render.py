"""Render the Dova Stash press kit images into presskit/nexus/, presskit/logo/ and
presskit/in-game-examples/.

Stdlib only. Run from anywhere with:   python -I presskit/src/render.py [--check-gray] [--dry-run] [name-filter ...]

A name filter renders only the outputs whose path contains it ("gallery-homes"). --dry-run lists them and
writes nothing. An unknown option is an error, so a typo never re-renders the whole set.

Steps:
  1. Generate src/data.js from the shipped JSON (template names, categories), so the
     gallery pages always list what the mod actually ships.
  2. Screenshot every page with headless Microsoft Edge at the exact pixel size.
  3. Verify each PNG: IHDR width/height, alpha channel for *_transparent files,
     file size under 1.5 MB, and (with --check-gray) that every pixel is neutral
     (R == G == B), i.e. the set really is black, white and gray only. In-game examples
     are screenshots, so they skip the gray check and get a larger size cap.
"""
import argparse
import concurrent.futures
import json
import os
import struct
import subprocess
import sys
import tempfile
import urllib.parse
import zlib
from pathlib import Path

SRC = Path(__file__).resolve().parent
OUT = SRC.parent              # presskit/: outputs go to nexus/ and logo/ below it
ROOT = OUT.parent
DATA = ROOT / "dist" / "Data" / "SKSE" / "Plugins" / "DovaStash"
EDGE = os.environ.get(
    "DS_EDGE", r"C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe")
MAX_BYTES = 1_500_000
PHOTO_DIR = "in-game-examples/"   # screenshot-based art: in color, so no gray check
PHOTO_MAX_BYTES = 8_000_000       # Nexus image upload limit
INGAME = ["home", "menu", "container", "picker", "quickloot", "manager", "rack",
          "keep", "search", "settings"]

HEADERS = {
    "features": "Features",
    "how_it_works": "How it works",
    "requirements": "Requirements",
    "installation": "Installation",
    "templates": "Templates",
    "template_authoring": "Template authoring",
    "compatibility": "Compatibility",
    "faq": "FAQ",
    "configuration": "Configuration",
    "credits": "Credits",
    "changelog": "Changelog",
    "permissions": "Permissions",
    "support": "Support",
}
SECTIONS = [
    "features",
    "how_it_works",
    "templates",
    "requirements",
    "installation",
    "configuration",
    "compatibility",
    "template_authoring",
    "faq",
    "permissions",
    "credits",
    "changelog",
    "support",
]
ICONS = ["any_home", "auto_sort", "templates", "learns", "safe", "menu", "vr", "export", "hotkey",
         "displays", "mannequin", "workbench"]


def frame(w):
    """Query for a description card: shadow margin on every side, as in iharvest-ng
    (22 px around 1200-wide art, 28 px around 1920-wide art)."""
    return {"frame": 22 if w <= 1200 else 28}


def canvas(query, w, h):
    """Output size: framed cards grow by the margin on every side."""
    m = int(query.get("frame", 0))
    return w + 2 * m, h + 2 * m


def jobs():
    """(page, query, art width, art height, output path under presskit/, transparent)"""
    j = [
        ("thumbnail.html", {}, 1280, 720, "nexus/dovastash-thumbnail-1280x720.png", False),
        ("keyart.html", {}, 1920, 1080, "nexus/dovastash-primary-1920x1080.png", False),
        ("banner.html", {}, 1920, 480, "nexus/dovastash-header-1920x480.png", False),
        ("features.html", {}, 1200, 700, "nexus/dovastash-features-1200x700.png", False),
        ("gallery_how_it_works.html", {}, 1920, 1080, "nexus/dovastash-gallery-how-it-works-1920x1080.png", False),
        ("gallery_menu.html", {}, 1920, 1080, "nexus/dovastash-gallery-menu-1920x1080.png", False),
        ("gallery_templates.html", {}, 1920, 1080, "nexus/dovastash-gallery-templates-1920x1080.png", False),
        ("gallery_homes.html", {}, 1920, 1080, "nexus/dovastash-gallery-homes-1920x1080.png", False),
        ("gallery_categories.html", {}, 1920, 1080, "nexus/dovastash-gallery-categories-1920x1080.png", False),
        ("gallery_displays.html", {}, 1920, 1080, "nexus/dovastash-gallery-displays-1920x1080.png", False),
        # Description cards: the same art framed so it blends into the page (see frame()).
        ("banner.html", frame(1920), 1920, 480, "nexus/dovastash-header-card.png", True),
        ("gallery_how_it_works.html", frame(1920), 1920, 1080, "nexus/dovastash-how-it-works-card.png", True),
        ("features.html", frame(1200), 1200, 700, "nexus/dovastash-features-card.png", True),
        ("divider.html", {}, 1200, 40, "nexus/dovastash-divider-1200x40.png", False),
        ("divider.html", {"bg": "transparent"}, 1200, 40, "nexus/dovastash-divider-transparent-1200x40.png", True),
        ("social.html", {}, 1280, 640, "nexus/dovastash-social-1280x640.png", False),
        ("logo.html", {"size": 1024}, 1024, 1024, "logo/dovastash-logo-1024.png", False),
        ("logo.html", {"size": 512}, 512, 512, "logo/dovastash-logo-512.png", False),
        ("logo.html", {"size": 256}, 256, 256, "logo/dovastash-logo-256.png", False),
        ("logo.html", {"size": 1024, "bg": "transparent"}, 1024, 1024, "logo/dovastash-logo-transparent.png", True),
        # The Prisma UI menus' logo (dist/Data/PrismaUI/views/DovaStash/img/): drawn near the size it shows at, so the
        # game's renderer never shrinks a 1024 px image (it has no mipmaps and looked low-res).
        ("logo.html", {"size": 192, "bg": "transparent"}, 192, 192, "logo/dovastash-logo-transparent-192.png", True),
        ("logo.html", {"size": 48, "bg": "transparent"}, 48, 48, "logo/icon/dovastash-icon-transparent-48.png", True),
        # Icon sizes for the editor exe (packed into editor/res/DovaStashEditor.ico by tools/make_ico.py).
        ("logo.html", {"size": 128}, 128, 128, "logo/icon/dovastash-icon-128.png", False),
        ("logo.html", {"size": 64}, 64, 64, "logo/icon/dovastash-icon-64.png", False),
        ("logo.html", {"size": 48}, 48, 48, "logo/icon/dovastash-icon-48.png", False),
        ("logo.html", {"size": 32}, 32, 32, "logo/icon/dovastash-icon-32.png", False),
        ("logo.html", {"size": 24}, 24, 24, "logo/icon/dovastash-icon-24.png", False),
        ("logo.html", {"size": 16}, 16, 16, "logo/icon/dovastash-icon-16.png", False),
    ]
    # Section headers, numbered in the order the description uses them.
    for i, key in enumerate(SECTIONS, 1):
        j.append(("header.html", {"title": HEADERS[key], **frame(1200)}, 1200, 112,
                  f"nexus/section-{i:02d}-{key.replace('_', '-')}.png", True))
    for name in ICONS:
        j.append(("icon.html", {"name": name}, 256, 256, f"nexus/icon-{name.replace('_', '-')}-256.png", False))
    # Real screenshots from reference/ over a title plate: full size for the gallery, and a card for the
    # description (1200 wide, so a phone doesn't load ten full-size pictures).
    for shot in INGAME:
        j.append(("ingame.html", {"shot": shot}, 1920, 1080,
                  f"{PHOTO_DIR}dovastash-ingame-{shot}-1920x1080.png", False))
        j.append(("ingame.html", {"shot": shot, **frame(1200)}, 1200, 675,
                  f"{PHOTO_DIR}dovastash-ingame-{shot}-card.png", True))
    return j


# ---------------------------------------------------------------- data.js
def write_data_js():
    templates = []
    for f in sorted((DATA / "Templates").rglob("*.json")):
        d = json.loads(f.read_text(encoding="utf-8"))
        folder = f.parent.name
        cell_file = d.get("cell", "").split("|")[0]
        if folder == "CreationClub":
            group = "Creation Club"
        elif folder == "Mods":
            group = "Mods"
        elif cell_file.lower() == "hearthfires.esm":
            group = "Hearthfire"
        else:
            group = "Vanilla"
        containers = d.get("containers", [])
        displays = d.get("displays", [])
        templates.append({"name": d["name"], "group": group, "cellFile": cell_file,
                          "containers": len(containers),  # a multi-cell home is one template
                          # what the template sets up: containers with categories, displays it turns on
                          "sorted": sum(1 for c in containers if c.get("categories") and not c.get("ignored")),
                          "displays": sum(1 for x in displays if not x.get("ignored"))})
    cats = json.loads((DATA / "Categories" / "00_Default.json").read_text(
        encoding="utf-8"))["categories"]
    # Group-only entries (no "match": "weapons", "armor"...) name a group; they sort nothing themselves.
    categories = [{"id": c["id"], "name": c["name"]} for c in cats if c.get("match")]
    js = ("/* Generated by render.py from dist/Data/SKSE/Plugins/DovaStash. Do not edit. */\n"
          "window.DS_DATA = " + json.dumps({"templates": templates,
                                            "categories": categories}, indent=1) + ";\n")
    (SRC / "data.js").write_text(js, encoding="utf-8")
    return len(templates), len(categories)


# ---------------------------------------------------------------- render
def render(job):
    page, query, w, h, name, transparent = job
    url = (SRC / page).as_uri()
    # w/h pin the page box: Edge enforces a minimum window width, so small
    # canvases (256 px) must not depend on the viewport for centring.
    url += "?" + urllib.parse.urlencode({**query, "w": w, "h": h})
    out = OUT / name
    out.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="ds_edge_", ignore_cleanup_errors=True) as prof:
        cw, ch = canvas(query, w, h)
        args = [EDGE, "--headless=new", "--disable-gpu", "--hide-scrollbars",
                "--force-device-scale-factor=1", f"--window-size={cw},{ch}",
                "--allow-file-access-from-files", "--virtual-time-budget=5000",
                "--disable-lcd-text",
                "--no-first-run", "--disable-extensions",
                f"--user-data-dir={prof}", f"--screenshot={out}"]
        if transparent:
            args.append("--default-background-color=00000000")
        args.append(url)
        if out.exists():
            out.unlink()
        subprocess.run(args, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                       timeout=120)
    return out


# ---------------------------------------------------------------- PNG checks
def png_chunks(data):
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError("not a PNG")
    pos = 8
    while pos < len(data):
        (length,) = struct.unpack(">I", data[pos:pos + 4])
        ctype = data[pos + 4:pos + 8]
        yield ctype, data[pos + 8:pos + 8 + length]
        pos += 12 + length


def png_info(path):
    data = path.read_bytes()
    for ctype, body in png_chunks(data):
        if ctype == b"IHDR":
            w, h, depth, color = struct.unpack(">IIBB", body[:10])
            return w, h, depth, color
    raise ValueError("no IHDR")


def png_rows(path):
    """Decode an 8-bit RGB/RGBA PNG; yields (bytes-per-pixel, row bytearray)."""
    data = path.read_bytes()
    idat = b""
    for ctype, body in png_chunks(data):
        if ctype == b"IHDR":
            w, h, depth, color = struct.unpack(">IIBB", body[:10])
        elif ctype == b"IDAT":
            idat += body
    if depth != 8 or color not in (2, 6):
        raise ValueError(f"unsupported PNG format depth={depth} color={color}")
    bpp = 3 if color == 2 else 4
    raw = zlib.decompress(idat)
    stride = w * bpp
    prev = bytearray(stride)
    pos = 0
    for _ in range(h):
        ft = raw[pos]
        line = bytearray(raw[pos + 1:pos + 1 + stride])
        pos += 1 + stride
        if ft == 1:
            for i in range(bpp, stride):
                line[i] = (line[i] + line[i - bpp]) & 255
        elif ft == 2:
            for i in range(stride):
                line[i] = (line[i] + prev[i]) & 255
        elif ft == 3:
            for i in range(stride):
                left = line[i - bpp] if i >= bpp else 0
                line[i] = (line[i] + ((left + prev[i]) >> 1)) & 255
        elif ft == 4:
            for i in range(stride):
                a = line[i - bpp] if i >= bpp else 0
                b = prev[i]
                c = prev[i - bpp] if i >= bpp else 0
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                pr = a if (pa <= pb and pa <= pc) else (b if pb <= pc else c)
                line[i] = (line[i] + pr) & 255
        yield bpp, line
        prev = line


def png_is_neutral(path):
    """True if every pixel has R == G == B (no colour anywhere)."""
    for bpp, line in png_rows(path):
        if line[0::bpp] != line[1::bpp] or line[1::bpp] != line[2::bpp]:
            return False
    return True


def png_alpha_ok(path):
    """Transparent variants: the corner must be fully clear and some pixel opaque."""
    first = True
    opaque = False
    for bpp, line in png_rows(path):
        if bpp != 4:
            return False
        if first and line[3] != 0:
            return False
        first = False
        opaque = opaque or (255 in line[3::4])
    return opaque


def main(argv):
    parser = argparse.ArgumentParser(
        prog="render.py", description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--check-gray", action="store_true",
                        help="fail on any non-neutral pixel (in-game examples are exempt)")
    parser.add_argument("--dry-run", action="store_true", help="list what would be rendered; write nothing")
    parser.add_argument("filters", nargs="*", metavar="name-filter",
                        help="render only the outputs whose path contains one of these")
    args = parser.parse_args(argv)
    check_gray = args.check_gray
    filters = args.filters
    todo = [j for j in jobs() if not filters or any(f in j[4] for f in filters)]
    if args.dry_run:
        for j in todo:
            print(j[4])
        print(f"{len(todo)} image(s); data.js would be regenerated")
        return 0
    if not todo:
        print(f"no output matches {filters}")
        return 1
    n_t, n_c = write_data_js()
    print(f"data.js: {n_t} templates, {n_c} categories")
    with concurrent.futures.ThreadPoolExecutor(max_workers=4) as pool:
        list(pool.map(render, todo))
    failures = 0
    for page, query, w, h, name, transparent in todo:
        path = OUT / name
        if not path.exists():
            print(f"FAIL {name}: not rendered")
            failures += 1
            continue
        pw, ph, depth, color = png_info(path)
        w, h = canvas(query, w, h)
        size = path.stat().st_size
        photo = name.startswith(PHOTO_DIR)
        limit = PHOTO_MAX_BYTES if photo else MAX_BYTES
        problems = []
        if (pw, ph) != (w, h):
            problems.append(f"size {pw}x{ph} != {w}x{h}")
        if transparent and (color != 6 or not png_alpha_ok(path)):
            problems.append("background is not transparent")
        if size > limit:
            problems.append(f"{size} bytes > {limit}")
        if check_gray and not photo and not png_is_neutral(path):
            problems.append("contains non-neutral (colored) pixels")
        status = "FAIL" if problems else "ok  "
        failures += bool(problems)
        print(f"{status} {name:52s} {pw}x{ph} {size / 1024:7.1f} KB "
              + "; ".join(problems))
    print(f"{len(todo) - failures}/{len(todo)} ok")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

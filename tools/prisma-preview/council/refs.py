"""Collects the UI council's reference images into build/council/refs (docs/UI-COUNCIL.md).

The references are what a player sees around Dova Stash's page, all in game at 1920x1080:
  nordic-*.jpg   Nordic UI (the player's own skin) from its installers' FOMOD screenshots in the MO2 downloads.
                 The big captions on them are the mod page's annotations, not part of the UI.
  before-*.png   the old Dova Stash menus (UIExtensions lists) from an in-game autotest run.
They are third-party or old captures: they stay out of git (build/ is ignored). Run again on a new machine.

Usage: python -I refs.py [--downloads DIR] [--shots DIR] [--out DIR]   (needs 7-Zip's 7z.exe)
"""
import argparse
import glob
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", "..", ".."))

# (archive glob in the MO2 downloads, file inside it, name in refs/)
NORDIC = [
	("Assorted Nordic UI Tweaks and Patches 160938 2.4 *.7z", "fomod/inventory.jpg", "nordic-inventory.jpg"),
	("Assorted Nordic UI Tweaks and Patches 160938 2.4 *.7z", "fomod/journal.jpg", "nordic-journal.jpg"),
	("Assorted Nordic UI Tweaks and Patches 160938 2.4 *.7z", "fomod/mcm.jpg", "nordic-mcm.jpg"),
	("Nordic UI - Tween Menu Reskin and Fixes - Original *.7z", "fomod/original.jpg", "nordic-tween.jpg"),
]
BEFORE = [("shot-list.png", "before-container-list.png"), ("shot-master.png", "before-home-list.png")]


def seven_zip():
	for exe in (shutil.which("7z"), r"C:\Program Files\7-Zip\7z.exe", r"C:\Program Files (x86)\7-Zip\7z.exe"):
		if exe and os.path.exists(exe):
			return exe
	sys.exit("7-Zip not found")


def main():
	ap = argparse.ArgumentParser()
	ap.add_argument("--downloads", default=r"E:\modding\Kexodus Skyrim\downloads")
	ap.add_argument("--shots", default=r"E:\AI Projects\Dovastash\build\autotest\20261127-135858\shots")
	ap.add_argument("--out", default=os.path.join(ROOT, "build", "council", "refs"))
	a = ap.parse_args()
	os.makedirs(a.out, exist_ok=True)
	z = seven_zip()
	got = []
	for pattern, inner, name in NORDIC:
		hits = sorted(glob.glob(os.path.join(a.downloads, pattern)))
		if not hits:
			print(f"missing archive: {pattern}")
			continue
		with tempfile.TemporaryDirectory() as tmp:
			subprocess.run([z, "e", "-y", f"-o{tmp}", hits[-1], inner], check=True, stdout=subprocess.DEVNULL)
			src = os.path.join(tmp, os.path.basename(inner))
			if os.path.exists(src):
				shutil.copyfile(src, os.path.join(a.out, name))
				got.append(name)
	for src, name in BEFORE:
		p = os.path.join(a.shots, src)
		if os.path.exists(p):
			shutil.copyfile(p, os.path.join(a.out, name))
			got.append(name)
		else:
			print(f"missing shot: {p}")
	print(f"{len(got)} references in {a.out}: {', '.join(got)}")


if __name__ == "__main__":
	main()

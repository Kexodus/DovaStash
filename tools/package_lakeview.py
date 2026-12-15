"""Rebuild the Lakeview test overlay and kit from the deployed Release build."""

from io import BytesIO
from pathlib import Path
import shutil
from tempfile import TemporaryDirectory
from zipfile import ZipFile, ZIP_DEFLATED


ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "build"
OVERLAY = "DovaStash-Lakeview-Recovery.zip"
KIT = "Lakeview-Test-Kit.zip"
BATCHES = ("DSCheck", "DSContainers", "DSHideSafe", "DSLakeview", "DSRemodel", "DSRestoreSafe")


def archive(files):
    stream = BytesIO()
    with ZipFile(stream, "w", ZIP_DEFLATED, compresslevel=8) as output:
        for name, content in files.items():
            output.writestr(name, content)
    with ZipFile(stream) as check:
        if check.namelist() != list(files) or any(check.read(k) != v for k, v in files.items()):
            raise ValueError("Lakeview archive verification failed")
    return stream.getvalue()


def main():
    cache = (BUILD / "plugin/CMakeCache.txt").read_text(encoding="utf-8").splitlines()
    install = next((line.partition("=")[2] for line in cache if line.startswith("DOVASTASH_DEPLOY_DIR:")), "")
    if not install or "DOVASTASH_DEPLOY:BOOL=ON" not in cache:
        raise SystemExit("Configure deployment and build the Release plugin first.")

    def deployed(source, relative):
        data = source.read_bytes()
        if (Path(install) / relative).read_bytes() != data:
            raise SystemExit(f"Deploy the current build before packaging. Mismatch in {relative}")
        return data

    dll = "SKSE/Plugins/DovaStash.dll"
    files = {dll: deployed(BUILD / "plugin/src/plugin/Release/DovaStash.dll", dll)}
    for name in ("app.js", "style.css"):
        relative = f"PrismaUI/views/DovaStash/{name}"
        files[relative] = deployed(ROOT / "dist/Data" / relative, relative)

    overlay = archive(files)
    console = ROOT / "tools/lakeview-test"
    kit = {"LAKEVIEW-TEST.md": (ROOT / "docs/LAKEVIEW-TEST.md").read_bytes(), OVERLAY: overlay}
    for batch in BATCHES:
        name = batch + ".txt"
        kit[f"Console/{name}"] = deployed(console / name, f"root/{name}")
    kit["Console/Lakeview-containers.csv"] = (console / "Lakeview-containers.csv").read_bytes()

    # Stage both archives before replacing either previous download.
    downloads = {OVERLAY: overlay, KIT: archive(kit)}
    previous = BUILD / "repairs/previous"
    previous.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(dir=BUILD) as stage:
        for name, content in downloads.items():
            if (BUILD / name).exists() and not (previous / name).exists():
                shutil.copy2(BUILD / name, previous / name)
            (Path(stage) / name).write_bytes(content)
        for name, content in downloads.items():
            (Path(stage) / name).replace(BUILD / name)
            if (BUILD / name).read_bytes() != content:
                raise OSError(f"Verification failed for {name}")
            print("Verified", BUILD / name)


if __name__ == "__main__":
    main()

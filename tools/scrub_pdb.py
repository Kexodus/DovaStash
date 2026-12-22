#!/usr/bin/env python3
"""scrub_pdb.py - blank the builder's Windows user name in a release PDB.

The linker writes its temporary files' paths (C:\\Users\\<name>\\AppData\\...) into the PDB. The name is overwritten with
as many x's, so no offset in the file moves and debuggers and crash loggers read it as before. Run by
src/plugin/cmake/Package.cmake on the staged copy, never on the build's own PDB.

Usage: python -I tools/scrub_pdb.py <file.pdb>
"""
import re
import sys

PATTERN = re.compile(rb"([A-Za-z]:[\\/]Users[\\/])([^\\/\x00]+)(?=[\\/])", re.IGNORECASE)


def scrub(data: bytes) -> tuple[bytes, int]:
	return PATTERN.subn(lambda m: m.group(1) + b"x" * len(m.group(2)), data)


def main() -> int:
	if len(sys.argv) != 2:
		print(__doc__)
		return 2
	with open(sys.argv[1], "rb") as f:
		data = f.read()
	out, count = scrub(data)
	assert len(out) == len(data)
	if out != data:
		with open(sys.argv[1], "wb") as f:
			f.write(out)
	print(f"{count} path(s) scrubbed")
	return 0


if __name__ == "__main__":
	sys.exit(main())

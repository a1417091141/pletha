#!/usr/bin/env python3
"""Build the lightweight Linux core tarball from source.

    python3 packaging/build_core.py

Assembles dist/pletha-<version>-core.tar.gz: compiler, MCP server,
GUI, install.sh, examples and the vendored QuickJS/Lua sources.
Heavy toolchains (zig/go/rust/csharp) stay optional extensions.
"""
import shutil, tarfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
VERSION = "0.22.0"

def main():
    work = ROOT / "dist" / "core-build"
    if work.exists():
        shutil.rmtree(work)
    pkg = work / f"pletha-{VERSION}"
    (pkg / "examples").mkdir(parents=True)
    (pkg / "vendor" / "quickjs").mkdir(parents=True)
    (pkg / "vendor" / "lua").mkdir(parents=True)

    for name in ["pletha", "pletha-mcp", "pletha-gui", "install.sh",
                 "README.md", "LICENSE"]:
        shutil.copy(ROOT / name, pkg / name)
    for ple in ROOT.glob("*.ple"):
        shutil.copy(ple, pkg / "examples" / ple.name)
    for pat in ["*.c", "*.h"]:
        for f in (ROOT / "vendor" / "quickjs").glob(pat):
            shutil.copy(f, pkg / "vendor" / "quickjs" / f.name)
        for f in (ROOT / "vendor" / "lua").glob(pat):
            shutil.copy(f, pkg / "vendor" / "lua" / f.name)
    for extra in ["vendor/quickjs/LICENSE", "vendor/quickjs/VERSION.txt",
                  "vendor/lua/readme.html"]:
        src = ROOT / extra
        if src.exists():
            shutil.copy(src, pkg / extra)

    out = ROOT / "dist" / f"pletha-{VERSION}-core.tar.gz"
    with tarfile.open(out, "w:gz") as tf:
        tf.add(pkg, arcname=pkg.name)
    print(f"done: {out} ({out.stat().st_size/1024:.0f} KB)")

if __name__ == "__main__":
    main()

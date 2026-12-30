#!/usr/bin/env python3
"""Build the Windows distribution zip from source (any host OS).

    python3 packaging/build_windows.py

Downloads the CPython embeddable package + headers/import lib,
compiles pletha.exe (launcher) with zig cc, and assembles
dist/pletha-<version>-windows-x64.zip. Zig itself is NOT bundled:
pletha.exe downloads it as an extension on first compile.
Anyone can reproduce this from the public source tree.
"""
import shutil, subprocess, sys, urllib.request, zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PYVER = "3.12.10"
VERSION = "0.22.0"

def zig():
    for cand in [shutil.which("zig"),
                 str(Path.home() / ".pletha/toolchain/zig/zig"),
                 str(Path.home() / ".pletha/toolchain/zig/zig.exe")]:
        if cand and Path(cand).exists():
            return cand
    sys.exit("error: zig not found (needed to compile pletha.exe)")

def fetch(url, dest):
    if not dest.exists():
        print("downloading", url)
        urllib.request.urlretrieve(url, dest)
    return dest

def main():
    work = ROOT / "dist" / "windows-build"
    if work.exists():
        shutil.rmtree(work)
    pkg = work / f"pletha-{VERSION}-windows-x64"
    pkg.mkdir(parents=True)
    cache = ROOT / "dist" / ".cache"
    cache.mkdir(parents=True, exist_ok=True)

    embed = fetch(f"https://www.python.org/ftp/python/{PYVER}/"
                  f"python-{PYVER}-embed-amd64.zip", cache / "embed.zip")
    nuget = fetch(f"https://api.nuget.org/v3-flatcontainer/python/{PYVER}/"
                  f"python.{PYVER}.nupkg", cache / "nuget.zip")
    pydir = pkg / "python"
    with zipfile.ZipFile(embed) as z:
        z.extractall(pydir)
    # Headers + import library so Python blocks can compile/link.
    with zipfile.ZipFile(nuget) as z:
        for name in z.namelist():
            if name.startswith("tools/include/"):
                target = pydir / "include" / name[len("tools/include/"):]
            elif name.startswith("tools/libs/"):
                target = pydir / "libs" / name[len("tools/libs/"):]
            else:
                continue
            if name.endswith("/"):
                continue
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(z.read(name))
    # Embeddable Python ignores site-packages by default; enable it so
    # @depend python packages installed next to pletha are importable.
    for pth in pydir.glob("python*._pth"):
        text = pth.read_text()
        pth.write_text(text.replace("#import site", "import site"))

    for name in ["pletha", "pletha-mcp", "pletha-gui", "README.md",
                 "LICENSE"]:
        shutil.copy(ROOT / name, pkg / name)
    shutil.copytree(ROOT / "vendor", pkg / "vendor",
                    ignore=shutil.ignore_patterns(
                        "*.o", "*.a", "*.o.d", ".obj", "__pycache__"))
    examples = pkg / "examples"
    examples.mkdir()
    for ple in ROOT.glob("*.ple"):
        shutil.copy(ple, examples / ple.name)

    z = zig()
    for exe in ["pletha.exe", "pletha-mcp.exe", "pletha-gui.exe"]:
        subprocess.run([z, "cc", "-target", "x86_64-windows-gnu", "-O2",
                        "-s", str(ROOT / "packaging/pletha-launcher.c"),
                        "-o", str(pkg / exe)], check=True)
    out = ROOT / "dist" / f"pletha-{VERSION}-windows-x64.zip"
    with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as zf:
        for f in sorted(pkg.rglob("*")):
            if f.is_file():
                zf.write(f, f.relative_to(work))
    print(f"done: {out} ({out.stat().st_size/1024/1024:.1f} MB)")

if __name__ == "__main__":
    main()

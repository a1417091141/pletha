# Pletha — one file, many languages, zero glue

A single-file polyglot compiler. Write C, C++, assembly, Python,
JavaScript, Lua, Zig, Rust, Go and C# in one `.ple` file, compile to
one executable with one command:

```sh
./pletha demo2.ple -o demo2 --run
```

## The idea

Existing tools each miss something:

- **GraalVM** is mature and fast, but you embed languages through an
  API and string literals, not by writing each language naturally in
  one file.
- **Polyglot Notebooks** mix languages in one file, but run cells
  interactively; they do not produce a standalone program.
- **WebAssembly components** compose languages into one binary, but
  sources stay in separate files behind WIT interface files.
- Small `.poly` experiments exist, but are immature and unverified.

Pletha's bet: **the file format and the zero-glue experience are the
product.** The `@export` lines at the top are the entire interface
definition. Declarations, Python C-API bridge code and type
conversion (int / double / bool / string) are generated for you.
Compiler errors point back to `.ple` line numbers (`#line`), and
`--keep-generated DIR` shows every generated file — no magic.

## Windows

Download `pletha-0.22.0-windows-x64.zip` from Releases, unzip, and run:

```bat
pletha.exe examples\chain.ple --release --run
```

No Python or compiler installation needed: the zip bundles CPython,
and the Zig C/C++ backend downloads itself as an extension on first
compile (~50 MB, one time). C, C++, Python, JavaScript, Lua and Zig
blocks work natively on Windows; the Python DLL is copied next to
your `.exe`. You can also build the Windows distribution yourself
from this source tree on any OS: `python3 packaging/build_windows.py`.

## Install the lightweight core (Linux)

The core package (`dist/pletha-0.22.0-core.tar.gz`, about 0.8 MB)
contains the compiler, MCP server, GUI, examples and the vendored
QuickJS/Lua sources. It needs Python 3 and gcc/g++ for the six core
languages (C, C++, assembly, Python, JavaScript, Lua); Zig, Go, Rust
and C# toolchains are optional extensions.

```sh
tar -xzf pletha-0.22.0-core.tar.gz
cd pletha-0.22.0
./install.sh
pletha examples/chain.ple --release --run
pletha ext list
```

`install.sh` puts the core in `~/.local/share/pletha` and links
`pletha`, `pletha-mcp` and `pletha-gui` into `~/.local/bin`.

## Current state (v0.22.0)

- Languages: C, C++, assembly (native, linked via C ABI),
  Python (CPython embedded, dynamically linked),
  JavaScript (QuickJS 2026-06-04 vendored in `vendor/quickjs`,
  MIT-licensed, statically linked, no runtime dependency),
  Lua 5.4.7 (vendored in `vendor/lua`, MIT-licensed, statically
  linked, full standard library, works on Windows target too).
  npm/LuaRocks packages via `@depend js`/`@depend lua` are not
  supported yet.
- `@export <lang> <type> <name>(<type> <arg>, ...)` interface lines;
  every language can call every other language by name, both ways
  (native/Python/JS/Lua all register each other's exports; see
  `chain.ple`: C++ -> Lua -> JS -> Python -> C in one call chain).
  Boundary types: int/double/bool/string/void and
  list<int>/list<double>/list<string> (native list/array/table in
  script languages, {len, items} struct in C/C++; see `lists.ple`).
  Inline foreign expressions: `@python list<int> { [...] }` inside
  C++, `@cpp int { ... }` inside Python, etc. (see `mixed.ple`;
  inline expressions cannot capture local variables).
  Auto-detection: @lang/@export optional; bare code is split by
  syntax signals and ple_* functions auto-export (see `bare.ple`).
  Explicit (@lang/@export/typed inline) and implicit (bare code,
  auto-export, untyped inline) styles mix freely (see `mixed2.ple`).
  Zig support via `zig build-obj` (native, Windows target too;
  see `zig.ple`). Seven languages total.
  Rust (rustc staticlib) and Go (cgo c-archive) support; toolchains
  auto-discovered in ~/workspace/tools, ~/.pletha/toolchain, PATH,
  or PLETHA_RUSTC/PLETHA_GO (see `rustgo.ple`). Nine languages.
  Rust/Go on Windows target not yet supported.
  @depend rust (crates via generated Cargo project) and @depend go
  (modules via generated go.mod) supported (see `deps2.ple`).
  C# via .NET NativeAOT: shared library embedded into the exe
  (memfd+dlopen shim), single-file output, ~1.1 MB, ~10s compile.
  Ten languages. Windows target for C# not yet supported.
  Lightweight core + extensions: `pletha ext list/install/remove`
  downloads heavy toolchains (zig/go/rust/csharp) into
  ~/.pletha/toolchain on demand; core needs none of them.
  Test suite: `tests/run_tests.sh` (26 checks).
- Single-language files compile too: `pletha main.py`, `pletha app.go`,
  `pletha Program.cs`, `pletha main.rs` (also .c/.cpp/.js/.lua/.zig/.s)
  each produce one standalone executable, since every toolchain is
  already integrated. The GUI compiles whatever file is open.
- Types across the boundary: `int`, `double`, `bool`, `string`, `void`
- `--run` compile-and-run, `--keep-generated` for transparency
- `--release` size optimization (-Os, LTO, gc-sections, strip);
  every build reports the final executable size
- `@depend <lang> <package>` dependency declarations in the same
  file: native libs via pkg-config (fallback `-l<name>`), Python
  packages checked for presence and version at compile time;
  resolved versions recorded in `<name>.lock.json`.
  `--auto-deps` detects missing declarations from imports/includes
  (`zlib.h`->zlib, `import requests`->requests, `PIL`->Pillow,
  `cv2`->opencv-python, X11/cairo/SDL2/openssl/...), and
  `--write-deps` writes them back into the source file. The MCP
  server and Playground GUI enable auto-detection by default.
- Known limit: the Python bridge links the system `libpython`
  dynamically, so the executable still needs a Python runtime on
  the target machine. Static embedding / bundling is future work.

## Windows cross-compilation

`--target windows-x64` cross-compiles a Windows `.exe` from Linux
using Zig (`zig cc` / `zig c++`, found via `$PLETHA_ZIG`, PATH, or
`~/workspace/tools/zig-*/zig`). C, C++, JavaScript and Lua (QuickJS/Lua built
for Windows, statically linked) are supported; Python and assembly
blocks are rejected with a clear error for now. `--gui` sets the PE
GUI subsystem (no console window).

- `demo-win.ple` -> `demo-win.exe` (console, 1.29 MB release)
- `gui-win.ple` -> `gui-win.exe` (Win32 GUI, 1.14 MB release)

Both verified as PE32+ x86-64 executables with the correct subsystem.
The native Windows compiler itself (see above) is verified on a real
Windows machine: it compiled and ran the five-language `chain.ple`
(C + C++ + JavaScript + Lua + Python) end to end.

## AI interface

Pletha is designed to be written by AI agents as well as humans:

- `./pletha app.ple --check --json` validates without compiling and
  returns structured JSON (languages, exports, dependencies, or an
  error with the original `.ple` line number).
- `--json` on a build/run returns one JSON object: ok, output path,
  size, captured stdout, exit code, or a structured error.
- `./pletha-mcp` is an MCP server (stdio) exposing `pletha_spec`
  (full language spec in one call), `pletha_check`, `pletha_build`
  and `pletha_run`, so an AI agent can learn the language, write a
  `.ple` file, and iterate against structured errors in one loop.

## Playground GUI

The compiler is CLI-first (AI agents, scripts, CI), with a human
companion: `./pletha-gui` serves a local web playground at
http://127.0.0.1:8765 — edit one `.ple` file, pick a target
(Linux / Windows x64), and Check / Build / Run in the browser.
It is a thin shell over the same `--json` interface the MCP
server uses, so all three front-ends share one core.

## Naming note

**Pletha** (pronounced PLETH-uh) comes from the Greek root
*pleth-* — fullness, abundance, many — as in "plethora". Source
files use the short extension **`.ple`**, like Kotlin's `.kt` or
Rust's `.rs`. The earlier placeholder names (`polyc`, `.poly`)
were dropped because they collided with existing projects
(nexon33/polyglot, Poly/ML's `polyc`).

## GUI programs

Yes: `gui.ple` is a working GUI example (C + Python + JavaScript
logic, C++ window via X11 + Cairo, declared with `@depend c x11`
and `@depend c cairo`). It compiles to a ~954 KB release
executable; see `gui-screenshot.png`. This example is Linux-only;
cross-platform GUI routes are Qt/GTK (native widgets), SDL/raylib
(graphics/games), or a WebView with HTML/CSS/JS UI.

## Implementation decision

The compiler driver stays in Python while the language and feature
set are still moving fast; it will be rewritten (Rust preferred)
once the syntax stabilizes, mainly for single-binary distribution.
The driver language does not affect output size or performance,
since the backends are gcc/g++/CPython either way.

## Roadmap toward "better than the rest" (in its niche)

1. Rust and Go via their C ABI exports — same `@export`
   interface. (JavaScript via QuickJS landed in v0.5.0.)
2. Richer boundary types: lists, records, callbacks, async, and
   exceptions mapped to a common error type.
3. Editor support: syntax highlighting per block, LSP that forwards
   to each language's own server, errors in `.ple` coordinates.
4. Incremental builds (cache unchanged blocks), watch mode,
   single-command cross-compilation (incl. Windows `.exe`).
5. Truly standalone output: static Python/JS runtimes or bundling,
   so the result is one file you can copy anywhere.
6. Dependency management beyond checking: a project-local cache
   (`.pletha/deps/`) that downloads and pins each language's
   packages (pip wheels, crates, npm, vcpkg/conan for C/C++),
   so builds are reproducible and do not pollute the system;
   `--standalone` then bundles exactly the locked set.

Honest scope: this will not beat GraalVM on maturity, language
coverage or JIT performance. The winnable niche is the simplest
possible experience for mixing native code with scripting languages
in a single file.

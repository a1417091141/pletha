#!/usr/bin/env bash
# Pletha test suite: builds and runs every example, checks output.
set -u
cd "$(dirname "$0")/.." || exit 1
TMP=$(mktemp -d)
PASS=0; FAIL=0

check() {  # name, expected-substring, command...
  local name="$1" expect="$2"; shift 2
  local out
  out=$("$@" 2>&1)
  if echo "$out" | grep -qF "$expect"; then
    echo "PASS  $name"; PASS=$((PASS+1))
  else
    echo "FAIL  $name (expected: $expect)"; echo "$out" | tail -5
    FAIL=$((FAIL+1))
  fi
}

check "ext list" "Pletha extensions" ./pletha ext list
check "version"        "pletha 0."        ./pletha --version
check "demo (c/cpp/asm)" "asm says  6 *  7 = 42" \
  ./pletha demo.ple -o "$TMP/demo" --release --run --no-lock
check "demo2 (python)" "9 squared = 81" \
  ./pletha demo2.ple -o "$TMP/demo2" --release --run --no-lock
check "demo3 (deps)"   "crc32(\"hello\") = 907060870" \
  ./pletha demo3.ple -o "$TMP/demo3" --release --run
check "demo4 (js)"     "fib(15)   = 610" \
  ./pletha demo4.ple -o "$TMP/demo4" --release --run --no-lock
check "demo5 (lua)"    "Lua->C : (3 + 4) * 2 = 14" \
  ./pletha demo5.ple -o "$TMP/demo5" --release --run --no-lock
check "chain (all call all)" "C++ -> Lua -> JS -> Python -> C : 1120" \
  ./pletha chain.ple -o "$TMP/chain" --release --run --no-lock
check "lists"          "Python squares: 1 4 9 16" \
  ./pletha lists.ple -o "$TMP/lists" --release --run --no-lock
check "mixed (inline)" "inline python: 1 4 9 16 25" \
  ./pletha mixed.ple -o "$TMP/mixed" --release --run --no-lock
check "bare (auto-detect)" "Lua    : hello" \
  ./pletha bare.ple -o "$TMP/bare" --release --run --no-lock
check "mixed styles" "inline python no-type = 42" \
  ./pletha mixed2.ple -o "$TMP/mixed2" --release --run --no-lock
check "zig" "Zig->C : (3 + 4) * 2 = 14" \
  ./pletha zig.ple -o "$TMP/zigdemo" --release --run --no-lock
check "rust+go" "Go->C   : (3 + 4) * 3 = 21" \
  ./pletha rustgo.ple -o "$TMP/rustgo" --release --run --no-lock
check "rust/go deps" "rust itoa len(12345) = 5" \
  ./pletha deps2.ple -o "$TMP/deps2" --release --run --no-lock
check "csharp" "C#->C : (3 + 4) * 2 = 14" \
  ./pletha csharp.ple -o "$TMP/csharpdemo" --release --run --no-lock
check "tool (py->cpp)" "errors (counted in C++): 3" \
  ./pletha tool.ple -o "$TMP/tool" --release --run --no-lock
check "check --json"   '"ok": true' \
  ./pletha demo4.ple --check --json
check "auto-deps"      "auto-deps: added @depend c zlib" \
  bash -c "grep -v '^@depend' demo3.ple > $TMP/nodeps.ple && \
           ./pletha $TMP/nodeps.ple -o $TMP/nodeps --auto-deps --run --no-lock"
check "windows exe"    "PE32+ executable" \
  bash -c "./pletha demo-win.ple -o $TMP/demo-win --target windows-x64 \
           --release --no-lock >/dev/null 2>&1 && file $TMP/demo-win.exe"
check "windows gui"    "PE32+ executable (GUI)" \
  bash -c "./pletha gui-win.ple -o $TMP/gui-win --target windows-x64 \
           --gui --release --no-lock >/dev/null 2>&1 && file $TMP/gui-win.exe"
check "bad language error" "unsupported language 'java'" \
  bash -c "printf '@lang java\nclass Main {}\n@end\n' > $TMP/bad.ple && \
           ./pletha $TMP/bad.ple --check 2>&1; true"
check "python cross to windows needs win host" "build on Windows" \
  bash -c "./pletha demo2.ple -o $TMP/x --target windows-x64 2>&1; true"
check "single .py file" "py single ok" \
  bash -c "printf 'print(\"py single ok\")\n' > $TMP/a.py && \
           ./pletha $TMP/a.py -o $TMP/apy --release --run --no-lock"
check "single .js file" "js single ok" \
  bash -c "printf 'console.log(\"js single ok\");\n' > $TMP/a.js && \
           ./pletha $TMP/a.js -o $TMP/ajs --release --run --no-lock"
check "single .rs file" "rust single ok" \
  bash -c "printf 'fn main(){println!(\"rust single ok\");}\n' > $TMP/a.rs && \
           ./pletha $TMP/a.rs -o $TMP/ars --release --run --no-lock"

echo "----------------------------------------"
echo "passed: $PASS, failed: $FAIL"
[ "$FAIL" -eq 0 ]

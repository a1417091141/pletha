#!/usr/bin/env bash
# Install the lightweight Pletha core for the current user.
# The compiler, MCP server, GUI and vendored QuickJS/Lua sources live
# together under ~/.local/share/pletha; only symlinks go on PATH.
# Heavy language toolchains stay optional: pletha ext install <name>
set -eu

SRC=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
DEST=${PLETHA_HOME:-"$HOME/.local/share/pletha"}
BIN_DIR=${PLETHA_BIN_DIR:-"$HOME/.local/bin"}

if [ "$SRC" = "$DEST" ]; then
  echo "Pletha is already running from $DEST"
else
  mkdir -p "$DEST" "$BIN_DIR"
  # Copy the core only; examples are useful, build outputs are not.
  cp -a "$SRC/pletha" "$SRC/pletha-mcp" "$SRC/pletha-gui" \
        "$SRC/install.sh" "$SRC/README.md" "$DEST/"
  rm -rf "$DEST/vendor" "$DEST/examples"
  mkdir -p "$DEST/vendor/quickjs" "$DEST/vendor/lua"
  cp -a "$SRC"/vendor/quickjs/*.c "$SRC"/vendor/quickjs/*.h \
        "$SRC/vendor/quickjs/LICENSE" "$DEST/vendor/quickjs/"
  cp -a "$SRC"/vendor/lua/*.c "$SRC"/vendor/lua/*.h \
        "$DEST/vendor/lua/"
  [ -f "$SRC/vendor/lua/readme.html" ] && \
    cp -a "$SRC/vendor/lua/readme.html" "$DEST/vendor/lua/"
  if [ -d "$SRC/examples" ]; then
    cp -a "$SRC/examples" "$DEST/examples"
  fi
fi

mkdir -p "$BIN_DIR"
for cmd in pletha pletha-mcp pletha-gui; do
  chmod +x "$DEST/$cmd"
  ln -sfn "$DEST/$cmd" "$BIN_DIR/$cmd"
done

echo "Installed Pletha core to $DEST"
echo "Commands linked in $BIN_DIR: pletha pletha-mcp pletha-gui"
case ":$PATH:" in
  *":$BIN_DIR:"*) ;;
  *) echo "Note: add $BIN_DIR to PATH to run pletha from any directory." ;;
esac
"$BIN_DIR/pletha" --version

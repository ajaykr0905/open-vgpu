#!/bin/sh
# One-line installer for open-vgpu (Open Source Core by Nodus Compute).
# Usage:
#   curl -fsSL https://raw.githubusercontent.com/nodus-compute/open-vgpu/main/install.sh | bash
set -eu

REPO="nodus-compute/open-vgpu"
PREFIX="${OPEN_VGPU_PREFIX:-/opt/open-vgpu}"
STATE_DIR="${OPEN_VGPU_STATE_DIR:-/var/lib/nodus-dc}"
BIN_DIR="${OPEN_VGPU_BIN_DIR:-/usr/local/bin}"

if ! command -v python3 >/dev/null 2>&1; then
  echo "Error: python3 (3.11+) is required." >&2
  exit 1
fi

TMPDIR=$(mktemp -d)
trap 'rm -rf "$TMPDIR"' EXIT INT TERM

echo "Downloading nodus-gpu from github.com/$REPO..."
curl -fsSL "https://github.com/$REPO/archive/refs/heads/main.tar.gz" -o "$TMPDIR/nodus-gpu.tar.gz"
tar -xzf "$TMPDIR/nodus-gpu.tar.gz" -C "$TMPDIR"
SRC_DIR=$(find "$TMPDIR" -maxdepth 1 -type d -name "nodus-*" | head -n 1)

mkdir -p "$TMPDIR/dist"
python3 -c "import sys; sys.path.insert(0, '$SRC_DIR'); import build_backend; print(build_backend.build_wheel('$TMPDIR/dist'))" >/dev/null
WHEEL=$(ls -t "$TMPDIR"/dist/*.whl | head -n 1)

SUDO=""
if [ "$(id -u)" -ne 0 ] && command -v sudo >/dev/null 2>&1; then
  SUDO="sudo"
fi

$SUDO python3 "$SRC_DIR/tools/install.py" install \
  --wheel "$WHEEL" \
  --prefix "$PREFIX" \
  --state-dir "$STATE_DIR"

if command -v gcc >/dev/null 2>&1 && [ -f "$SRC_DIR/shim/build.sh" ]; then
  $SUDO mkdir -p "$PREFIX/shim"
  $SUDO cp -R "$SRC_DIR/shim/"* "$PREFIX/shim/"
  $SUDO sh "$PREFIX/shim/build.sh" "$PREFIX/shim/build"
fi

$SUDO ln -sf "$PREFIX/current/bin/open-vgpu" "$BIN_DIR/open-vgpu"
$SUDO ln -sf "$PREFIX/current/bin/vgpu" "$BIN_DIR/vgpu"
$SUDO ln -sf "$PREFIX/current/bin/nodus-gpu" "$BIN_DIR/nodus-gpu"
$SUDO ln -sf "$PREFIX/current/bin/nodus-dc" "$BIN_DIR/nodus-dc"

echo ""
echo "Installed open-vgpu -> $BIN_DIR/open-vgpu (aliases: vgpu, nodus-gpu, nodus-dc)"
echo "Run: open-vgpu quickstart"

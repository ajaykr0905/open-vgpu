#!/bin/sh
# One-line installer for open-source nodus-dc (Part 1: Local GPU Core).
# Installs into /opt/nodus-dc and links /usr/local/bin/nodus-dc on PATH.
set -eu

PREFIX="${NODUS_DC_PREFIX:-/opt/nodus-dc}"
STATE_DIR="${NODUS_DC_STATE_DIR:-/var/lib/nodus-dc}"
WHEEL="${1:-}"

if [ -z "$WHEEL" ]; then
  HERE=$(cd "$(dirname "$0")/.." && pwd)
  echo "Building nodus-dc wheel from $HERE..."
  mkdir -p "$HERE/dist"
  python3 -c "import pathlib, sys; sys.path.insert(0, '$HERE'); import build_backend; print(build_backend.build_wheel('$HERE/dist'))" >/dev/null
  WHEEL=$(ls -t "$HERE"/dist/nodus_datacenter-*.whl | head -n 1)
fi

if [ ! -f "$WHEEL" ]; then
  echo "Wheel not found: $WHEEL" >&2
  exit 1
fi

python3 "$(dirname "$0")/../tools/install.py" install \
  --wheel "$WHEEL" \
  --prefix "$PREFIX" \
  --state-dir "$STATE_DIR"

ln -sf "$PREFIX/current/bin/nodus-dc" /usr/local/bin/nodus-dc
ln -sf "$PREFIX/current/bin/nodus-gpu" /usr/local/bin/nodus-gpu
echo "Installed Nodus GPU (Open Source Core) -> /usr/local/bin/nodus-gpu (alias: nodus-dc)"
echo "Run: nodus-gpu quickstart"

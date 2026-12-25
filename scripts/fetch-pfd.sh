#!/usr/bin/env bash
# Fetches portable-file-dialogs (one header, WTFPL), the desktop app's native
# file and folder pickers, to external/portable-file-dialogs at a fixed commit
# and checks its hash. bootstrap.sh runs it.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
COMMIT=c12ea8c9a727f5320a2b4570aee863bbede2a204
BASE=https://raw.githubusercontent.com/samhocevar/portable-file-dialogs/$COMMIT
HEADER_SHA256=5cb1e6e63af588a274c676519be4cd763ce77904632c58a5b1393b438d1c7c6a
LICENSE_SHA256=d20ad7990610153b563c52681da860b8302afcf0778f75237f8815c07d05141f
DIR="$ROOT/external/portable-file-dialogs"
sum() { sha256sum "$1" 2>/dev/null | cut -d' ' -f1 || shasum -a 256 "$1" | cut -d' ' -f1; }
if [ -f "$DIR/portable-file-dialogs.h" ] && [ "$(sum "$DIR/portable-file-dialogs.h")" = "$HEADER_SHA256" ]; then
    echo "  pfd:       ${COMMIT:0:7} (external/portable-file-dialogs)"
    exit 0
fi
mkdir -p "$DIR"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
curl -fsSL "$BASE/portable-file-dialogs.h" -o "$tmp/portable-file-dialogs.h"
curl -fsSL "$BASE/COPYING" -o "$tmp/COPYING"
[ "$(sum "$tmp/portable-file-dialogs.h")" = "$HEADER_SHA256" ] || { echo "pfd: header hash differs" >&2; exit 1; }
[ "$(sum "$tmp/COPYING")" = "$LICENSE_SHA256" ] || { echo "pfd: licence hash differs" >&2; exit 1; }
mv "$tmp/portable-file-dialogs.h" "$tmp/COPYING" "$DIR/"
echo "  pfd:       ${COMMIT:0:7} (external/portable-file-dialogs)"

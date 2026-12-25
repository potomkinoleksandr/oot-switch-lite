#!/usr/bin/env bash
# Fetches the desktop app's typeface, IBM Plex (SIL Open Font License 1.1):
# Plex Sans Regular and SemiBold for the interface, Plex Mono Regular for the
# activity log, to external/fonts at a fixed commit, each checked against its
# hash. build-gui.sh runs it. (borealis's own fonts are the console's and do
# not go into the desktop app.)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
COMMIT=ba3013d72a8419a22c758cc51c44e04ac7ea565b
BASE=https://raw.githubusercontent.com/IBM/plex/$COMMIT/packages
DIR="$ROOT/external/fonts"
# name  path under packages/  sha256
FILES="
IBMPlexSans-Regular.ttf plex-sans/fonts/complete/ttf/IBMPlexSans-Regular.ttf b47ebd72b5ce53b60f909033ff84d6fc12358cc147e2981f8c321ad3f36246b6
IBMPlexSans-SemiBold.ttf plex-sans/fonts/complete/ttf/IBMPlexSans-SemiBold.ttf c51119b25f4a296da2b66edf3201b9aa1735091ed7efc1fca0313346f3851a4d
IBMPlexMono-Regular.ttf plex-mono/fonts/complete/ttf/IBMPlexMono-Regular.ttf 7c6fbddca4b700be918f5f6183d9bd4464fa427fe435f0b480d77fe2bb8c5a43
OFL.txt plex-sans/fonts/complete/ttf/license.txt 91c25c350d3cac39da2736d74f7ba37ef648f5237a4e330a240615bc8d8c4360
"
sum() { sha256sum "$1" 2>/dev/null | cut -d' ' -f1 || shasum -a 256 "$1" | cut -d' ' -f1; }
ok=1
while read -r name path hash; do
    [ -n "$name" ] || continue
    [ -f "$DIR/$name" ] && [ "$(sum "$DIR/$name")" = "$hash" ] || ok=0
done <<< "$FILES"
if [ "$ok" = 1 ]; then
    echo "  fonts:     IBM Plex ${COMMIT:0:7} (external/fonts)"
    exit 0
fi
mkdir -p "$DIR"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
while read -r name path hash; do
    [ -n "$name" ] || continue
    curl -fsSL "$BASE/$path" -o "$tmp/$name"
    [ "$(sum "$tmp/$name")" = "$hash" ] || { echo "fonts: $name hash differs" >&2; exit 1; }
done <<< "$FILES"
mv "$tmp"/* "$DIR/"
echo "  fonts:     IBM Plex ${COMMIT:0:7} (external/fonts)"

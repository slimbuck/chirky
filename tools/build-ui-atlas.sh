#!/bin/sh
# Build the interface atlas (docs/ui-service.md) from assets/ui:
#   src/ui_atlas.h           compiled into both hosts
#   assets/ui/atlas.png      the same texels, 0 clear to 255 solid
#   assets/ui/atlas-4x.png   a preview to review
#   assets/ui/manifest.json  sizes, metrics, glyphs, shapes and hashes
#
#   sh tools/build-ui-atlas.sh          regenerate
#   sh tools/build-ui-atlas.sh --check  regenerate elsewhere and byte-compare
#
# Needs a Mac with the Xcode command-line tools: the font is rasterised by
# CoreText. The manifest records the macOS release that made the approved atlas.
set -eu
cd "$(dirname "$0")/.."
command -v swiftc >/dev/null || { echo "build-ui-atlas: needs swiftc (macOS with Xcode command-line tools)" >&2; exit 1; }
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
swiftc -O tools/ui-atlas.swift -o "$work/ui-atlas"
if [ "${1:-}" = "--check" ]; then
    "$work/ui-atlas" . "$work/out"
    for file in src/ui_atlas.h assets/ui/atlas.png assets/ui/manifest.json; do
        cmp -s "$file" "$work/out/$file" || { echo "build-ui-atlas: $file differs from the approved output" >&2; exit 1; }
    done
    echo "Interface atlas regeneration matches the approved files."
else
    "$work/ui-atlas" . .
fi

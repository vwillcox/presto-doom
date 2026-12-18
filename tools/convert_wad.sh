#!/bin/sh
# Convert an official DOOM IWAD (DOOM.WAD, DOOM2.WAD, DOOM1.WAD) into the
# .whd file that the SD card build loads. Copy the result to the root of the
# SD card, or to a folder named doom.
set -eu
if [ $# -lt 1 ] || [ $# -gt 2 ]; then
    echo "usage: tools/convert_wad.sh DOOM.WAD [OUTPUT.whd]" >&2
    exit 2
fi
resolve() {
    python3 -c 'import pathlib, sys; print(pathlib.Path(sys.argv[1]).resolve(strict=sys.argv[2] == "1"))' "$1" "$2"
}
if [ ! -f "$1" ]; then
    echo "No such file: $1" >&2
    exit 1
fi
wad=$(resolve "$1" 1)
# Relative to where the command was run, before moving to the repository.
out=
if [ $# -eq 2 ]; then
    out=$(resolve "$2" 0)
fi
cd "$(dirname "$0")/.."
if [ -z "$out" ]; then
    name=$(basename "$wad")
    name=$(printf '%s' "${name%.*}" | tr '[:upper:]' '[:lower:]')
    out=$PWD/build/sd-card/$name.whd
fi
mkdir -p "$(dirname "$out")"

cmake -S tools/whd_gen -B build/converter -DCMAKE_BUILD_TYPE=Release > /dev/null
cmake --build build/converter --target whd_gen --parallel > /dev/null
# The full format: the SD build runs registered, Ultimate DOOM and DOOM II.
(cd build/converter && ./whd_gen/whd_gen "$wad" "$out" -no-super-tiny > /dev/null)
python3 tools/verify_demo.py --check-whd "$out"
echo "Converted $(basename "$wad") to $out ($(wc -c < "$out" | tr -d ' ') bytes)."
echo "Copy it to the root of the SD card, or to a folder named doom."

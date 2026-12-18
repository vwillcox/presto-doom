#!/bin/sh
set -eu
# Use the reference image date for Pico SDK binary metadata.
export SOURCE_DATE_EPOCH=1796428800
cd "$(dirname "$0")/.."
project=$PWD
engine=build/engine-presto
patch=$project/patches/presto-demo.patch
if [ ! -d "$engine" ]; then
    git clone --no-hardlinks build/rp2040-doom "$engine"
fi
test "$(git -C "$engine" rev-parse HEAD)" = 29a453c980918a03e40fc8b69b024e7a3bdb5dc2
if git -C "$engine" diff --quiet HEAD; then
    git -C "$engine" apply "$patch"
fi
# Pin the diff format so user git settings cannot change the comparison.
git -C "$engine" diff HEAD --no-ext-diff --no-color --diff-algorithm=myers --src-prefix=a/ --dst-prefix=b/ > build/engine-changes.patch
cmp "$patch" build/engine-changes.patch
patch -s -o "$project/build/st7701-60.cpp.tmp" "$project/build/presto/drivers/st7701/st7701.cpp" < patches/presto-panel-60.patch
mv build/st7701-60.cpp.tmp build/st7701-60.cpp
out=build/demo
data=build/rp2040-doom/doom1.whx
image=build/presto-doom.uf2
if [ -n "${PRESTO_WHD:-}" ]; then
    data=$(python3 -c 'import pathlib, sys; print(pathlib.Path(sys.argv[1]).resolve(strict=True))' "$PRESTO_WHD")
    python3 tools/verify_demo.py --check-whd "$data"
    PRESTO_WHD=$data
    out=build/full
    mkdir -p build/private
    image=build/private/presto-doom-local.uf2
fi
if [ "${PRESTO_SD:-0}" = 1 ]; then
    # Games come from the SD card; PRESTO_WHD, if set, is a built-in choice.
    if [ -z "${PRESTO_WHD:-}" ]; then
        data=$project/build/no-game-data
        : > "$data"
        PRESTO_WHD=$data
        out=build/sd
        image=build/presto-doom-sd.uf2
    else
        out=build/sd-full
        image=build/private/presto-doom-sd-local.uf2
    fi
fi
if [ "${PRESTO_TIMING_DMA:-0}" = 1 ]; then
    patch -s -o "$project/build/st7701-60-dma.cpp.tmp" "$project/build/st7701-60.cpp" < patches/presto-timing-dma.patch
    mv build/st7701-60-dma.cpp.tmp build/st7701-60-dma.cpp
    out=$out-dma
    image=${image%.uf2}-dma.uf2
fi
if [ "${PRESTO_AUDIO_RAM:-0}" = 1 ]; then
    out=$out-audio-ram
    image=${image%.uf2}-audio-ram.uf2
fi
if [ "${PRESTO_PIEZO_GAIN:-0}" = 1 ]; then
    out=$out-piezo
    image=${image%.uf2}-piezo-crop.uf2
fi
clock_mhz=${PRESTO_SYS_CLK_MHZ:-250}
if [ "$clock_mhz" != 250 ]; then
    out=$out-${clock_mhz}mhz
    image=${image%.uf2}-${clock_mhz}mhz.uf2
fi
if [ "${PRESTO_BENCH:-0}" = 1 ]; then
    # USB serial reports need the SDK's TinyUSB submodule.
    git -C build/pico-sdk submodule update --init --depth 1 lib/tinyusb
    out=$out-bench
    image=${image%.uf2}-bench.uf2
fi
if [ "${PRESTO_FRAME_REFERENCE:-0}" = 1 ]; then
    out=$out-reference
    image=${image%.uf2}-reference.uf2
fi
# Reserve the distribution name for the playable shareware configuration.
if [ "$out" = build/demo-dma-piezo ]; then
    PRESTO_MENU_FONT_WAD=${PRESTO_MENU_FONT_WAD:-"$project/build/font.wad"}
    if [ ! -r "$PRESTO_MENU_FONT_WAD" ]; then
        echo "Shareware menu font missing. Set PRESTO_MENU_FONT_WAD or supply build/font.wad." >&2
        exit 1
    fi
    python3 - "$PRESTO_MENU_FONT_WAD" <<'PYTHON'
import hashlib
import sys
from pathlib import Path
from tools.menu_font import extract

digest = hashlib.sha256(extract(Path(sys.argv[1]).read_bytes())).hexdigest()
if digest != "fa257b10f0470e05c7e3b19f12d19c59349bf7a3f04097099876dfb21d0d91f4":
    sys.exit("Unexpected DBIGFONT artwork for the shareware build.")
PYTHON
    image=firmware/presto-doom-doom1.uf2
fi
cmake -DPRESTO_SYS_CLK_MHZ="$clock_mhz" -DPRESTO_BENCH:BOOL="${PRESTO_BENCH:-0}" -DPRESTO_FRAME_REFERENCE:BOOL="${PRESTO_FRAME_REFERENCE:-0}" -DPRESTO_PIEZO_GAIN:BOOL="${PRESTO_PIEZO_GAIN:-0}" -DPRESTO_AUDIO_RAM:BOOL="${PRESTO_AUDIO_RAM:-0}" -DPRESTO_TIMING_DMA:BOOL="${PRESTO_TIMING_DMA:-0}" -DPRESTO_SD:BOOL="${PRESTO_SD:-0}" -S "$engine" -B "$out" -DPRESTO_WHD:FILEPATH="${PRESTO_WHD:-}" -DPRESTO_PROJECT="$project" \
    -DPICO_SDK_PATH="$project/build/pico-sdk" -DPICO_EXTRAS_PATH="$project/build/pico-extras" \
    -DPRESTO_MENU_FONT_WAD:FILEPATH="${PRESTO_MENU_FONT_WAD:-}" -DPICO_BOARD=pimoroni_pico_plus2_rp2350 -DCMAKE_BUILD_TYPE=MinSizeRel \
    -DCMAKE_PREFIX_PATH="$project/build/host"
cmake --build "$out" --target doom_tiny --parallel
build/host/bin/picotool info "$out/src/doom_tiny.uf2"
python3 tools/verify_demo.py "$out/src/doom_tiny.bin" "$out/src/doom_tiny.uf2" "$data"
cp "$out/src/doom_tiny.uf2" "$image"
echo "Verified firmware: $image"

#!/usr/bin/env bash
# Regenerates docs/images/*.png from the interface code, with sample data.
# Needs git, g++, python3 with Pillow.   Usage: tools/screenshots/build.sh [en|it] [output folder]
set -euo pipefail
cd "$(dirname "$0")"
SRC=../../firmware/src; OUT="${2:-../../docs/images}"; W="$(mkdir -p "${WORK:-.work}" && cd "${WORK:-.work}" && pwd)"
mkdir -p "$W/out" "$OUT"
[ -d "$W/M5GFX" ] || git clone -q --depth 1 -b 0.2.6 https://github.com/m5stack/M5GFX.git "$W/M5GFX"
[ -d "$W/ArduinoJson" ] || git clone -q --depth 1 -b v7.2.0 https://github.com/bblanchon/ArduinoJson.git "$W/ArduinoJson"
sed -n '/^const LedCmd LED_CMDS\[\] = {/,/^};/p' $SRC/led.cpp | sed '1d;$d' > "$W/led_cmds.inc"
G="$W/M5GFX/src"
FLAGS=(-std=gnu++17 -O1 -w -DLGFX_LINUX_FB -Ishim -I"$SRC" -I"$W" -I"$G" -I"$W/ArduinoJson/src")
mapfile -t CPP < <(find "$G/lgfx/v1" "$G/lgfx/v1/misc" -maxdepth 1 -name '*.cpp'; find "$G/lgfx/Fonts" "$G/lgfx/utility" -name '*.cpp'; echo "$G/lgfx/v1/panel/Panel_Device.cpp"; echo "$G/lgfx/v1/platforms/framebuffer/common.cpp")
mapfile -t CC < <(find "$G/lgfx/Fonts" "$G/lgfx/utility" -name '*.c')
mkdir -p "$W/obj"; (cd "$W/obj" && gcc -O1 -w -I"$G" -c "${CC[@]}")
g++ "${FLAGS[@]}" -include Arduino.h render.cpp $SRC/{ui,screens,screens2,alerts,luci_screen,demo}.cpp "${CPP[@]}" "$W"/obj/*.o -o "$W/render"
rm -f "$W"/out/*.ppm
"$W/render" "$W/out" "${1:-en}"
python3 - "$W/out" "$OUT" <<'PY'
import sys, pathlib
from PIL import Image
for p in pathlib.Path(sys.argv[1]).glob("*.ppm"):
    Image.open(p).resize((480, 270), Image.NEAREST).save(f"{sys.argv[2]}/{p.stem}.png", optimize=True)
PY

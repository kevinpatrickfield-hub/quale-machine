#!/bin/bash
# Builds the controller without the Arduino app. Needs these, unpacked, from their GitHub releases:
#   CORE   arduino-esp32 3.0.7            LIBS  its esp32-arduino-libs, idf-release_v5.1-632e0c2a
#   GCC    xtensa-esp32s3-elf 12.2.0_20230208     TOOL  esptool 4.6     LGFX  LovyanGFX 1.2.7
# CORE=.. LIBS=.. GCC=.. TOOL=.. LGFX=.. ./build.sh [folder for the pieces]
set -e
HERE=$(cd "$(dirname "$0")" && pwd); OUT=${1:-/tmp/controller}; S=$LIBS/esp32s3; X=$GCC/bin/xtensa-esp32s3-elf-; mkdir -p "$OUT/o"
D=(-DF_CPU=240000000L -DARDUINO=10819 -DARDUINO_ESP32S3_DEV -DARDUINO_ARCH_ESP32 '-DARDUINO_BOARD="ESP32S3_DEV"' '-DARDUINO_VARIANT="esp32s3"' -DARDUINO_PARTITION_huge_app '-DARDUINO_HOST_OS="linux"' '-DARDUINO_FQBN="esp32:esp32:esp32s3"'
  -DESP32=ESP32 -DCORE_DEBUG_LEVEL=0 -DARDUINO_RUNNING_CORE=1 -DARDUINO_EVENT_RUNNING_CORE=1 -DBOARD_HAS_PSRAM -DARDUINO_USB_MODE=1 -DARDUINO_USB_CDC_ON_BOOT=0 -DARDUINO_USB_MSC_ON_BOOT=0 -DARDUINO_USB_DFU_ON_BOOT=0)
I=("@$S/flags/defines" -iprefix "$S/include/" "@$S/flags/includes" "-I$S/qio_opi/include" "-I$CORE/cores/esp32" "-I$CORE/variants/esp32s3" "-I$CORE/libraries/Wire/src" "-I$LGFX/src")
one() { local f=$1 o="$OUT/o/$(echo "$1" | md5sum | cut -c1-12).o"; [ "$o" -nt "$f" ] && [ "$f" != "$HERE/main.cpp" ] && { echo "$o"; return; }
  case $f in *.c) "${X}gcc" -c "@$S/flags/c_flags" -w -Os "${D[@]}" "${I[@]}" "$f" -o "$o";; *.S) "${X}gcc" -c -x assembler-with-cpp "@$S/flags/S_flags" -w -Os "${D[@]}" "${I[@]}" "$f" -o "$o";;
    *) "${X}g++" -c "@$S/flags/cpp_flags" -w -Os "${D[@]}" "${I[@]}" "$f" -o "$o";; esac && echo "$o"; }
{ find "$CORE/cores/esp32" "$CORE/libraries/Wire/src" -name '*.c' -o -name '*.cpp' -o -name '*.S'; find "$LGFX/src/lgfx" -name '*.c' -o -name '*.cpp' | grep -vE 'platforms/(ard|esp32c3|esp32s2|esp8266|frame|open|rp|sam|sdl|spre|stm)'; echo "$HERE/main.cpp"; } > "$OUT/files"
rm -f "$OUT/objects"; N=0; while read -r f; do (one "$f" >> "$OUT/objects" || echo "$f" >> "$OUT/failed") & N=$((N+1)); [ $((N % 4)) = 0 ] && wait; done < "$OUT/files"; wait
[ -e "$OUT/failed" ] && { cat "$OUT/failed"; rm "$OUT/failed"; exit 1; }
"${X}g++" "@$S/flags/ld_flags" "@$S/flags/ld_scripts" "-L$S/lib" "-L$S/ld" "-L$S/qio_opi" -Wl,--wrap=esp_panic_handler -Wl,--start-group $(sort "$OUT/objects") "@$S/flags/ld_libs" -Wl,--end-group -Wl,-EL -o "$OUT/controller.elf"
E=(python3 "$TOOL/esptool.py" --chip esp32s3 elf2image --flash_mode dio --flash_freq 80m --flash_size 4MB)
"${E[@]}" -o "$OUT/start.bin" "$S/bin/bootloader_qio_80m.elf" > /dev/null; "${E[@]}" --elf-sha256-offset 0xb0 -o "$OUT/controller.bin" "$OUT/controller.elf" > /dev/null
python3 "$CORE/tools/gen_esp32part.py" -q "$CORE/tools/partitions/huge_app.csv" "$OUT/map.bin"; cp "$CORE/tools/partitions/boot_app0.bin" "$OUT/choose.bin"
python3 - "$OUT" "$HERE/.." <<'PY'
import hashlib, json, pathlib, sys
out, to = map(pathlib.Path, sys.argv[1:]); parts = []
for name, at in [('start', 0), ('map', 0x8000), ('choose', 0xe000), ('controller', 0x10000)]:
    b = (out / f'{name}.bin').read_bytes(); b += b'\xff' * (-len(b) % 4); (to / f'{name}.bin').write_bytes(b); parts.append({'at': at, 'file': f'{name}.bin', 'md5': hashlib.md5(b).hexdigest()})
(to / 'controller.json').write_text(json.dumps({'parts': parts}, indent=1) + '\n'); print([p['file'] for p in parts], len(b))
PY
"${X}size" "$OUT/controller.elf"

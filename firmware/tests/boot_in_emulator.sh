#!/usr/bin/env bash
# Boots every compiled sketch in Espressif's ESP32 emulator and checks what it prints.
# There is no sensor in the emulator, so the right answer is "sensor not found".
# Bluetooth cannot be emulated: the main firmware is checked only up to the sensor search.
# Usage: boot_in_emulator.sh <qemu-system-xtensa> <folder with one build folder per sketch>
# The builds must use FlashMode=dio, because the emulated flash chip has no QIO mode.
set -euo pipefail
QEMU=$1
BUILDS=$2

boot() {
  local name=$1 expected=$2 build image log
  build=$BUILDS/$name/$name.ino
  image=$(mktemp) log=$(mktemp)
  python3 - "$build" "$image" <<'PY'
import sys
flash = bytearray(b"\xff" * (4 << 20))
for offset, part in ((0x1000, "bootloader"), (0x8000, "partitions"), (0x10000, "")):
    data = open(sys.argv[1] + (f".{part}" if part else "") + ".bin", "rb").read()
    flash[offset:offset + len(data)] = data
open(sys.argv[2], "wb").write(flash)
PY
  timeout 20 "$QEMU" -nographic -machine esp32 -monitor none -serial "file:$log" \
    -drive "file=$image,if=mtd,format=raw" \
    -global driver=timer.esp32.timg,property=wdt_disable,value=true > /dev/null || true
  echo "=== $name"
  head -n 40 "$log"
  grep -qF "$expected" "$log" || { echo "FAIL: \"$expected\" not printed"; return 1; }
  if grep -qE "Guru Meditation|abort\(\)|Backtrace" "$log"; then echo "FAIL: crashed"; return 1; fi
}

boot 1_Blink "Плата работает"
boot 2_FindSensor "ДАТЧИК НЕ НАЙДЕН"
boot 3_SensorGraph "Датчик не найден"
boot HeadWayMouse "MPU6050 не найден"

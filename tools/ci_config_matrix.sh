#!/usr/bin/env bash
# Release check (CI-only branch): compile configuration variants and the
# 0.3 -> 0.4 upgrade path. Positive cases must build; negative cases must
# fail with the expected PB code in the compiler output.
set -uo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
WORK=${WORK:-$ROOT/.build/matrix}
FQBN=esp32:esp32:esp32s3
BASE="-DESP32S3 -DARDUINO_USB_MODE=1"
rm -rf "$WORK"; mkdir -p "$WORK"
fail=0

sketch() {  # name, body
  mkdir -p "$WORK/sk/$1"; printf '%s\n' "$2" > "$WORK/sk/$1/$1.ino"; echo "$WORK/sk/$1"
}
compile() {  # label, sketchdir, extra flags -> log file, returns compile status
  local log="$WORK/$1.log"
  arduino-cli compile --fqbn $FQBN --warnings all --library "$ROOT" \
    --build-path "$WORK/build-$1" \
    --build-property compiler.cpp.extra_flags="$BASE $3" \
    --build-property compiler.c.extra_flags="$BASE $3" "$2" > "$log" 2>&1
}
pos() {
  if compile "$1" "$2" "$3"; then
    echo "PASS  build    $1  $(grep -o 'Sketch uses [0-9]* bytes' "$WORK/$1.log")"
    grep -E "warning:" "$WORK/$1.log" | grep -E "/(src|sk)/" | grep -v "missing initializer" | sed 's/^/      W /' | head -5
  else
    echo "FAIL  build    $1"; grep -E "error|Error" "$WORK/$1.log" | head -8 | sed 's/^/      /'; fail=1
  fi
}
neg() {  # label, sketchdir, flags, expected pattern
  if compile "$1" "$2" "$3"; then
    echo "FAIL  reject   $1 (compiled, expected $4)"; fail=1
  elif grep -q -- "$4" "$WORK/$1.log"; then
    echo "PASS  reject   $1  ($4)"; grep -m1 -- "$4" "$WORK/$1.log" | cut -c1-220 | sed 's/^/      /'
  else
    echo "FAIL  reject   $1 (failed without $4)"; grep -E "error" "$WORK/$1.log" | head -5 | sed 's/^/      /'; fail=1
  fi
}

JT="$ROOT/examples/JoystickTest"
pos adc-divider     "$JT" "-DPROBOT_BATTERY_ADC_PIN=4 -DPROBOT_BATTERY_R_TOP_K=30 -DPROBOT_BATTERY_R_BOT_K=7.5"
pos ina219-default  "$JT" "-DPROBOT_BATTERY_INA=219"
pos ina226-pins     "$JT" "-DPROBOT_BATTERY_INA=226 -DPROBOT_BATTERY_INA_SDA=1 -DPROBOT_BATTERY_INA_SCL=2"
pos rsl-enable      "$JT" "-DPROBOT_RSL_PIN=10 -DPROBOT_ESTOP_ENABLE_PIN=11"
pos wifi-options    "$JT" "-DPROBOT_WIFI_AUTO_CHANNEL=1 -DPROBOT_WIFI_AP_SSID_MAC_SUFFIX=1 -DPROBOT_CAPTIVE_PORTAL=0"
pos ds-no-forcestop "$JT" "-DPROBOT_DS_TIMEOUT_FORCE_STOP=0"

MIN='#define PROBOT_WIFI_AP_SSID "Probot"
#define PROBOT_WIFI_AP_PASSWORD "Probot1234"
#define PROBOT_WIFI_AP_CHANNEL 1
#include <probot.h>'
pos minimal-sketch "$(sketch Minimal "$MIN
void autonomousLoop() {}
void autonomousStop() {}
void teleopLoop() {}
void teleopStop() {}")" ""
sketch TwoTU "$MIN
void autonomousLoop() {}
void autonomousStop() {}
void teleopLoop() {}
void teleopStop() {}" >/dev/null
# Every unit that includes probot.h needs the WiFi config (PB-E101/E102), as in 0.3.
printf '%s\nvoid helper() { probot::println("x"); }\n' "$MIN" > "$WORK/sk/TwoTU/helper.cpp"
pos two-translation-units-b "$WORK/sk/TwoTU" ""

neg adc-pin-adc2   "$JT" "-DPROBOT_BATTERY_ADC_PIN=15 -DPROBOT_BATTERY_R_TOP_K=30 -DPROBOT_BATTERY_R_BOT_K=7.5" "PB-E104"
neg adc-and-ina    "$JT" "-DPROBOT_BATTERY_ADC_PIN=4 -DPROBOT_BATTERY_R_TOP_K=30 -DPROBOT_BATTERY_R_BOT_K=7.5 -DPROBOT_BATTERY_INA=219" "PB-E105"
neg ina-bad-model  "$JT" "-DPROBOT_BATTERY_INA=220" "PB-E105"
neg ina-on-neopixel "$JT" "-DPROBOT_BATTERY_INA=226 -DPROBOT_BATTERY_INA_SDA=3 -DPROBOT_BATTERY_INA_SCL=4" "PB-E105"
neg ina-default-rsl "$JT" "-DPROBOT_BATTERY_INA=226 -DPROBOT_RSL_PIN=1" "PB-E105"
neg no-password    "$(sketch NoPass '#define PROBOT_WIFI_AP_SSID "Probot"
#define PROBOT_WIFI_AP_CHANNEL 1
#include <probot.h>
void autonomousLoop() {}
void autonomousStop() {}
void teleopLoop() {}
void teleopStop() {}')" "" "PB-E101"
neg bad-channel    "$(sketch BadCh '#define PROBOT_WIFI_AP_SSID "Probot"
#define PROBOT_WIFI_AP_PASSWORD "Probot1234"
#define PROBOT_WIFI_AP_CHANNEL 14
#include <probot.h>
void autonomousLoop() {}
void autonomousStop() {}
void teleopLoop() {}
void teleopStop() {}')" "" "PB-E102"
neg missing-stop-hook "$(sketch NoStop "$MIN
void autonomousLoop() {}
void autonomousStop() {}
void teleopLoop() {}")" "" "teleopStop"
neg user-defines-setup "$(sketch HasSetup "$MIN
void setup() {}
void autonomousLoop() {}
void autonomousStop() {}
void teleopLoop() {}
void teleopStop() {}")" "" "setup"

# Upgrade path: every 0.3.0 example must be refused with PB-E106, not build.
for ex in "$ROOT"/tools/upgrade-0.3.0/*/; do
  n=$(basename "$ex"); neg "upgrade-0.3-$n" "$ex" "" "PB-E106"
done

echo; [ $fail = 0 ] && echo "MATRIX OK" || echo "MATRIX FAILED"
exit $fail

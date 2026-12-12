#!/bin/sh
# Build PulseGuard for QNX 8.0 with the SDP 8.0 toolchain (qcc).
# Prereq (human gate, not done by this repo): free QNX Everywhere
# non-commercial license + QNX SDP 8.0 installed via QNX Software Center,
# then:  source ~/qnx800/qnxsdp-env.sh
# Usage: qnx/build-qnx.sh [aarch64|x86_64]   (default aarch64: RPi5/QEMU ARM)
set -eu
cd "$(dirname "$0")/.."
ARCH="${1:-aarch64}"
case "$ARCH" in
  aarch64) VARIANT=gcc_ntoaarch64le ;;
  x86_64)  VARIANT=gcc_ntox86_64 ;;
  *) echo "usage: $0 [aarch64|x86_64]" >&2; exit 2 ;;
esac
command -v qcc >/dev/null 2>&1 || {
  echo "ERROR: qcc not found. Install QNX SDP 8.0 (QNX Everywhere) and" >&2
  echo "source qnxsdp-env.sh first. See docs/QNX_BUILD.md" >&2; exit 1; }
[ -n "${QNX_TARGET:-}" ] || {
  echo "ERROR: QNX_TARGET unset; source qnxsdp-env.sh first." >&2; exit 1; }
mkdir -p build-qnx
for app in server client; do
  echo "qcc -V$VARIANT src/qnx_$app.c -> build-qnx/pulseguard-$app"
  qcc -V"$VARIANT" -O2 -std=c11 -Wall -Wextra -Iinclude \
      src/pulseguard.c "src/qnx_$app.c" -o "build-qnx/pulseguard-$app"
done
echo "qcc -V$VARIANT src/main.c -> build-qnx/pulseguard (simulator)"
qcc -V"$VARIANT" -O2 -std=c11 -Wall -Wextra -Iinclude \
    src/pulseguard.c src/main.c -o build-qnx/pulseguard
echo "OK. Copy build-qnx/* to the QNX 8.0 target/QEMU image, then:"
echo "  ./pulseguard-server &"
echo "  ./pulseguard-client motor-encoder 1000 0 --drop-after 300"
echo "  ./pulseguard-client imu 5000 0 & ./pulseguard-client vitals-monitor 10000 0"

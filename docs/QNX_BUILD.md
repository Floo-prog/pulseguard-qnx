# Building PulseGuard on QNX 8.0

Target: **QNX OS 8.0** via QNX Everywhere (free, non-commercial),
toolchain **QNX SDP 8.0 `qcc`**, target **aarch64le** (Raspberry Pi 5 /
QEMU ARM) or **x86_64** (QEMU). No target hardware is required.

## 1. Get SDP 8.0 (account + license gate — human step)

1. Create a free myQNX account.
2. Request the free non-commercial QNX SDP 8.0 license through
   QNX Everywhere and accept/deploy it in the myQNX License Manager.
   (This is acceptance of QNX's non-commercial license terms.)
3. Install QNX Software Center, then install QNX SDP 8.0
   (`com.qnx.qnx800`) and, for Raspberry Pi, the Quick Start Target
   Image package for your board.
4. Source the environment in every build shell:
   `source ~/qnx800/qnxsdp-env.sh` (path depends on install location;
   this sets `QNX_HOST` and `QNX_TARGET`).

## 2. Cross-build

```sh
qnx/build-qnx.sh aarch64     # Raspberry Pi 5 / QEMU ARM
qnx/build-qnx.sh x86_64      # QEMU x86_64
```

Equivalent raw commands:

```sh
qcc -Vgcc_ntoaarch64le -O2 -std=c11 -Wall -Wextra -Iinclude \
    src/pulseguard.c src/qnx_server.c -o pulseguard-server
qcc -Vgcc_ntoaarch64le -O2 -std=c11 -Wall -Wextra -Iinclude \
    src/pulseguard.c src/qnx_client.c -o pulseguard-client
qcc -Vgcc_ntoaarch64le -O2 -std=c11 -Wall -Wextra -Iinclude \
    src/pulseguard.c src/main.c       -o pulseguard
```

Or CMake: `cmake -S . -B build-qnx-cmake -DCMAKE_TOOLCHAIN_FILE=cmake/qnx-aarch64.cmake && cmake --build build-qnx-cmake`

## 3. Run on target / QEMU

Copy `build-qnx/pulseguard-server`, `pulseguard-client`, `pulseguard`
to the target (scp / shared folder / image), then:

```sh
./pulseguard-server &
./pulseguard-client imu 5000 0 &
./pulseguard-client vitals-monitor 10000 0 &
./pulseguard-client motor-encoder 1000 0 --drop-after 300
```

Expected: clients report `state=OK`; ~6 ms after the encoder client
goes silent the server prints `SYSTEM SAFE_STOP`, demonstrating
WARN → CRITICAL → SAFE_STOP escalation on QNX native message passing.
`./pulseguard --scenario mixed` also runs on target (POSIX simulator).

## 4. Troubleshooting

- `qcc: command not found` / `QNX_TARGET unset` — source
  `qnxsdp-env.sh` in this shell.
- `name_open(pulseguard)` fails — start `pulseguard-server` first;
  check it printed `name 'pulseguard' registered`.
- `SCHED_FIFO unavailable` — run as root on the target, or accept
  default scheduling for the demo (message/pulse ordering still holds).

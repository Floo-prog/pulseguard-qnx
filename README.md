# PulseGuard — a real-time deadline watchdog for QNX 8.0

**Category: Robotics & Medical** (also eligible in spirit for the
*Best use of QNX-specific Technologies* bonus).

Robots and medical devices rarely fail because code is slow on average.
They fail because one task — an encoder reader, an IMU sampler, a
vitals monitor — silently stops meeting its period, and nothing notices
until the system acts on stale data. PulseGuard is the thing that
notices, on the only kind of OS where "notices in time" is a guarantee
rather than a hope: QNX 8.0.

Producers send synchronous heartbeats to a single watchdog server.
Every channel has a period and a deadline. Misses escalate
`OK → WARN → CRITICAL → SAFE_STOP`; recovery is deliberately slower
than escalation (hysteresis), and `SAFE_STOP` is latched — it needs
4× the good beats to clear, modelling an operator-supervised restart
instead of silent flapping. The watchdog records per-channel beats,
late/missed counts, jitter mean/max/p95 (log histogram), and state
transitions, and emits JSON/CSV evidence a host tool can gate on.

## Why QNX, specifically

| QNX mechanism | Where | Why it matters |
|---|---|---|
| `name_attach("pulseguard")` global name | `src/qnx_server.c` | Producers find the watchdog by name, no config files, no ports |
| Native message passing `MsgReceive`/`MsgReply`, `MsgSend` | `src/qnx_server.c`, `src/qnx_client.c` | Synchronous heartbeat = built-in back-pressure; the producer blocks until its beat is judged |
| `SIGEV_PULSE` timer on the same channel | `src/qnx_server.c` | Deadline ticks and heartbeats arrive in one priority-ordered stream — a beat and a tick can never race, no locks, no polling thread |
| `SCHED_FIFO` + `ClockPeriod()` | `src/qnx_server.c` | Standard QNX real-time idioms for a 1 ms tick |
| `clock_nanosleep(TIMER_ABSTIME)` | `src/qnx_client.c` | Producer jitter does not accumulate |
| Microkernel process isolation | architecture | A crashed producer cannot corrupt the watchdog; its silence *is* the signal |

The deadline logic itself (`src/pulseguard.c`, ~200 lines, no
allocation, no OS calls) is portable C11 shared byte-for-byte between
the QNX server and the Linux simulator/tests — so the behaviour judges
see in the simulator is the behaviour that runs on target.

## Quick start (Linux host, no QNX needed)

```sh
make test     # 27 unit checks + QNX-source syntax check + analyzer tests
make demo     # mixed fault injection: dropout + jitter + healthy channel
./build/pulseguard --scenario dropout --beats 120
python3 tools/analyze.py build/report.json   # deadline-margin verdict, CI gate
```

Demo result (deterministic, virtual time): the motor encoder drops
8 beats, escalates `WARN` at 41 ms → `CRITICAL` 43 ms → `SAFE_STOP`
46 ms, then recovers through hysteresis to `OK` at 66 ms while the
jittery IMU and healthy vitals channels are tracked independently.
See `docs/sample-report.json` / `docs/sample-dropout.txt`.

Scenarios: `normal | jitter | dropout | stuck | burst | mixed`.

## Build & run on QNX 8.0 (target: QEMU or Raspberry Pi 5)

Requires the free QNX Everywhere non-commercial license and QNX SDP
8.0 (see `docs/QNX_BUILD.md` for the exact steps). Then:

```sh
source ~/qnx800/qnxsdp-env.sh
qnx/build-qnx.sh aarch64        # or: x86_64 for QEMU x86_64
# copy build-qnx/* to the target, then on target:
./pulseguard-server &
./pulseguard-client motor-encoder 1000 0 --drop-after 300   # fault injection
./pulseguard-client imu 5000 0 &
./pulseguard-client vitals-monitor 10000 0
```

Watch the server escalate to `SAFE_STOP` when the encoder client goes
silent. CMake alternative:
`cmake -S . -B build-qnx-cmake -DCMAKE_TOOLCHAIN_FILE=cmake/qnx-aarch64.cmake`

**Honest status:** developed and fully tested on Linux; the QNX
sources are syntax-checked in CI against stub headers (`make
qnx-syntax`). The `qcc` cross-build and on-target run require the SDP
8.0 license/install step documented in `docs/QNX_BUILD.md` — that is
the first thing to do with a myQNX account, and the demo video should
be recorded from that run.

## Layout

```
include/pulseguard.h   core API + wire message (CRC32-sealed)
src/pulseguard.c       deadline/escalation/jitter core, fault scenarios
src/main.c             deterministic simulator + JSON/CSV evidence
src/qnx_server.c       QNX 8.0 watchdog (name_attach, pulses, FIFO)
src/qnx_client.c       QNX 8.0 producer (name_open, MsgSend, abstime)
tools/analyze.py       host analyzer / CI gate (stdlib Python)
tests/                 C unit tests, analyzer tests, QNX stub headers
qnx/build-qnx.sh       qcc build for aarch64 / x86_64
cmake/qnx-aarch64.cmake  CMake toolchain for SDP 8.0
docs/                  architecture, QNX build, demo script, codelab
```

## Safety note

PulseGuard exposes the `SAFE_STOP` *decision*; actuation (brake,
alarm, interlock) stays with the integrator, who owns the hazard
analysis. It is a watchdog and evidence recorder, not a certified
safety component.

## License

MIT — see `LICENSE`.

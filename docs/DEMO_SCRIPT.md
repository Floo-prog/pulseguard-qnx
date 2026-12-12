# Demo video script (< 3 minutes, public YouTube)

Record after the QNX SDP 8.0 build (docs/QNX_BUILD.md). No third-party
trademarks/music. Show the project functioning on its target (QEMU or
Raspberry Pi 5 running QNX 8.0) — required by the rules.

- **0:00–0:20 Problem.** "A robot doesn't fail when code is slow on
  average. It fails when the encoder task silently stops meeting its
  1 ms period. PulseGuard is a deadline watchdog on QNX 8.0 that
  notices — in time, guaranteed."
- **0:20–0:50 QNX target.** Show QNX 8.0 booted (QEMU/RPi5), start
  `pulseguard-server` (name registered, 1 ms pulse tick), start the
  three clients; all report `state=OK`.
- **0:50–1:40 Fault injection.** Encoder client `--drop-after 300`
  goes silent. Server escalates WARN → CRITICAL → SAFE_STOP on
  camera. Narrate: native message passing, pulse tick on the same
  channel, no polling, no locks.
- **1:40–2:20 Evidence.** Run `./pulseguard --scenario mixed` and
  `python3 tools/analyze.py build/report.json`; show JSON/CSV,
  jitter p95 vs deadline margin, CI gate.
- **2:20–2:50 Close.** Architecture diagram (docs/ARCHITECTURE.md),
  portable core + QNX shell, MIT repo link. "PulseGuard exposes the
  SAFE_STOP decision; the integrator owns actuation."

Fallback if SDP install slips: record the Linux simulator demo
(`make demo`) and state on camera that the QNX build is
`qnx/build-qnx.sh` — but the rules ask for footage on the device it
was built for, so the QNX-target recording is strongly preferred.

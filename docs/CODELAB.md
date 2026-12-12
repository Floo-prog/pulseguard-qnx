# Codelab: a deadline watchdog with QNX native message passing

*(Draft for the Best Codelab / Tutorial bonus prize. To enter, publish
this at a public URL — e.g. GitHub Pages / repo docs — during the
submission period and paste the URL in the Devpost form field.)*

## What you'll build

A watchdog server on QNX 8.0 that producers heartbeat to by global
name, with a 1 ms pulse timer checking deadlines on the same channel.
Time: ~45 minutes. You need QNX SDP 8.0 (free via QNX Everywhere) and
QEMU or a Raspberry Pi 5.

## Step 1 — Register a global name

`name_attach(NULL, "pulseguard", 0)` publishes your server in the QNX
pathname space. Clients `name_open("pulseguard", 0)` — no ports, no
config. (`src/qnx_server.c`, `src/qnx_client.c`)

## Step 2 — Receive messages and pulses on one channel

Create a `SIGEV_PULSE` timer bound to your channel with
`ConnectAttach` + `timer_create`. In the `MsgReceive` loop,
`rcvid == 0` means a pulse (your deadline tick) and `rcvid > 0` means
a client message (a heartbeat you must `MsgReply` to). One thread, no
locks, deterministic ordering — this is the QNX idiom.

## Step 3 — Judge each beat

Track per-channel period/deadline. A beat arriving after
`period + deadline` is late; whole skipped periods are misses.
Escalate OK → WARN → CRITICAL → SAFE_STOP, and make recovery slower
than escalation. (`src/pulseguard.c`, unit-tested on the host)

## Step 4 — Produce heartbeats without drift

Clients sleep with `clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME)`
against an accumulating absolute deadline, then `MsgSend` a
CRC32-sealed message and read the watchdog's verdict in the reply.

## Step 5 — Break it on purpose

`./pulseguard-client motor-encoder 1000 0 --drop-after 300` goes
silent; watch the server escalate to SAFE_STOP. Then run the host
simulator (`make demo`) and analyzer (`tools/analyze.py`) to see the
same logic produce JSON evidence and a deadline-margin verdict.

## Takeaways

Native message passing gives you rendezvous, back-pressure and
priority-ordered delivery; pulses give you timers without threads.
Together they make small, auditable real-time supervisors — exactly
what safety-adjacent QNX systems need.

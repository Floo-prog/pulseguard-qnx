# PulseGuard architecture

```
 producer tasks (separate processes, microkernel-isolated)
  motor-encoder 1ms   imu 5ms   vitals-monitor 10ms
        \               |              /
         \  MsgSend (synchronous, CRC32-sealed pg_msg_t)
          v             v             v
   +--------------------------------------------------+
   | pulseguard-server (SCHED_FIFO, single thread)    |
   |  name_attach("pulseguard") -> channel            |
   |  MsgReceive loop:                                |
   |    rcvid>0  heartbeat -> pg_beat() -> MsgReply   |
   |    rcvid==0 SIGEV_PULSE 1ms tick -> pg_tick()    |
   |  core: src/pulseguard.c (portable, no alloc)     |
   |  states OK/WARN/CRITICAL/SAFE_STOP per channel   |
   +--------------------------------------------------+
          |  system state = worst channel; SAFE_STOP
          |  latched, recovery hysteresis 4x
          v
   integrator actuation (brake/alarm/interlock) + JSON/CSV evidence
          |
   host: tools/analyze.py -> deadline margin + CI gate
```

## Design decisions

- **One channel, one thread, no locks.** QNX delivers messages and
  pulses to the same channel in priority order, so heartbeat-vs-tick
  ordering is deterministic by construction.
- **Synchronous heartbeats.** `MsgSend` blocks the producer until the
  watchdog replies with its verdict — back-pressure and an immediate
  health signal for the producer, for free.
- **Silence is the signal.** A crashed/hung producer sends nothing;
  the 1 ms pulse tick charges one miss per elapsed period and
  escalates. Skipped periods inside a late gap are charged exactly
  once (tick/beat double-charge is unit-tested).
- **Escalate fast, recover slow.** `SAFE_STOP` needs 4× the good
  beats to step down. Safety systems must not flap.
- **Portable core, QNX shell.** All deadline logic is OS-free C11;
  only `src/qnx_server.c` / `src/qnx_client.c` touch QNX APIs. The
  Linux simulator therefore tests the exact target logic, with
  deterministic fault injection (jitter/dropout/stuck/burst).
- **Evidence, not just alarms.** Jitter mean/max/p95, miss counts and
  transitions are exported as JSON/CSV; `tools/analyze.py` turns a
  report into a deadline-margin verdict that can gate CI/bring-up.

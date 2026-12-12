/* PulseGuard - real-time deadline watchdog for QNX 8.0 robotics/medical edge.
 * SPDX-License-Identifier: MIT
 * Portable C11 core: identical logic on QNX 8.0 (native message passing,
 * see src/qnx_server.c) and Linux/POSIX (simulation + tests + host tooling).
 */
#ifndef PULSEGUARD_H
#define PULSEGUARD_H
#include <stdint.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif

#define PG_MAX_CHANNELS 64
#define PG_NAME_LEN 32
#define PG_HIST_BUCKETS 16 /* jitter histogram, log2 microseconds */

typedef enum { PG_OK=0, PG_WARN=1, PG_CRITICAL=2, PG_SAFE_STOP=3 } pg_state_t;

typedef struct {
    char     name[PG_NAME_LEN];
    uint32_t period_us;     /* expected heartbeat period */
    uint32_t deadline_us;   /* max allowed lateness beyond period */
    uint32_t warn_after;    /* consecutive misses -> WARN */
    uint32_t crit_after;    /* consecutive misses -> CRITICAL */
    uint32_t stop_after;    /* consecutive misses -> SAFE_STOP (latched) */
    uint32_t recover_after; /* consecutive on-time beats to step down */
} pg_channel_cfg_t;

typedef struct {
    pg_channel_cfg_t cfg;
    pg_state_t state;
    int        seen;
    uint64_t   last_us, beats, on_time, late, missed;
    uint32_t   consec_miss, consec_good;
    int64_t    jitter_sum_us;      /* signed: early (-) / late (+) vs period */
    uint32_t   jitter_max_us;      /* max |jitter| */
    uint64_t   hist[PG_HIST_BUCKETS];
    uint64_t   state_since_us;
    uint32_t   transitions;
    uint64_t   tick_charged; /* misses already charged by pg_tick this gap */
} pg_channel_t;

typedef struct {
    pg_channel_t ch[PG_MAX_CHANNELS];
    size_t n;
    pg_state_t system_state; /* worst channel state */
    uint64_t started_us;
} pg_monitor_t;

/* Wire message: QNX MsgSend payload (src/qnx_client.c) and Linux datagram. */
#define PG_MSG_HEARTBEAT 0x5047u /* 'PG' */
typedef struct {
    uint16_t type;          /* PG_MSG_HEARTBEAT */
    uint16_t version;       /* 1 */
    char     channel[PG_NAME_LEN];
    uint64_t seq;
    uint64_t sender_us;     /* sender monotonic timestamp */
    uint32_t value;         /* application payload (e.g. encoder count) */
    uint32_t crc32;         /* crc32 of all preceding bytes, crc field zeroed */
} pg_msg_t;

typedef struct {
    uint16_t type; uint16_t state; /* pg_state_t of channel after beat */
    uint64_t beats; uint64_t missed; uint32_t jitter_max_us;
} pg_reply_t;

void     pg_init(pg_monitor_t *m, uint64_t now_us);
int      pg_add(pg_monitor_t *m, const pg_channel_cfg_t *cfg); /* idx or -1 */
pg_channel_t *pg_find(pg_monitor_t *m, const char *name);
/* Record a heartbeat at now_us. Returns channel state, or -1 unknown. */
int      pg_beat(pg_monitor_t *m, const char *name, uint64_t now_us);
/* Advance time: count elapsed periods with no beat as misses. Call on a
 * periodic tick (QNX: SIGEV_PULSE timer; Linux: timer thread). */
void     pg_tick(pg_monitor_t *m, uint64_t now_us);
/* Producer deregistered/finished: stop charging misses, keep stats. */
void     pg_retire(pg_monitor_t *m, const char *name);
const char *pg_state_name(pg_state_t s);
uint32_t pg_crc32(const void *data, size_t len);
int      pg_msg_valid(const pg_msg_t *msg); /* type/version/crc/name */
void     pg_msg_seal(pg_msg_t *msg);
double   pg_jitter_mean_us(const pg_channel_t *c);
uint32_t pg_jitter_p95_us(const pg_channel_t *c); /* histogram estimate */
/* Deterministic synthetic sensor used by simulator + demo + tests. */
typedef enum { PG_SC_NORMAL=0, PG_SC_JITTER, PG_SC_DROPOUT, PG_SC_STUCK, PG_SC_BURST } pg_scenario_t;
/* Next inter-arrival interval (us) for beat `seq` under scenario; 0 = drop. */
uint32_t pg_scenario_interval(pg_scenario_t sc, uint32_t period_us, uint64_t seq, uint32_t *rng);
#ifdef __cplusplus
}
#endif
#endif

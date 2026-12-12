/* PulseGuard core. SPDX-License-Identifier: MIT. No allocation, no OS calls:
 * the same object code logic runs in the QNX resource-manager-style server
 * and in the Linux simulator/tests, so deadline behaviour is testable on
 * the host before it is trusted on the target. */
#include "pulseguard.h"
#include <string.h>

const char *pg_state_name(pg_state_t s){
    switch(s){case PG_OK:return "OK";case PG_WARN:return "WARN";
    case PG_CRITICAL:return "CRITICAL";default:return "SAFE_STOP";}
}
void pg_init(pg_monitor_t *m,uint64_t now){memset(m,0,sizeof *m);m->started_us=now;}
int pg_add(pg_monitor_t *m,const pg_channel_cfg_t *cfg){
    if(!m||!cfg||!cfg->name[0]||cfg->period_us==0||m->n>=PG_MAX_CHANNELS)return -1;
    if(pg_find(m,cfg->name))return -1;
    pg_channel_t *c=&m->ch[m->n]; memset(c,0,sizeof *c); c->cfg=*cfg;
    c->cfg.name[PG_NAME_LEN-1]=0;
    if(!c->cfg.warn_after)c->cfg.warn_after=1;
    if(c->cfg.crit_after<c->cfg.warn_after)c->cfg.crit_after=c->cfg.warn_after+1;
    if(c->cfg.stop_after<c->cfg.crit_after)c->cfg.stop_after=c->cfg.crit_after+1;
    if(!c->cfg.recover_after)c->cfg.recover_after=3;
    return (int)m->n++;
}
pg_channel_t *pg_find(pg_monitor_t *m,const char *name){
    if(!m||!name)return NULL;
    for(size_t i=0;i<m->n;i++) if(!strcmp(m->ch[i].cfg.name,name))return &m->ch[i];
    return NULL;
}
static void set_state(pg_monitor_t *m,pg_channel_t *c,pg_state_t s,uint64_t now){
    if(c->state!=s){c->state=s;c->state_since_us=now;c->transitions++;}
    pg_state_t worst=PG_OK;
    for(size_t i=0;i<m->n;i++) if(m->ch[i].state>worst)worst=m->ch[i].state;
    m->system_state=worst;
}
static void escalate(pg_monitor_t *m,pg_channel_t *c,uint64_t now){
    pg_state_t s=PG_OK;
    if(c->consec_miss>=c->cfg.stop_after)s=PG_SAFE_STOP;
    else if(c->consec_miss>=c->cfg.crit_after)s=PG_CRITICAL;
    else if(c->consec_miss>=c->cfg.warn_after)s=PG_WARN;
    if(s>c->state)set_state(m,c,s,now); /* escalation is immediate */
}
static void note_miss(pg_monitor_t *m,pg_channel_t *c,uint64_t now){
    c->missed++; c->consec_miss++; c->consec_good=0; escalate(m,c,now);
}
int pg_beat(pg_monitor_t *m,const char *name,uint64_t now){
    pg_channel_t *c=pg_find(m,name); if(!c)return -1;
    c->beats++;
    if(!c->seen){c->seen=1;c->last_us=now;c->on_time++;return c->state;}
    uint64_t gap=now>c->last_us?now-c->last_us:0;
    int64_t jitter=(int64_t)gap-(int64_t)c->cfg.period_us;
    c->jitter_sum_us+=jitter;
    uint32_t aj=(uint32_t)(jitter<0?-jitter:jitter);
    if(aj>c->jitter_max_us)c->jitter_max_us=aj;
    int b=0; while(b<PG_HIST_BUCKETS-1 && (aj>>b)>1)b++; c->hist[b]++;
    /* Whole periods skipped inside the gap are misses, even if the beat
     * that finally arrives is counted. This catches a stalled task that
     * later resumes as if nothing happened. */
    uint64_t skipped=gap/c->cfg.period_us;
    uint64_t charge=(skipped>1?skipped-1:0);
    if(charge>c->tick_charged) for(uint64_t i=c->tick_charged;i<charge;i++) note_miss(m,c,now);
    uint64_t charged_this_gap=c->tick_charged; c->tick_charged=0;
    int late = gap > (uint64_t)c->cfg.period_us + c->cfg.deadline_us;
    if(late && skipped<=1 && charged_this_gap==0) note_miss(m,c,now);
    if(late){c->late++;}
    else{
        c->on_time++; c->consec_good++;
        if(c->consec_miss && skipped<=1)c->consec_miss=0;
        /* Recovery is deliberately slower than escalation (hysteresis),
         * and SAFE_STOP is latched: it needs recover_after*4 good beats,
         * modelling an operator-supervised restart, not silent flapping. */
        if(c->state>PG_OK){
            uint32_t need=c->cfg.recover_after*(c->state==PG_SAFE_STOP?4u:1u);
            if(c->consec_good>=need){
                c->consec_good=0; c->consec_miss=0;
                set_state(m,c,(pg_state_t)(c->state-1),now);
            }
        }
    }
    c->last_us=now;
    return c->state;
}
void pg_tick(pg_monitor_t *m,uint64_t now){
    for(size_t i=0;i<m->n;i++){
        pg_channel_t *c=&m->ch[i]; if(!c->seen)continue;
        uint64_t due=c->last_us+c->cfg.period_us+c->cfg.deadline_us;
        /* One miss per elapsed period, anchored to last beat so a long
         * stall escalates through WARN->CRITICAL->SAFE_STOP in one tick
         * exactly as it would tick-by-tick. last_us is NOT advanced:
         * pg_beat() accounts skipped periods from the real gap, and the
         * consec_miss guard below prevents double counting by only
         * adding misses beyond those already recorded for this gap. */
        if(now<=due)continue;
        uint64_t elapsed=(now-c->last_us)/c->cfg.period_us;
        /* misses already charged for this gap == consec_miss contribution
         * is ambiguous after recovery, so charge by deadline crossings:
         * expected misses = elapsed (periods fully past deadline). */
        uint64_t want=elapsed;
        if(want>c->tick_charged){
            uint64_t add=want-c->tick_charged;
            for(uint64_t k=0;k<add;k++)note_miss(m,c,now);
            c->tick_charged=want;
        }
    }
}
void pg_retire(pg_monitor_t *m,const char *name){
    pg_channel_t *c=pg_find(m,name); if(c){c->seen=0;c->tick_charged=0;}
}
uint32_t pg_crc32(const void *data,size_t len){
    const uint8_t *p=data; uint32_t crc=0xFFFFFFFFu;
    for(size_t i=0;i<len;i++){crc^=p[i];
        for(int k=0;k<8;k++)crc=(crc>>1)^(0xEDB88320u&(uint32_t)-(int32_t)(crc&1));}
    return ~crc;
}
void pg_msg_seal(pg_msg_t *msg){msg->type=PG_MSG_HEARTBEAT;msg->version=1;
    msg->channel[PG_NAME_LEN-1]=0;msg->crc32=0;
    msg->crc32=pg_crc32(msg,sizeof *msg);}
int pg_msg_valid(const pg_msg_t *msg){
    if(!msg||msg->type!=PG_MSG_HEARTBEAT||msg->version!=1||!msg->channel[0])return 0;
    pg_msg_t tmp=*msg; uint32_t want=tmp.crc32; tmp.crc32=0;
    return pg_crc32(&tmp,sizeof tmp)==want;
}
double pg_jitter_mean_us(const pg_channel_t *c){
    uint64_t n=c->beats>0?c->beats-1:0;
    return n?(double)c->jitter_sum_us/(double)n:0.0;
}
uint32_t pg_jitter_p95_us(const pg_channel_t *c){
    uint64_t total=0; for(int i=0;i<PG_HIST_BUCKETS;i++)total+=c->hist[i];
    if(!total)return 0;
    uint64_t need=(total*95+99)/100, acc=0;
    for(int i=0;i<PG_HIST_BUCKETS;i++){acc+=c->hist[i];
        if(acc>=need)return (uint32_t)2u<<i;}
    return (uint32_t)2u<<(PG_HIST_BUCKETS-1);
}
static uint32_t rnd(uint32_t *s){*s^=*s<<13;*s^=*s>>17;*s^=*s<<5;return *s;}
uint32_t pg_scenario_interval(pg_scenario_t sc,uint32_t period,uint64_t seq,uint32_t *rng){
    uint32_t r=rnd(rng);
    switch(sc){
    case PG_SC_NORMAL: return period + (r%(period/50+1)) - period/100;
    case PG_SC_JITTER: return period/2 + (r%period);            /* +-50% */
    case PG_SC_DROPOUT: /* healthy, then silent 8 periods, then resumes */
        if(seq>=40&&seq<48)return 0;
        return period + (r%(period/50+1)) - period/100;
    case PG_SC_STUCK: /* sensor repeats fast, then freezes entirely */
        if(seq>=30)return 0;
        return period/4;
    case PG_SC_BURST: /* queued beats flush in a burst every 10 periods */
        return (seq%10==9)?period*10:period/20;
    default: return period;
    }
}

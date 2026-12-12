/* PulseGuard QNX 8.0 server. SPDX-License-Identifier: MIT
 *
 * This is the QNX-native heart of the project and the evidence for the
 * "Best use of QNX-specific Technologies" bonus: a single-threaded,
 * priority-scheduled server process that
 *   - registers the global name "pulseguard" with name_attach()
 *     (QNX name server / pathname space, sys/dispatch.h),
 *   - receives producer heartbeats as synchronous native messages
 *     (MsgReceive/MsgReply, sys/neutrino.h) so a producer blocks until
 *     the watchdog has judged its beat -- back-pressure by design,
 *   - receives a 1 ms SIGEV_PULSE timer pulse on the same channel, so
 *     deadline expiry is handled in the same priority-ordered stream
 *     as heartbeats, with no polling thread and no lock anywhere,
 *   - runs SCHED_FIFO and asks for a finer clock period via
 *     ClockPeriod(), the standard QNX real-time idioms.
 * Because the microkernel delivers messages and pulses to one channel,
 * ordering is deterministic: a beat and a deadline tick can never race.
 *
 * Build (QNX SDP 8.0, after sourcing qnxsdp-env.sh):
 *   qcc -Vgcc_ntoaarch64le -O2 -Wall -Iinclude \
 *       src/pulseguard.c src/qnx_server.c -o pulseguard-server
 *   qcc -Vgcc_ntox86_64    -O2 -Wall -Iinclude \
 *       src/pulseguard.c src/qnx_server.c -o pulseguard-server-x86_64
 * Run on target/QEMU:  ./pulseguard-server &
 *                      ./pulseguard-client motor-encoder 1000 200
 */
#if defined(__QNXNTO__)
#define _POSIX_C_SOURCE 200809L
#include "pulseguard.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <time.h>
#include <sched.h>
#include <signal.h>
#include <sys/neutrino.h>
#include <sys/dispatch.h>

#define PG_TICK_CODE (_PULSE_CODE_MINAVAIL + 1)
#define PG_TICK_NS   1000000L /* 1 ms deadline tick */

static uint64_t now_us(void){
    struct timespec ts; clock_gettime(CLOCK_MONOTONIC,&ts);
    return (uint64_t)ts.tv_sec*1000000u+(uint64_t)ts.tv_nsec/1000u;
}
static void add_default_channels(pg_monitor_t *m){
    static const struct{const char*n;uint32_t p,d;} def[]={
        {"motor-encoder",1000,200},{"imu",5000,1000},{"vitals-monitor",10000,2000}};
    for(size_t i=0;i<sizeof def/sizeof def[0];i++){
        pg_channel_cfg_t cfg={0};
        snprintf(cfg.name,sizeof cfg.name,"%s",def[i].n);
        cfg.period_us=def[i].p; cfg.deadline_us=def[i].d;
        cfg.warn_after=1; cfg.crit_after=3; cfg.stop_after=6; cfg.recover_after=3;
        pg_add(m,&cfg);
    }
}
int main(void){
    /* Real-time scheduling: FIFO at a priority above application tasks.
     * Failure is non-fatal (unprivileged QEMU run) but reported. */
    struct sched_param sp={0}; sp.sched_priority=20;
    if(sched_setscheduler(0,SCHED_FIFO,&sp)!=0)
        fprintf(stderr,"pulseguard: SCHED_FIFO unavailable (%s), continuing\n",
                strerror(errno));
    struct timespec tick={0,PG_TICK_NS};
    if(ClockPeriod(CLOCK_REALTIME,&tick,NULL,0)!=0)
        fprintf(stderr,"pulseguard: ClockPeriod failed (%s)\n",strerror(errno));

    name_attach_t *attach=name_attach(NULL,"pulseguard",0);
    if(!attach){perror("name_attach(pulseguard)");return 1;}

    /* Periodic pulse timer bound to our own channel: deadline checks
     * arrive as pulses (rcvid==0), heartbeats as messages (rcvid>0). */
    int coid=ConnectAttach(0,0,attach->chid,_NTO_SIDE_CHANNEL,0);
    if(coid==-1){perror("ConnectAttach");return 1;}
    struct sigevent ev; SIGEV_PULSE_INIT(&ev,coid,20,PG_TICK_CODE,0);
    timer_t timer;
    if(timer_create(CLOCK_REALTIME,&ev,&timer)!=0){perror("timer_create");return 1;}
    struct itimerspec its={{0,PG_TICK_NS},{0,PG_TICK_NS}};
    if(timer_settime(timer,0,&its,NULL)!=0){perror("timer_settime");return 1;}

    pg_monitor_t mon; pg_init(&mon,now_us()); add_default_channels(&mon);
    printf("pulseguard-server: name 'pulseguard' registered, 1ms pulse tick, "
           "%zu channels\n",(size_t)mon.n); fflush(stdout);
    pg_state_t prev=PG_OK;
    for(;;){
        union{struct _pulse pulse; pg_msg_t msg;} buf;
        int rcvid=MsgReceive(attach->chid,&buf,sizeof buf,NULL);
        if(rcvid==-1){if(errno==EINTR)continue;perror("MsgReceive");break;}
        uint64_t now=now_us();
        if(rcvid==0){ /* pulse: deadline tick */
            if(buf.pulse.code==PG_TICK_CODE) pg_tick(&mon,now);
        }else{
            pg_reply_t rep={0}; rep.type=PG_MSG_HEARTBEAT;
            if(pg_msg_valid(&buf.msg)){
                int st=pg_beat(&mon,buf.msg.channel,now);
                pg_channel_t *c=pg_find(&mon,buf.msg.channel);
                rep.state=(uint16_t)(st<0?PG_SAFE_STOP:st);
                if(c){rep.beats=c->beats;rep.missed=c->missed;
                      rep.jitter_max_us=c->jitter_max_us;}
            }else rep.state=PG_SAFE_STOP; /* malformed beat = untrusted */
            MsgReply(rcvid,0,&rep,sizeof rep);
        }
        if(mon.system_state!=prev){
            printf("[%llu us] SYSTEM %s (encoder=%s imu=%s vitals=%s)\n",
                   (unsigned long long)now,pg_state_name(mon.system_state),
                   pg_state_name(mon.ch[0].state),pg_state_name(mon.ch[1].state),
                   pg_state_name(mon.ch[2].state)); fflush(stdout);
            prev=mon.system_state;
            /* SAFE_STOP is where a product build would drive the robot /
             * medical device to its safe state (brake, alarm, interlock).
             * PulseGuard exposes the decision; actuation stays with the
             * integrator, who owns the hazard analysis. */
        }
    }
    name_detach(attach,0);
    return 0;
}
#else
#include <stdio.h>
int main(void){printf("pulseguard-server requires QNX 8.0 (__QNXNTO__); "
    "on Linux run the simulator: ./pulseguard --scenario mixed\n");return 0;}
#endif

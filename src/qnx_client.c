/* PulseGuard QNX 8.0 producer client. SPDX-License-Identifier: MIT
 * A stand-in for a real producer task (encoder ISR task, IMU reader,
 * vitals sampler): opens the watchdog by global name and sends a
 * synchronous heartbeat every period with absolute-time sleeps
 * (clock_nanosleep TIMER_ABSTIME) so jitter does not accumulate.
 * The reply carries the watchdog's verdict for that beat.
 *   ./pulseguard-client <channel> <period_us> [beats] [--drop-after N]
 * Build: qcc -Vgcc_ntoaarch64le -O2 -Wall -Iinclude \
 *          src/pulseguard.c src/qnx_client.c -o pulseguard-client
 */
#if defined(__QNXNTO__)
#define _POSIX_C_SOURCE 200809L
#include "pulseguard.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/dispatch.h>
#include <sys/neutrino.h>

static uint64_t now_us(void){struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC,&ts);
    return (uint64_t)ts.tv_sec*1000000u+(uint64_t)ts.tv_nsec/1000u;}
int main(int argc,char **argv){
    if(argc<3){fprintf(stderr,"usage: %s <channel> <period_us> [beats] [--drop-after N]\n",argv[0]);return 2;}
    const char *channel=argv[1]; long period=strtol(argv[2],NULL,10);
    long beats=argc>3?strtol(argv[3],NULL,10):0; long drop_after=-1;
    for(int i=3;i+1<argc;i++) if(!strcmp(argv[i],"--drop-after"))drop_after=strtol(argv[i+1],NULL,10);
    if(period<100||period>1000000){fprintf(stderr,"period_us 100..1000000\n");return 2;}
    int coid=name_open("pulseguard",0);
    if(coid==-1){perror("name_open(pulseguard) - is pulseguard-server running?");return 1;}
    struct timespec next; clock_gettime(CLOCK_MONOTONIC,&next);
    for(uint64_t seq=0;!beats||seq<(uint64_t)beats;seq++){
        if(drop_after>=0&&(long)seq>=drop_after){
            /* Fault injection for the demo: go silent and let the
             * watchdog escalate WARN -> CRITICAL -> SAFE_STOP. */
            printf("%s: going silent at seq %llu (fault injection)\n",
                   channel,(unsigned long long)seq);
            struct timespec pause={2,0}; nanosleep(&pause,NULL); break;
        }
        pg_msg_t msg={0}; snprintf(msg.channel,sizeof msg.channel,"%s",channel);
        msg.seq=seq; msg.sender_us=now_us(); msg.value=(uint32_t)seq; pg_msg_seal(&msg);
        pg_reply_t rep={0};
        if(MsgSend(coid,&msg,sizeof msg,&rep,sizeof rep)==-1){perror("MsgSend");return 1;}
        if(seq%100==0||rep.state!=PG_OK)
            printf("%s seq=%llu state=%s beats=%llu missed=%llu jitter_max=%uus\n",
                   channel,(unsigned long long)seq,pg_state_name((pg_state_t)rep.state),
                   (unsigned long long)rep.beats,(unsigned long long)rep.missed,
                   rep.jitter_max_us);
        next.tv_nsec+=period*1000L;
        while(next.tv_nsec>=1000000000L){next.tv_nsec-=1000000000L;next.tv_sec++;}
        clock_nanosleep(CLOCK_MONOTONIC,TIMER_ABSTIME,&next,NULL);
    }
    name_close(coid);
    return 0;
}
#else
#include <stdio.h>
int main(void){printf("pulseguard-client requires QNX 8.0 (__QNXNTO__)\n");return 0;}
#endif

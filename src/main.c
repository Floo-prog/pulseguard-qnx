/* PulseGuard simulator / demo (Linux host + QNX target, POSIX only).
 * SPDX-License-Identifier: MIT
 * Simulates three safety-relevant producers (motor encoder 1kHz-class,
 * IMU, vital-signs monitor) against the deadline watchdog with fault
 * injection, prints a live state table and writes JSON/CSV evidence.
 * On QNX the producers are separate processes using src/qnx_client.c;
 * here they are deterministic synthetic sources so judges can reproduce
 * every number without hardware. */
#define _POSIX_C_SOURCE 200809L
#include "pulseguard.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static uint64_t now_us(void){struct timespec ts;clock_gettime(CLOCK_MONOTONIC,&ts);
    return (uint64_t)ts.tv_sec*1000000u+(uint64_t)ts.tv_nsec/1000u;}

typedef struct{const char *name;uint32_t period_us,deadline_us;pg_scenario_t sc;} src_t;

static void usage(const char *a){
    printf("Usage: %s [--scenario normal|jitter|dropout|stuck|burst|mixed]\n"
           "          [--beats N] [--json FILE] [--csv FILE] [--quiet]\n"
           "Default: mixed fault injection, 120 beats/channel, table+summary.\n",a);
}
static int write_json(const char *path,pg_monitor_t *m,const char *sc){
    FILE *f=fopen(path,"w"); if(!f){perror(path);return -1;}
    fprintf(f,"{\n  \"tool\":\"pulseguard\",\"version\":1,\"scenario\":\"%s\",\n"
              "  \"system_state\":\"%s\",\"channels\":[\n",sc,pg_state_name(m->system_state));
    for(size_t i=0;i<m->n;i++){pg_channel_t *c=&m->ch[i];
        fprintf(f,"    {\"name\":\"%s\",\"period_us\":%u,\"deadline_us\":%u,"
          "\"state\":\"%s\",\"beats\":%llu,\"on_time\":%llu,\"late\":%llu,"
          "\"missed\":%llu,\"jitter_mean_us\":%.1f,\"jitter_max_us\":%u,"
          "\"jitter_p95_us\":%u,\"transitions\":%u}%s\n",
          c->cfg.name,c->cfg.period_us,c->cfg.deadline_us,pg_state_name(c->state),
          (unsigned long long)c->beats,(unsigned long long)c->on_time,
          (unsigned long long)c->late,(unsigned long long)c->missed,
          pg_jitter_mean_us(c),c->jitter_max_us,pg_jitter_p95_us(c),
          c->transitions,i+1<m->n?",":"");}
    fprintf(f,"  ]\n}\n"); fclose(f); return 0;
}
static int write_csv(const char *path,pg_monitor_t *m){
    FILE *f=fopen(path,"w"); if(!f){perror(path);return -1;}
    fprintf(f,"channel,period_us,deadline_us,state,beats,on_time,late,missed,"
              "jitter_mean_us,jitter_max_us,jitter_p95_us,transitions\n");
    for(size_t i=0;i<m->n;i++){pg_channel_t *c=&m->ch[i];
        fprintf(f,"%s,%u,%u,%s,%llu,%llu,%llu,%llu,%.1f,%u,%u,%u\n",
          c->cfg.name,c->cfg.period_us,c->cfg.deadline_us,pg_state_name(c->state),
          (unsigned long long)c->beats,(unsigned long long)c->on_time,
          (unsigned long long)c->late,(unsigned long long)c->missed,
          pg_jitter_mean_us(c),c->jitter_max_us,pg_jitter_p95_us(c),c->transitions);}
    fclose(f); return 0;
}

int main(int argc,char **argv){
    const char *scname="mixed",*json=NULL,*csv=NULL; long beats=120; int quiet=0;
    for(int i=1;i<argc;i++){
        if(!strcmp(argv[i],"--scenario")&&i+1<argc)scname=argv[++i];
        else if(!strcmp(argv[i],"--beats")&&i+1<argc)beats=strtol(argv[++i],NULL,10);
        else if(!strcmp(argv[i],"--json")&&i+1<argc)json=argv[++i];
        else if(!strcmp(argv[i],"--csv")&&i+1<argc)csv=argv[++i];
        else if(!strcmp(argv[i],"--quiet"))quiet=1;
        else if(!strcmp(argv[i],"--help")||!strcmp(argv[i],"-h")){usage(argv[0]);return 0;}
        else{fprintf(stderr,"unknown arg: %s\n",argv[i]);usage(argv[0]);return 2;}
    }
    if(beats<10||beats>1000000){fprintf(stderr,"--beats 10..1000000\n");return 2;}
    pg_scenario_t forced=PG_SC_NORMAL; int mixed=!strcmp(scname,"mixed");
    if(!mixed){
        if(!strcmp(scname,"normal"))forced=PG_SC_NORMAL;
        else if(!strcmp(scname,"jitter"))forced=PG_SC_JITTER;
        else if(!strcmp(scname,"dropout"))forced=PG_SC_DROPOUT;
        else if(!strcmp(scname,"stuck"))forced=PG_SC_STUCK;
        else if(!strcmp(scname,"burst"))forced=PG_SC_BURST;
        else{fprintf(stderr,"bad scenario %s\n",scname);return 2;}
    }
    /* Periods model real producers: 1ms encoder, 5ms IMU, 10ms vitals.
     * Virtual time (not wall time) drives the sim: fully deterministic,
     * runs in milliseconds, identical output on Linux and QNX. */
    src_t srcs[]={{"motor-encoder",1000,200,PG_SC_DROPOUT},
                  {"imu",5000,1000,PG_SC_JITTER},
                  {"vitals-monitor",10000,2000,PG_SC_NORMAL}};
    pg_monitor_t m; pg_init(&m,0);
    for(size_t i=0;i<3;i++){
        pg_channel_cfg_t cfg={0}; snprintf(cfg.name,sizeof cfg.name,"%s",srcs[i].name);
        cfg.period_us=srcs[i].period_us; cfg.deadline_us=srcs[i].deadline_us;
        cfg.warn_after=1; cfg.crit_after=3; cfg.stop_after=6; cfg.recover_after=3;
        if(pg_add(&m,&cfg)<0){fprintf(stderr,"add %s failed\n",srcs[i].name);return 1;}
        if(!mixed)srcs[i].sc=forced;
    }
    uint64_t t=0; uint32_t rng[3]={0x9E3779B9u,0x85EBCA6Bu,0xC2B2AE35u};
    uint64_t next[3]={0,0,0}; uint64_t seq[3]={0,0,0};
    pg_state_t prev=PG_OK;
    /* Event-driven virtual clock: always advance to the next producer. */
    while(seq[0]<(uint64_t)beats||seq[1]<(uint64_t)beats||seq[2]<(uint64_t)beats){
        int k=-1; uint64_t best=UINT64_MAX;
        for(int i=0;i<3;i++) if(seq[i]<(uint64_t)beats&&next[i]<best){best=next[i];k=i;}
        if(k<0)break;
        t=best; pg_tick(&m,t);
        uint32_t iv=pg_scenario_interval(srcs[k].sc,srcs[k].period_us,seq[k],&rng[k]);
        if(iv==0){ /* dropped beat: producer silent for one period */
            next[k]=t+srcs[k].period_us; seq[k]++;
        }else{
            pg_beat(&m,srcs[k].name,t); seq[k]++; next[k]=t+iv;
        }
        if(seq[k]>=(uint64_t)beats)pg_retire(&m,srcs[k].name);
        if(!quiet&&m.system_state!=prev){
            printf("[t=%7.3f ms] system %-9s  encoder=%s imu=%s vitals=%s\n",
                t/1000.0,pg_state_name(m.system_state),
                pg_state_name(m.ch[0].state),pg_state_name(m.ch[1].state),
                pg_state_name(m.ch[2].state));
            prev=m.system_state;
        }
    }
    pg_tick(&m,t);
    printf("\nPulseGuard scenario=%s beats/channel=%ld virtual_time=%.1f ms wall_start=%llu us\n",
           scname,beats,t/1000.0,(unsigned long long)now_us());
    printf("%-16s %8s %9s %-9s %7s %7s %7s %10s %10s\n","channel","period","deadline",
           "state","beats","late","missed","jitter_max","jitter_p95");
    for(size_t i=0;i<m.n;i++){pg_channel_t *c=&m.ch[i];
        printf("%-16s %6uus %7uus %-9s %7llu %7llu %7llu %8uus %8uus\n",
          c->cfg.name,c->cfg.period_us,c->cfg.deadline_us,pg_state_name(c->state),
          (unsigned long long)c->beats,(unsigned long long)c->late,
          (unsigned long long)c->missed,c->jitter_max_us,pg_jitter_p95_us(c));}
    printf("SYSTEM STATE: %s\n",pg_state_name(m.system_state));
    if(json&&write_json(json,&m,scname))return 1;
    if(csv&&write_csv(csv,&m))return 1;
    if(json)printf("wrote %s\n",json);
    if(csv)printf("wrote %s\n",csv);
    return 0;
}

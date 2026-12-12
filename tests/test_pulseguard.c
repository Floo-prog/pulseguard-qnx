/* PulseGuard unit tests. SPDX-License-Identifier: MIT */
#include "pulseguard.h"
#include <stdio.h>
#include <string.h>
static int fails=0,total=0;
#define CHECK(cond,msg) do{total++;if(!(cond)){fails++;\
    printf("FAIL %s:%d %s\n",__FILE__,__LINE__,msg);}}while(0)
static pg_monitor_t mon1(void){pg_monitor_t m;pg_init(&m,0);
    pg_channel_cfg_t c={0};snprintf(c.name,sizeof c.name,"enc");
    c.period_us=1000;c.deadline_us=200;c.warn_after=1;c.crit_after=3;
    c.stop_after=6;c.recover_after=3;pg_add(&m,&c);return m;}
int main(void){
    /* on-time beats stay OK, jitter tracked */
    pg_monitor_t m=mon1();
    for(int i=0;i<100;i++)pg_beat(&m,"enc",(uint64_t)i*1000);
    CHECK(m.system_state==PG_OK,"on-time OK");
    CHECK(pg_find(&m,"enc")->missed==0,"no misses on-time");
    CHECK(pg_find(&m,"enc")->jitter_max_us==0,"zero jitter exact period");
    /* unknown channel / duplicate / bad cfg rejected */
    CHECK(pg_beat(&m,"nope",0)==-1,"unknown channel");
    pg_channel_cfg_t dup={0};snprintf(dup.name,sizeof dup.name,"enc");dup.period_us=1;
    CHECK(pg_add(&m,&dup)==-1,"duplicate rejected");
    /* one late beat -> WARN */
    m=mon1();pg_beat(&m,"enc",0);pg_beat(&m,"enc",1500);
    CHECK(m.ch[0].state==PG_WARN,"late -> WARN");
    CHECK(m.ch[0].late==1&&m.ch[0].missed==1,"late counted once");
    /* silence escalates through tick: WARN/CRITICAL/SAFE_STOP */
    m=mon1();pg_beat(&m,"enc",0);
    pg_tick(&m,2500);CHECK(m.ch[0].state==PG_WARN,"tick warn");
    pg_tick(&m,4500);CHECK(m.ch[0].state==PG_CRITICAL,"tick critical");
    pg_tick(&m,8000);CHECK(m.ch[0].state==PG_SAFE_STOP,"tick safe_stop");
    uint64_t missed_at_stop=m.ch[0].missed;
    pg_tick(&m,8000);CHECK(m.ch[0].missed==missed_at_stop,"tick idempotent");
    /* resume after stall: skipped periods charged once, not twice
     * (tick already charged them; beat must not re-charge) */
    pg_beat(&m,"enc",9000);
    CHECK(m.ch[0].missed<=missed_at_stop+2,"no double charge tick+beat");
    /* SAFE_STOP latched: needs 4*recover_after good beats to step down */
    m=mon1();pg_beat(&m,"enc",0);pg_tick(&m,9000);
    CHECK(m.ch[0].state==PG_SAFE_STOP,"latched setup");
    uint64_t t=9000;pg_beat(&m,"enc",t);
    for(int i=0;i<5;i++){t+=1000;pg_beat(&m,"enc",t);}
    CHECK(m.ch[0].state==PG_SAFE_STOP,"safe_stop not cleared by 5 good");
    for(int i=0;i<10;i++){t+=1000;pg_beat(&m,"enc",t);}
    CHECK(m.ch[0].state<PG_SAFE_STOP,"safe_stop eventually steps down");
    /* gap without tick charges skipped periods */
    m=mon1();pg_beat(&m,"enc",0);pg_beat(&m,"enc",5000);
    CHECK(m.ch[0].missed==4,"gap charges 4 skipped");
    CHECK(m.ch[0].state==PG_CRITICAL,"gap escalates");
    /* worst channel wins */
    m=mon1();pg_channel_cfg_t c2={0};snprintf(c2.name,sizeof c2.name,"imu");
    c2.period_us=5000;c2.deadline_us=1000;pg_add(&m,&c2);
    pg_beat(&m,"enc",0);pg_beat(&m,"imu",0);pg_tick(&m,1500);
    CHECK(m.system_state==PG_WARN,"system = worst channel");
    /* message seal/validate + tamper detection */
    pg_msg_t msg={0};snprintf(msg.channel,sizeof msg.channel,"enc");
    msg.seq=42;pg_msg_seal(&msg);
    CHECK(pg_msg_valid(&msg),"sealed msg valid");
    msg.seq=43;CHECK(!pg_msg_valid(&msg),"tampered msg rejected");
    pg_msg_t bad={0};CHECK(!pg_msg_valid(&bad),"zero msg rejected");
    CHECK(pg_crc32("123456789",9)==0xCBF43926u,"crc32 known vector");
    /* scenarios deterministic + dropout drops */
    uint32_t r1=12345,r2=12345;int same=1,drops=0;
    for(uint64_t s=0;s<120;s++){
        uint32_t a=pg_scenario_interval(PG_SC_DROPOUT,1000,s,&r1);
        uint32_t b=pg_scenario_interval(PG_SC_DROPOUT,1000,s,&r2);
        if(a!=b)same=0;
        if(a==0)drops++;}
    CHECK(same,"scenario deterministic");
    CHECK(drops==8,"dropout drops exactly 8");
    /* p95 histogram sane under jitter */
    m=mon1();uint32_t rng=999;t=0;pg_beat(&m,"enc",0);
    for(uint64_t s=1;s<500;s++){t+=pg_scenario_interval(PG_SC_JITTER,1000,s,&rng);
        pg_beat(&m,"enc",t);}
    CHECK(pg_jitter_p95_us(&m.ch[0])>0,"p95 positive under jitter");
    CHECK(m.ch[0].jitter_max_us<=600,"jitter bounded by scenario");
    /* retired channel is not charged for later silence */
    m=mon1();pg_beat(&m,"enc",0);pg_retire(&m,"enc");pg_tick(&m,100000);
    CHECK(m.ch[0].missed==0&&m.ch[0].state==PG_OK,"retire stops charging");
    printf("%s: %d/%d checks passed\n",fails?"FAIL":"PASS",total-fails,total);
    return fails?1:0;
}

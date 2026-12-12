/* Minimal QNX API stubs for Linux syntax-checking ONLY (make qnx-syntax).
 * NOT QNX headers, never shipped to target; real build uses SDP 8.0. */
#ifndef PG_STUB_NEUTRINO_H
#define PG_STUB_NEUTRINO_H
#include <stdint.h>
#include <signal.h>
#include <time.h>
#define _PULSE_CODE_MINAVAIL 0
#define _NTO_SIDE_CHANNEL 0x40000000
struct _pulse{uint16_t type;uint16_t subtype;int8_t code;uint8_t zero[3];
              union sigval value;int32_t scoid;};
int ChannelCreate(unsigned flags);
int ConnectAttach(uint32_t nd,pid_t pid,int chid,unsigned index,int flags);
int MsgReceive(int chid,void *msg,int size,void *info);
int MsgReply(int rcvid,int status,const void *msg,int size);
int MsgSend(int coid,const void *smsg,int sbytes,void *rmsg,int rbytes);
int ClockPeriod(clockid_t id,const struct timespec *period,
                struct timespec *old,int flags);
#define SIGEV_PULSE_INIT(ev,coid,prio,code,val) \
    do{(ev)->sigev_notify=SIGEV_SIGNAL;(ev)->sigev_signo=(code);}while(0)
#endif

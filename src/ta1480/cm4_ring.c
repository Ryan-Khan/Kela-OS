// SPDX-License-Identifier: GPL-2.0-only
// Based on fplinux ums9117/cm4-mailbox.c. Single polling caller only.
#include <stdint.h>
#include <stddef.h>
#define CAP 0x2400u
#define BASE 0x80000000u
#define DATA 0x6cu
#define FENCE() __atomic_thread_fence(__ATOMIC_SEQ_CST)
static volatile uint32_t *shared;
static void (*queue_event)(uint32_t);
static int active;
static enum { WAIT_OPEN, SEND_OPEN, WAIT_CMD, SEND_DONE, ONLINE, FAILED } phase;
static int fail_link(void)
{
    phase=FAILED;
    active=0;
    queue_event=0;
    return -71;
}

int classic_ring_prepare(volatile uint32_t *p,size_t bytes)
{
    phase=WAIT_OPEN;
    shared=0;
    active=0;
    queue_event=0;
    if (!p || ((uintptr_t)p&3) || bytes<0x20000) return -22;
    for(unsigned i=1;i<(DATA+6*CAP)/4;i++) p[i]=0;
    p[1]=3;
    for(unsigned i=0;i<6;i++){
        p[2+i*4]=BASE+DATA+i*CAP;
        p[3+i*4]=CAP;
    }
    p[4]=UINT32_MAX;
    FENCE();
    shared=p;
    return 0;
}
// Single polling caller. Drain incoming messages before each send.
int classic_mailbox_receive(uint32_t low,uint32_t high)
{
    if (!shared || phase==FAILED) return -71;
    if ((low&255)==5) return 0;
    if (phase==ONLINE && high<3 && (low==0x10404 || low==0x20404)) return 0;
    if (!high && phase==WAIT_OPEN && low==0xbeee0104) phase=SEND_OPEN;
    else if (!high && phase==WAIT_CMD && low==0x10504) phase=SEND_DONE;
    else return fail_link();
    return 0;
}

// send returns 0 after delivery, -115 if busy before submission.
int classic_mailbox_poll(int (*send)(uint32_t,uint32_t),void (*notify)(uint32_t))
{
    if (!shared || !send || !notify) return -22;
    if (phase==FAILED) return -71;
    if (phase==ONLINE) return 0;
    if (phase!=SEND_OPEN && phase!=SEND_DONE) return -115;
    FENCE();
    if (shared[1]!=3) return fail_link();
    for(unsigned i=0;i<6;i++){
        volatile uint32_t *d=shared+2+4*i;
        if(d[0]!=BASE+DATA+i*CAP || d[1]!=CAP ||
           d[2]!=(i?0:UINT32_MAX) || d[3]) return fail_link();
    }
    FENCE();
    int rc=phase==SEND_OPEN?send(0xbeee0104,0):send(0x20604,BASE+4);
    if(rc==-115) return rc;
    if(rc) return fail_link();
    if(phase==SEND_OPEN){phase=WAIT_CMD; return -115;}
    phase=ONLINE;
    queue_event=notify;
    return 0;
}

int ums9117_cm4_mailbox_h4_begin(void)
{
    if(phase==FAILED) return -71;
    if(!shared || !queue_event) return -115;
    if(active) return 0;
    if(shared[1]!=3 || shared[5]) return -71;
    if(shared[4]==UINT32_MAX) return -115;
    if(shared[4]) return -71;
    active=1;
    return 0;
}
static int transfer(const uint8_t *src,uint8_t *dst,size_t n,size_t *done)
{
    if(!done) return -22;
    *done=0;
    if(!active || !queue_event || (!src && !dst)) return -22;
    unsigned base=DATA+(dst?CAP:0);
    volatile uint32_t *d=shared+(dst?6:2);
    if(shared[1]!=3 || d[0]!=BASE+base || d[1]!=CAP) return -71;
    uint32_t r=d[2],w=d[3],used=w-r;
    if(used>CAP) return -71;
    FENCE();
    unsigned avail=dst?used:CAP-used;
    if(n>avail)n=avail;
    if(!n)return 0;
    volatile uint8_t *b=(volatile uint8_t*)shared+base;
    unsigned off=(dst?r:w)%CAP;
    for(unsigned i=0;i<n;i++){
        if(dst) dst[i]=b[off]; else b[off]=src[i];
        if(++off==CAP)off=0;
    }
    FENCE();
    if(dst)d[2]=r+n; else d[3]=w+n;
    FENCE();
    *done=n;
    uint32_t peer=dst?d[3]:d[2];
    if((uint32_t)(dst?peer-r-n:w+n-peer)>CAP)return -71;
    if(dst && peer-r==CAP)queue_event(0x20404);
    if(!dst && peer==w)queue_event(0x10404);
    return 0;
}
int ums9117_cm4_mailbox_h4_read(uint8_t *p,size_t n,size_t *done)
{return transfer(0,p,n,done);}
int ums9117_cm4_mailbox_h4_write(const uint8_t *p,size_t n,size_t *done)
{return transfer(p,0,n,done);}

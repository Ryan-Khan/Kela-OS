// SPDX-License-Identifier: GPL-2.0-only
// Temporary TA-1480 controller test. Based on fplinux ums9117-bluetooth
// and Linux drivers/mailbox/sprd-mailbox.c (Spreadtrum, 2020).
#include <stdint.h>
#include <stddef.h>
typedef uint32_t U;
extern void sys_wait_ms(U);
extern int classic_mailbox_receive(U,U);
extern int classic_mailbox_poll(int (*)(U,U),void (*)(U));
extern int classic_bt_prepare(const uint8_t*,size_t,const uint8_t*,size_t,const uint8_t*,size_t);
extern int ums9117_cm4_setup_poll(void);
extern const uint8_t bt_cfg[],bt_sprd[],bt_rf[];
#ifndef REG
#define REG(a) (*(volatile U *)(uintptr_t)(a))
#define SYNC() __asm__ volatile("dsb sy" ::: "memory")
#endif
#define PM(x) REG(0x402b0000u+(x))
#define AO(x) REG(0x402e0000u+(x))
#define IN(x) REG(0x400a0000u+(x))
#define OUT(x) REG(0x400a8000u+(x))
#define CLOCK (1u<<21)
static int stable(U expected){
    unsigned count=0;
    for(unsigned i=0;i<100;i++){
        if(((PM(0xc0)>>15)&31)==expected){
            if(++count==2)return 1;
        }else count=0;
        sys_wait_ms(1);
    }
    return 0;
}
static int held(void){return (PM(0xb0)&256) && (AO(0x114)&17)==17;}
static int pending_rx(void){
    U f=OUT(20);
    return (f&4) || ((f>>16)&255)!=(f>>24);
}
static int deliver(U lo,U hi){
    U f=IN(20);
    if(f&0x200)return -5;
    if(f&2)return -115;
    if(f&0x20000)IN(16)=0x20000;
    SYNC();
    IN(4)=lo; IN(8)=hi; IN(0)=1; IN(12)=1;
    SYNC();
    for(unsigned i=0;i<100;i++){
        f=IN(20);
        if(f&0x200)return -5;
        if((f&0x20002)==0x20000){
            IN(16)=0x20000;
            SYNC();
            return 0;
        }
        sys_wait_ms(1);
    }
    return -110;
}
static U events;
static void queue(U msg){events|=msg>>16;}
static int run(U *r){
    events=0;
#if defined(CLASSIC_SCAN) && !defined(CLASSIC_STANDALONE)
    extern int inquiry_begin(void),inquiry_poll(void);
    unsigned scanning=0;
#endif
    PM(0x20b0)=256; AO(0x2114)=16; AO(0x2114)=1; SYNC();
    for(unsigned i=0;i<8000;i++){
        sys_wait_ms(1);
        r[22]=AO(0x588);
        if((r[22]&1)||(PM(0xb0)&256)||(AO(0x114)&17))return 8;
        for(unsigned n=0;pending_rx();n++){
            if(n>=32 || r[21]>=256)return 9;
            U lo=OUT(4),hi=OUT(8),id=OUT(0)&7;
            if(id!=1)return 10;
            OUT(12)=1; SYNC();
            r[20]=lo; r[21]++;
            if(classic_mailbox_receive(lo,hi))return 11;
        }
        int v=classic_mailbox_poll(deliver,queue);
        if(v==-115)continue;
        if(v){r[23]=v;return 12;}
        r[24]=1;
#if defined(CLASSIC_SCAN) && !defined(CLASSIC_STANDALONE)
        if(scanning)v=inquiry_poll();
        else {
            v=ums9117_cm4_setup_poll();
            if(!v){
                if(inquiry_begin())return 13;
                scanning=1;
                i=0;
                v=-115;
            }
        }
#else
        v=ums9117_cm4_setup_poll();
#endif
        if(v && v!=-115){r[23]=v;return 13;}
        if(events){
            U bit=events&1?1:2;
            int sent=deliver((bit<<16)|0x404,0);
            if(sent==-115)continue;
            if(sent){r[23]=sent;return 14;}
            events&=~bit;
        }
        if(!v && !events)return 1;
    }
    return 15;
}
static U saved_in,saved_out;
static int powered;
int controller_test(U *r){
    U im,om;
    int result=5;
    if(powered){
        powered=0;
        im=saved_in;om=saved_out;
        goto stop;
    }
    if(classic_bt_prepare(bt_cfg,8,bt_sprd,176,bt_rf,252))return 2;
    if((AO(4)&CLOCK)||!held()||PM(0x104)!=0xa208804||
       !(PM(0xcc)&CLOCK)||!stable(7))return 3;
    AO(0x1004)=CLOCK; SYNC();
    if(!(AO(4)&CLOCK))return 4;
    im=IN(28);om=OUT(28);
    IN(28)=7; OUT(28)=31; OUT(16)=0; SYNC();
    if(pending_rx() || (IN(20)&0x202))goto restore;
    PM(0x2104)=1u<<25; SYNC(); PM(0x20cc)=1u<<21; SYNC();
    result=6;
    if(!stable(0)||!held())goto stop;
    if(AO(0x124)&1){AO(0x2124)=1; SYNC();}
    if(AO(0x124)&1)goto stop;
    REG(0x50800000)=512; REG(0x50800004)=0x1020001; SYNC();
    result=7;
    if(REG(0x50800000)==512 && REG(0x50800004)==0x1020001)
        result=run(r);
#ifdef CLASSIC_STANDALONE
    if(result==1){
        extern void direct_start(void);
        powered=1;saved_in=im;saved_out=om;
        direct_start();
        return 16;
    }
#endif
stop:
    r[25]=IN(20); r[26]=OUT(20);
    AO(0x1114)=17; SYNC(); PM(0x10b0)=256; SYNC();
    for(unsigned i=0;i<100 && !held();i++)sys_wait_ms(1);
    if(held() && !(PM(0x104)&(1u<<24))){
        PM(0x1104)=1u<<25; SYNC(); PM(0x10cc)=1u<<21; SYNC();
        r[27]=stable(7)&&held()&&(PM(0x104)&(3u<<24))==(2u<<24)&&(PM(0xcc)&(1u<<21));
    }
    r[29]=PM(0x104); r[30]=PM(0xc0); r[31]=PM(0xcc);
    r[32]=PM(0xb0); r[33]=AO(0x114);
restore:
    IN(28)=im; OUT(28)=om; SYNC();
    AO(0x2004)=CLOCK; SYNC();
    r[28]=!(AO(4)&CLOCK);
    return result;
}

#ifdef CLASSIC_STANDALONE
int controller_pump(void){
    for(unsigned n=0;pending_rx();n++){
        if(n>=32 || (OUT(0)&7)!=1)return -1;
        U lo=OUT(4),hi=OUT(8);
        OUT(12)=1; SYNC();
        if(classic_mailbox_receive(lo,hi))return -1;
    }
    int rc=classic_mailbox_poll(deliver,queue);
    if(rc && rc!=-115)return -1;
    if(events){
        U bit=events&1?1:2;
        rc=deliver((bit<<16)|0x404,0);
        if(rc==-115)return 0;
        if(rc)return -1;
        events&=~bit;
    }
    return 0;
}
#endif

void controller_shutdown(void){U report[35]={0};if(powered)controller_test(report);}

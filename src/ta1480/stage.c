// TA-1480 RAM staging only. No reset, clock or power writes.
#include <stdint.h>
#include <stddef.h>
extern int classic_ring_prepare(volatile uint32_t *,size_t);
int classic_stage(uint32_t *r, volatile uint32_t *low, const uint8_t *fw,size_t len){
    if ((r[0]&~0x3fffu)!=0x80200000 || !(r[1]&1) ||
        r[2]!=0x80011c02 || r[3]!=0x80111c02 || r[4]!=0x80200c0e ||
        r[5]<0x80300000 || r[5]>=0x80600000 ||
        r[6]<0x80204000 || r[6]>0x80300000) return 1;
    if (r[7]!=0x0a208804 || ((r[8]>>15)&31)!=7 || !(r[9]&(1<<21)) ||
        !(r[10]&256) || (r[11]&17)!=17) return 2;
    if(!fw || len!=465384 || !low) return 3;
    volatile uint8_t *dst=(volatile uint8_t*)low+0x20000;
    for(size_t i=0;i<len;i++) dst[i]=fw[i];
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
    for(size_t i=0;i<len;i++) if(dst[i]!=fw[i]) return 4;
    if(classic_ring_prepare(low,0x20000))return 5;
    if(low[1]!=3 || low[4]!=UINT32_MAX)return 5;
    for(unsigned i=0;i<6;i++)
        if(low[2+i*4]!=0x8000006c+i*0x2400 || low[3+i*4]!=0x2400)return 5;
    return 0;
}

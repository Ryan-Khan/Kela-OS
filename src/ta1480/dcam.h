// UMS9117 single-frame serial capture, NV16. See fplinux ums9117-jpeg-hw.c.
#define D(x) R(0x20c00000u+(x))
extern void clean_invalidate_dcache_range(void*,void*);
uint8_t camera_frame[640*480*2] __attribute__((aligned(64)));
unsigned camera_irq,camera_count;
int camera_live,camera_ready;
static void dcam_reset(void){
    R(0x20e01004)=0x2001;
    __asm__ volatile("dsb sy":::"memory");
    R(0x20e02004)=0x2001;
}
static const char *capture(void){
    camera_irq=camera_count=0;
    if(R(0x20e00000)&0x400)return "DCAM busy";
    U clk=R(0x21500088),qos=R(0x20e03058),route=R(0x402e05d0);
    R(0x20e01000)=0x400;
    if(!(R(0x20e00000)&0x400))return "DCAM clock";
    if(D(0x68)&1){R(0x20e02000)=0x400;return "DMA busy";}
    R(0x21500088)=(clk&~0x303u)|1;
    R(0x402e05d0)=route&~1u;
    R(0x20e03058)=(qos&~0xff00u)|((R(0x20e000a4)&255)<<8);
    D(0x24)=0;D(0)=0;dcam_reset();
    D(0x28)=0x3fff;
    D(0x100)=(D(0x100)&~0x7bfu)|0x401;
    D(0x104)=(1<<22)|(camera_ready?0:4);
    D(0xc)=(480<<16)|640;
    D(0x108)=0;D(0x10c)=(479<<16)|1279;
    D(0x110)=0;D(0x124)=1279;
    D(8)=0;D(0x10)=(480<<16)|640;
    D(0x130)=2;D(0x64)=4;
    clean_invalidate_dcache_range(camera_frame,camera_frame+sizeof camera_frame);
    D(0x40)=(U)camera_frame;D(0x44)=(U)camera_frame+307200;
    D(0x48)=0;D(0x4c)=0;D(0x28)=0x3fff;
    __asm__ volatile("dsb sy":::"memory");
    D(4)=1;D(4)=1;D(4)=0;D(4)=2;D(0)=32;
    U t=sys_timer_ms();
    while(!((camera_irq=D(0x2c))&0x470) && sys_timer_ms()-t<(camera_ready?500u:1800u)){}
    camera_count=D(0x104);
    D(0)=0;D(0x24)=0;
    t=sys_timer_ms();
    while((D(0x68)&1)&&sys_timer_ms()-t<20){}
    int stuck=D(0x68)&1;
    if(stuck)dcam_reset();
    D(0x28)=0x3fff;
    R(0x20e03058)=qos;R(0x402e05d0)=route;R(0x21500088)=clk;
    R(0x20e02000)=0x400;
    __asm__ volatile("dsb sy":::"memory");
    clean_invalidate_dcache_range(camera_frame,camera_frame+sizeof camera_frame);
    camera_ready=!stuck && (camera_irq&0x470)==0x10;
    return camera_ready?0:stuck?"DMA timeout":"No frame";
}

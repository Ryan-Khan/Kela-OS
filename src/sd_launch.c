#include <stdint.h>
#include "media_fs.h"
#include "sd_image.h"

// BLAKE2s-256, unkeyed, fixed image size. ARM and host are little endian.
static uint32_t rotate(uint32_t x,unsigned n){return x>>n | x<<(32-n);}
static void mix(uint32_t *v,int a,int b,int c,int d,uint32_t x,uint32_t y){
    v[a]+=v[b]+x;v[d]=rotate(v[d]^v[a],16);
    v[c]+=v[d];v[b]=rotate(v[b]^v[c],12);
    v[a]+=v[b]+y;v[d]=rotate(v[d]^v[a],8);
    v[c]+=v[d];v[b]=rotate(v[b]^v[c],7);
}
static int verified(const byte *data){
    static const uint32_t iv[]={0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,
        0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
    static const byte order[10][16]={
        {0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15},
        {14,10,4,8,9,15,13,6,1,12,0,2,11,7,5,3},
        {11,8,12,0,5,2,15,13,10,14,3,6,7,1,9,4},
        {7,9,3,1,13,12,11,14,2,6,5,10,4,0,15,8},
        {9,0,5,7,2,4,10,15,14,1,11,12,6,8,3,13},
        {2,12,6,10,0,11,8,3,4,13,7,5,15,14,1,9},
        {12,5,1,15,14,13,4,10,0,7,6,3,9,2,8,11},
        {13,11,7,14,12,1,3,9,5,0,15,4,8,6,2,10},
        {6,15,14,9,11,3,0,8,12,2,13,7,1,4,10,5},
        {10,2,8,4,7,6,1,5,15,11,9,14,3,12,13,0}};
    uint32_t h[8],v[16];
    memcpy(h,iv,32);h[0]^=0x01010020;
    for(unsigned pos=0;pos<IMAGE_BYTES;){
        uint32_t m[16]={0};
        unsigned n=IMAGE_BYTES-pos;
        if(n>64)n=64;
        memcpy(m,data+pos,n);pos+=n;
        memcpy(v,h,32);memcpy(v+8,iv,32);
        v[12]^=pos;
        if(pos==IMAGE_BYTES)v[14]=~v[14];
        for(unsigned r=0;r<10;r++){
            const byte *s=order[r];
            for(int i=0;i<4;i++)mix(v,i,i+4,i+8,i+12,m[s[i*2]],m[s[i*2+1]]);
            for(int i=0;i<4;i++)mix(v,i,4+(i+1)%4,8+(i+2)%4,12+(i+3)%4,m[s[8+i*2]],m[s[9+i*2]]);
        }
        for(int i=0;i<8;i++)h[i]^=v[i]^v[i+8];
    }
    return !memcmp(h,expected,32);
}
static byte failure;
static int load_image(byte *dst){
    failure=0xb1;
    fat_cached=0;
    if(!mount_fat())return 0;
    failure=0xb2;
    unsigned c=disk.root,budget=2048;
    do{
        unsigned base=c?data_lba(c):disk.first-disk.root_n;
        for(unsigned j=0;j<(c?disk.spc:disk.root_n);j++){
            if(!budget--||sector_read(base+j,block))return 0;
            for(byte *p=block;p<block+512;p+=32){
                if(!*p)return 0;
                if((p[11]&24)||memcmp(p,"CLASSIC BIN",11))continue;
                unsigned start=le16(p+26);
                if(disk.fat32)start|=(unsigned)le16(p+20)<<16;
                if(!valid(start)||le32(p+28)!=IMAGE_BYTES)return 0;
                MediaFile app={.cluster=start,.size=IMAGE_BYTES};
                begin_read(&app);
                failure=0xb3;
                if(!media_read(dst,IMAGE_BYTES))return 0;
                failure=0xb4;
                return verified(dst);
            }
        }
        if(!c)break;
        c=next_cluster(c);
    }while(valid(c));
    return 0;
}
#ifdef UMS9117
static const volatile byte stamp[16]="TKFclock";
void sd_boot(void){
    byte *dst=(byte*)0x80400000;
    for(int attempt=0;attempt<2;attempt++){
        sys_wait_ms(attempt?200:80);
        if(!load_image(dst))continue;
        for(int i=8;i<16;i++)dst[CLOCK_OFF+i]=stamp[i];
        clean_invalidate_dcache();
        __asm__ volatile("dsb sy\n isb":::"memory");
        ((void (*)(void))(dst+512))();
    }
    byte reply[]={0x7e,0,failure,0,0,0xff,255-failure,0x7e};
    (void)usb_write(reply,sizeof reply);
    for(;;)__asm__ volatile("wfi");
}
#else
int main(int argc,char **argv){
    static byte dst[IMAGE_BYTES];
    if(argc!=2)return 2;
    media_image(argv[1]);
    return !load_image(dst);
}
#endif

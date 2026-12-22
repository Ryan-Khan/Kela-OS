extern byte camera_frame[614400];
extern unsigned camera_irq,camera_count;
extern int camera_live,camera_ready;
extern const char *camera_status;
extern void camera_close(void),camera_check(void);
/* 0=90 CW portrait relative to 180, 1=270 CW portrait, 2=180 land, 3=0 raw land. */
/* Rotate the previous portrait preview another quarter turn clockwise.
   Preview and BMP encoding both sample through camera_rgb_xy. */
static int cam_flip=3;
static const char *cam_flip_label(void){
    static const char *const names[4]={"Rot: 90R (Port)","Rot: 90L (Port)","Rot: 180 (Land)","Rot: 0 (Land)"};
    return names[cam_flip&3];
}
static int cam_is_portrait(void){return (cam_flip&3)<2;}
static byte clip_camera(int x){return x<0?0:x>255?255:x;}
static unsigned camera_rgb(unsigned i){
    byte *uv=camera_frame+307200+(i&~1u);
    int y=298*(camera_frame[i]-16)+128,u=uv[0]-128,v=uv[1]-128;
    return (clip_camera((y+409*v)>>8)<<16)|(clip_camera((y-100*u-208*v)>>8)<<8)|clip_camera((y+516*u)>>8);
}
static unsigned camera_rgb_xy(unsigned u,unsigned v){
    unsigned rx,ry;
    switch(cam_flip&3){
    case 0: rx=639u-v; ry=u; break;         /* 90 CW from old 180 -> 480x640 upright */
    case 1: rx=v;      ry=479u-u; break;    /* 90 CCW from old 180 -> 480x640 */
    case 2: rx=639u-u; ry=479u-v; break;    /* old 180 -> 640x480 */
    default:rx=u;      ry=v; break;         /* raw 0 -> 640x480 */
    }
    return camera_rgb(ry*640u+rx);
}
#ifdef UMS9117
extern uint16_t *g_camera_fb;
extern void direct_poll(void);
static void cam_draw_bar(int pct,const char *label){
    uint16_t *fb=g_camera_fb;
    if(!fb)return;
    int x0=28,y0=132,bw=184,bh=50;
    for(int y=y0+3;y<y0+bh+3;y++)for(int x=x0+3;x<x0+bw+3;x++)
        if((unsigned)x<240&&(unsigned)y<320)fb[y*240+x]=0;
    uint16_t win=0xcebcu,hi=0xffffu,dk=0x3a6cu,navy=0x0934u,well=0x08c5u,mint=0x6f7au;
    for(int y=y0;y<y0+bh;y++)for(int x=x0;x<x0+bw;x++)
        fb[y*240+x]=(y==y0||x==x0)?hi:(y==y0+bh-1||x==x0+bw-1)?dk:(y>=y0+2&&y<y0+14&&x>=x0+2&&x<x0+bw-2)?navy:win;
    (void)label;
    int px0=x0+10,py0=y0+24,pw=bw-20,ph=14;
    for(int y=py0;y<py0+ph;y++)for(int x=px0;x<px0+pw;x++)
        fb[y*240+x]=(y==py0||x==px0)?dk:(y==py0+ph-1||x==px0+pw-1)?hi:well;
    int fill=(pct<0?0:pct>100?100:pct)*(pw-4)/100;
    for(int y=py0+2;y<py0+ph-2;y++)for(int x=px0+2;x<px0+2+fill;x++)
        fb[y*240+x]=mint;
    sys_start_refresh();
    sys_wait_refresh();
    direct_poll();
}
#else
static void cam_draw_bar(int pct,const char *label){(void)pct;(void)label;}
#endif
static int camera_write(unsigned sector,byte *data){
#if defined(UMS9117) || defined(CAMERA_TEST)
    extern int sdio_write_camera_block(unsigned,byte*);
    if(sdio_write_camera_block(sector,data)||sector_read(sector,block))return 0;
    for(int i=0;i<512;i++)if(data[i]!=block[i])return 0;
    return 1;
#else
    return 0;
#endif
}
static const char *camera_save(void){
    static unsigned lba[2401],batch[16*128] __attribute__((aligned(64)));
    static char saved[]="Saved CAM00000.BMP";
    cam_draw_bar(5,"Checking");
    start_scan();
    while(!scan_step()){}
    if(disk.scanned<0)return sd_err ? sd_err : "Check microSD";
    unsigned c=slot_cluster;
    if(!c)return "No free SD slot";
    // Build FAT chain in RAM and verify every sector before issuing writes.
    for(unsigned i=0;i<2401;i++){
        if(!valid(c))return "Bad SD chain";
        lba[i]=data_lba(c)+i%disk.spc;
        if(sector_read(lba[i],block)||!blank_sector(slot_id,i))return "Bad SD slot";
        if(i && i%300==0)cam_draw_bar(5+i/240,"Checking");
        if((i+1)%disk.spc==0||i==2400)c=next_cluster(c);
    }
    if(c)return "Long SD chain";
    byte *out=(byte*)batch;
    memset(out,0,512);
    memcpy(out,"ClassicPending",14);
    if(!camera_write(lba[0],out))return "SD write failed";
    unsigned out_w=cam_is_portrait()?480u:640u, out_h=cam_is_portrait()?640u:480u;
#ifdef UMS9117
    extern int sdio_write_camera_blocks(unsigned,byte*,int);
    for(unsigned i=0;i<2400;){
        int run=1;
        while(run<16 && i+(unsigned)run<2400 && lba[i+(unsigned)run+1]==lba[i+(unsigned)run]+1)run++;
        for(int k=0;k<run;k++){
            unsigned sec=i+(unsigned)k;
            for(unsigned j=0;j<128;j++){
                unsigned idx=sec*128u+j;
                batch[k*128+j]=camera_rgb_xy(idx%out_w,idx/out_w)|0xff000000u;
            }
        }
        if(sdio_write_camera_blocks(lba[i+1],out,run))return "SD data error";
        i+=(unsigned)run;
        if((i%160)==0 || i==2400)cam_draw_bar(15+(int)((i*80)/2400),"Saving");
    }
#else
    for(unsigned i=0;i<2400;i++){
        for(unsigned j=0;j<128;j++){
            unsigned idx=i*128+j;
            batch[j]=camera_rgb_xy(idx%out_w,idx/out_w)|0xff000000u;
        }
        if(!camera_write(lba[i+1],out))return "SD data error";
    }
#endif
    memset(out,0,512);
    out[0]='B';out[1]='M';
    unsigned fields[]={2401*512,0,512,40,out_w,(unsigned)(-(int)out_h),0x200001,0,2400*512};
    memcpy(out+2,fields,sizeof fields);
    if(!camera_write(lba[0],out))return "SD header error";
    cam_draw_bar(100,"Done");
    unsigned n=slot_id;
    for(int i=13;i>=9;i--){saved[i]='0'+n%10;n/=10;}
    return saved;
}

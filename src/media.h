#include "media_fs.h"
#ifdef CLASSIC_STANDALONE
#include "camera.h"
#endif
#include "../deps/picojpeg/picojpeg.h"

enum { PW=212, PH=180 };
static uint16_t photo[PW*PH];
static struct {
    int index[2],full,photo_ok,busy,playing,paused,confirm,tape,vol;
    int shuffle,skip_flash_dir,cover_vol_seen,skip_flash_seen,cover_wake;
    const char *error;
    unsigned sent_ms,frac,rate,channels,remain,at,elapsed;
    unsigned skip_flash_at,cover_vol_start,cover_vol_at,music_rng;
} player;
static struct {
    int playing,mp3,scan_tried,started_vol;
    unsigned synth_pos,phase,sent_ms,at,pos;
    const char *error;
} ringer;
static byte jpeg_input(byte *p,byte n,byte *got,void *ctx){
    (void)ctx;
    unsigned left=stream.size-stream.pos;
    *got=n>left?left:n;
    return !media_read(p,*got);
}
enum {TW=96,TH=96,GRID=9};
static uint16_t thumbs[GRID][TW*TH];
static struct {
    pjpeg_image_info_t j;
    int x,y,dx,dy,mode,id,reduced,page,status[GRID],crop[GRID];
} gallery;
static void reset_gallery(void){
    memset(&gallery,0,sizeof gallery);
    gallery.page=-1;
}
/* Share a single decoder and sector stream. Yield to keys and the lid
 * after a bounded group of MCUs. -1 failed, 0 pending, 1 ready. */
#include "bitmap.h"
static int decode_step(int id,int small){
    MediaFile *file=&disk.pic[id];
    int width=small?TW:PW,height=small?TH:PH;
    uint16_t *pixels=small?thumbs[id%GRID]:photo;
    if(file->type==BMP)return bitmap_step(file,id,small,width,height,pixels);
    if(gallery.mode!=1+small || gallery.id!=id){
        if(file->size>24*1024*1024)return -1;
        begin_read(file);
        if(pjpeg_decode_init(&gallery.j,jpeg_input,NULL,small))return -1;
        int w=gallery.j.m_width,h=gallery.j.m_height;
        if(w<1||h<1||w>8192||h>8192||w*h>24000000)return -1;
        gallery.reduced=small && w>=66*8 && h>=66*8;
        if(small && !gallery.reduced){
            begin_read(file);
            if(pjpeg_decode_init(&gallery.j,jpeg_input,NULL,0) ||
               w!=gallery.j.m_width || h!=gallery.j.m_height)return -1;
        }
        gallery.dx=width;gallery.dy=height;
        if(w*height>h*width)gallery.dy=h*width/w;else gallery.dx=w*height/h;
        if(!gallery.dx || !gallery.dy)return -1;
        memset(pixels,0,width*height*sizeof *pixels);
        gallery.x=gallery.y=0;gallery.mode=1+small;gallery.id=id;
    }
    pjpeg_image_info_t j=gallery.j;
    int w=j.m_width,h=j.m_height,dx=gallery.dx,dy=gallery.dy;
    for(int budget=gallery.reduced?512:256;budget--;){
        int x=gallery.x,y=gallery.y;
        if(pjpeg_decode_mcu())return -1;
        for(int v=(y*dy+h-1)/h;v<dy && v*h/dy<y+j.m_MCUHeight;++v){
            int b=v*h/dy-y;
            for(int u=(x*dx+w-1)/w;u<dx && u*w/dx<x+j.m_MCUWidth;++u){
                int a=u*w/dx-x;
                int i=(b/8)*128+(a/8)*64+(gallery.reduced?0:(b%8)*8+a%8);
                unsigned r=j.m_pMCUBufR[i],g=j.m_comps==1?r:j.m_pMCUBufG[i],blue=j.m_comps==1?r:j.m_pMCUBufB[i];
                pixels[(v+(height-dy)/2)*width+u+(width-dx)/2]=(r>>3)*2048+(g>>2)*32+(blue>>3);
            }
        }
        if((gallery.x+=j.m_MCUWidth)>=w){
            gallery.x=0;
            if((gallery.y+=j.m_MCUHeight)>=h)return 1;
        }
    }
    return 0;
}
static void gallery_tick(void){
    int index=player.index[1],page=index/GRID*GRID;
    if(player.full){
        if(player.busy==2){
            int result=decode_step(index,0);
            player.photo_ok=result>0;
            if(result)gallery.mode=player.busy=0;
        }
        return;
    }
    if(gallery.page!=page){reset_gallery();gallery.page=page;}
    for(int i=0;i<GRID;i++){
        int id=page+(index+i)%GRID;
        if(id>=disk.pics || gallery.status[id%GRID])continue;
        if(gallery.mode==2)id=gallery.id;
        int result=decode_step(id,1);
        if(result){gallery.crop[id%GRID]=gallery.dx<gallery.dy?gallery.dx:gallery.dy;gallery.status[id%GRID]=result;gallery.mode=0;}
        break;
    }
}

/* Local USB audio output. The phone sends only the selected audio stream
 * after a second OK. No remote file requests or commands are accepted. */
enum { START_MP3=1,START_PCM,AUDIO,LEVEL,PAUSE,RESUME,END,STOP };
static byte packet[8256] __attribute__((aligned(64)));
#ifndef UMS9117
static int (*receiver)(const byte *,unsigned);
void media_receiver(int (*cb)(const byte*,unsigned)){receiver=cb;}
#endif
static int send_audio(unsigned op,unsigned n){
#ifdef CLASSIC_STANDALONE
    extern int direct_audio(unsigned,const byte*,unsigned,unsigned,unsigned,unsigned);
    return direct_audio(op,packet+16,n,player.rate,player.channels,player.vol);
#endif
    /* Always terminate with a short bulk packet. */
    if(n>8192)return 0;
    unsigned len=16+n;
    if(!(len%64))packet[len++]=0;
    memcpy(packet,"RYAN",4);
    packet[4]=op;packet[5]=player.vol;packet[6]=player.channels;packet[7]=0;
    for(int i=0;i<4;i++){
        packet[8+i]=player.rate>>(8*i);packet[12+i]=n>>(8*i);
    }
#if defined(UMS9117) && CLASSIC_USB_ACK
    return usb_write(packet,len)==(int)len;
#elif !defined(UMS9117)
    return receiver && receiver(packet,len);
#else
    return 0;
#endif
}
#ifdef CLASSIC_STANDALONE
/* Store actual frame boundaries so VBR seeks never guess a byte offset. */
typedef struct {Reader reader; unsigned ms,frac,remain;} AudioMark;
static AudioMark marks[512];
static unsigned mark_count;
static struct {int dir,holding,scan;unsigned down,target,origin,base;} scrub;
static void remember_frame(void){
    if(mark_count && player.sent_ms<marks[mark_count-1].ms+2000)return;
    if(mark_count==512){
        for(int i=1;i<256;i++)marks[i]=marks[2*i];
        mark_count=256;
    }
    marks[mark_count++]=(AudioMark){stream,player.sent_ms,player.frac,player.remain};
}
static int reload_sector(void){
    return !(stream.pos%512)||!sector_read(data_lba(stream.c)+(stream.pos/512)%disk.spc,block);
}
#endif
static void stop_music(void){
#ifdef CLASSIC_STANDALONE
    memset(&scrub,0,sizeof scrub);
#endif
    if(player.playing)send_audio(STOP,0);
    player.playing=player.paused=player.confirm=0;
}
static unsigned music_rand(unsigned now){
    unsigned x=player.music_rng;
    if(!x)x=now^0xa511e9b3u^((unsigned)player.index[0]*2654435761u)^0x9e3779b9u;
    x^=x<<13;x^=x>>17;x^=x<<5;
    if(!x)x=0x2660cafeu;
    player.music_rng=x;
    return x;
}
static int music_pick_index(int dir,unsigned now){
    int n=disk.songs,cur=player.index[0];
    if(n<=1)return 0;
    if(player.shuffle)return (cur+1+(int)(music_rand(now)%(unsigned)(n-1)))%n;
    return (cur+n+(dir<0?-1:1))%n;
}
static void play_selected(rf_state_t *s);
static void music_skip(rf_state_t *s,int dir,int force_play){
    if(disk.songs<=0)return;
    int running=player.playing&&!player.paused;
    stop_music();
    player.index[0]=music_pick_index(dir,s->time_ms);
    player.skip_flash_dir=dir<0?-1:1;
    player.skip_flash_at=s->time_ms;
    player.skip_flash_seen=1;
    player.cover_wake=1;
    if(running||force_play)play_selected(s);
}
static int skip_audio(unsigned n){
    while(n){
        unsigned take=n>512?512:n;
        if(!media_read(packet+16,take))return 0;
        n-=take;
    }
    return 1;
}
static int audio_start(MediaFile *f){
    byte p[32];
    if(f->size>100*1024*1024)return 0;
    begin_read(f);
    if(!media_read(p,12))return 0;
    player.rate=player.channels=player.frac=player.elapsed=player.sent_ms=0;
    if(f->type==MP3){
        begin_read(f);
        if(!memcmp(p,"ID3",3)){
            unsigned skip=0;
            for(int i=6;i<=9;i++){if(p[i]&128)return 0;skip=skip*128+p[i];}
            if(skip>1024*1024||!skip_audio(skip+10+((p[3]==4 && (p[5]&16))?10:0)))return 0;
        }
        player.remain=f->size-stream.pos;
        return player.remain>=4;
    }
    if(memcmp(p,"RIFF",4)||memcmp(p+8,"WAVE",4))return 0;
    while(stream.pos<65536 && media_read(p,8)){
        unsigned size=le32(p+4);
        if(size>f->size-stream.pos)return 0;
        if(!memcmp(p,"data",4)){
            player.remain=size;
            return player.rate && size && !(size%(2*player.channels));
        }
        if(size>65536)return 0;
        if(!memcmp(p,"fmt ",4)){
            if(size<16||!media_read(p,16)||le16(p)!=1||le16(p+14)!=16)return 0;
            player.channels=le16(p+2);player.rate=le32(p+4);
            if(!player.channels||player.channels>2||player.rate<8000||player.rate>48000)return 0;
            size-=16;
        }
        if(!skip_audio(size+(size&1)))return 0;
    }
    return 0;
}
static int audio_chunk(int silent){
#ifdef CLASSIC_STANDALONE
    remember_frame();
#endif
    byte *p=packet+16;
    unsigned n=0,samples=0;
    if(player.channels){
        n=(player.rate/25)*player.channels*2;
        if(n>player.remain)n=player.remain;
        if(!media_read(p,n))return 0;
        samples=n/(2*player.channels);
    }else{
        if(player.remain<4||!media_read(p,4))return 0;
        if(player.remain==128 && !memcmp(p,"TAG",3)){player.remain=0;return 1;}
        unsigned ver=(p[1]>>3)&3,b=p[2]>>4,r=(p[2]>>2)&3;
        if(p[0]!=255||(p[1]&230)!=226||ver==1||b==0||b==15||r==3)return 0;
        static const unsigned rates[]={44100,48000,32000};
        static const unsigned kbps[2][15]={{0,8,16,24,32,40,48,56,64,80,96,112,128,144,160},
            {0,32,40,48,56,64,80,96,112,128,160,192,224,256,320}};
        player.rate=rates[r]>>(ver==3?0:ver==2?1:2);
        samples=ver==3?1152:576;
        n=(samples*125*kbps[ver==3][b])/player.rate+((p[2]>>1)&1);
        if(n<4||n>8192||n>player.remain||!media_read(p+4,n-4))return 0;
    }
    if(!silent && send_audio(AUDIO,n)==0)return -1;
    player.remain-=n;
    player.frac+=samples*1000;
    player.sent_ms+=player.frac/player.rate;
    player.frac%=player.rate;
    return 1;
}
static void music_error(int link){
#ifdef CLASSIC_STANDALONE
    if(link)send_audio(STOP,0);
#endif
    if(link)player.playing=0;
    stop_music();
#ifdef CLASSIC_STANDALONE
    extern const char *direct_audio_err(void);
    player.error=link?direct_audio_err():"Can't read this track";
#else
    player.error=link?"USB listener unavailable":"Can't read this track";
#endif
}
#ifdef CLASSIC_SCAN
extern int scan_radio(void);
extern unsigned nearby_count;
extern char nearby[6][18];
#ifdef CLASSIC_STANDALONE
extern int scan_state;
extern unsigned selected;
extern const char *bt_status;
extern void direct_key(int action);
#else
static int scan_state;
#endif
static unsigned scan_start;
#endif
static void playing_toast(rf_state_t *s){
    char msg[26]="Playing: ";
    rf_strcpy(msg+9,disk.song[player.index[0]].name,sizeof(msg)-9);
    show_toast(s,msg);
}

/* Each reader needs its own partially consumed SD sector. */
static void browse_photos(void){
    static Reader picture;
    static byte pic_sector[512],music_sector[512];
    Reader music=stream;
    memcpy(music_sector,block,512);
    stream=picture;
    memcpy(block,pic_sector,512);
    gallery_tick();
    picture=stream;
    memcpy(pic_sector,block,512);
    stream=music;
    memcpy(block,music_sector,512);
}
#ifdef CLASSIC_STANDALONE
static void scrub_tick(rf_state_t *s,int release){
    if(!scrub.dir)return;
    if(!mark_count){scrub.dir=0;return;}
    unsigned held=s->time_ms-scrub.down;
    int visible=s->view==RF_VIEW_APP && s->active_app==RF_APP_MUSIC && player.full && !s->cover_closed;
    if(!visible){
        if(!scrub.holding){scrub.dir=0;return;}
        release=1;
    }
    if(held<420){
        if(release){int d=scrub.dir;scrub.dir=0;music_skip(s,d,0);}
        return;
    }
    if(!scrub.holding){
        if(!player.paused && !send_audio(PAUSE,0)){music_error(1);return;}
        scrub.holding=1;scrub.origin=player.elapsed;
    }
    unsigned delta=1000+12*(held-420);
    scrub.target=scrub.dir>0?scrub.origin+delta:(delta>scrub.origin?0:scrub.origin-delta);
    s->last_input_ms=s->time_ms;
    if(!release)return;
    scrub.dir=scrub.holding=0;
    int i=mark_count-1;
    while(i>0 && marks[i].ms>scrub.target)i--;
    stream=marks[i].reader;player.remain=marks[i].remain;
    player.sent_ms=marks[i].ms;player.frac=marks[i].frac;
    if(!reload_sector()){music_error(0);return;}
    scrub.scan=1;
}
static void scrub_pump(unsigned now){
    /* Bound SD work per tick, even on long holds. */
    for(int i=0;i<24 && player.sent_ms<scrub.target && player.remain;i++){
        AudioMark prev={stream,player.sent_ms,player.frac,player.remain};
        if(audio_chunk(1)<=0){music_error(0);return;}
        if(!player.remain || player.sent_ms>scrub.target){
            stream=prev.reader;player.sent_ms=prev.ms;player.frac=prev.frac;player.remain=prev.remain;
            if(!reload_sector()){music_error(0);return;}
            break;
        }
        if(i==23 && player.sent_ms<scrub.target)return;
    }
    scrub.scan=0;
    player.elapsed=scrub.base=player.sent_ms;player.at=now;
    if(!send_audio(player.channels?START_PCM:START_MP3,0) ||
       (player.paused && !send_audio(PAUSE,0)))music_error(1);
}
#endif
static void ringer_close_audio(void){
    if(ringer.playing){send_audio(STOP,0);ringer.playing=ringer.mp3=0;}
}
void rf_ringer_start(rf_state_t *s,int source,uint32_t now_ms){
    if(s->ringer_active)return;
    stop_music();
    s->ringer_active=1;s->ringer_source=source;s->ringer_at=now_ms;
    if(source==RF_RING_SRC_SIDE_CLOSED)s->ringer_wake=1;
    ringer.playing=ringer.mp3=ringer.scan_tried=0;
    ringer.synth_pos=ringer.phase=ringer.sent_ms=ringer.pos=0;ringer.at=now_ms;ringer.error=NULL;
}
void rf_ringer_stop(rf_state_t *s){
    ringer_close_audio();
    s->ringer_active=0;s->ringer_source=RF_RING_NONE;s->ringer_wake=0;
}
void rf_ringer_lid_change(rf_state_t *s,int now_closed){
    if(!s->ringer_active)return;
    if(now_closed && s->ringer_source!=RF_RING_SRC_SIDE_CLOSED)rf_ringer_stop(s);
    else if(!now_closed && s->ringer_source==RF_RING_SRC_SIDE_CLOSED)rf_ringer_stop(s);
}
int rf_ringer_consume_wake(rf_state_t *s){
    int w=s->ringer_wake;s->ringer_wake=0;return w;
}
static void ringer_fill_synth(int16_t *dst,unsigned frames){
    /* Original pulsing high-treble alert chime (safe peak amplitude, no bass spikes). */
    static const unsigned short freqs[]={988,1319,1568,1319,1568,1976,0,0};
    for(unsigned i=0;i<frames;i++){
        unsigned pos=ringer.synth_pos++;
        unsigned slot=(pos/3000)%8; /* 125 ms per note at 24 kHz -> 1.0 s loop */
        unsigned local=pos%3000;
        unsigned f=freqs[slot];
        int s=0;
        if(f && local<2700){
            ringer.phase+=f;
            if(ringer.phase>=24000)ringer.phase-=24000;
            unsigned p=ringer.phase;
            int tri=p<12000?(int)p*2-12000:36000-(int)p*2;
            int env=local<200?(int)local*128/200:(2700-(int)local)*128/2500;
            s=(tri*env)/128;
            s=(s*13500)/12000;
        }else ringer.phase=0;
        dst[i]=(int16_t)s;
    }
}
static void ringer_tick(rf_state_t *s,unsigned now){
    if(!s->ringer_active){ringer_close_audio();return;}
    int saved_vol=player.vol;
    unsigned saved_rate=player.rate,saved_ch=player.channels;
    int vol=s->volume_100/15;
    if(vol<68)vol=76;
    if(vol>82)vol=82;
    if(!ringer.playing){
#ifndef CLASSIC_BUILTIN_RINGTONE
        /* Only auto-scan SD synchronously if no built-in MP3 is embedded; avoids
           SD LDO surge / multi-second freeze right as the cover alert wakes! */
        if(!disk.scanned && !ringer.scan_tried){
            ringer.scan_tried=1;
            start_scan();
            if(disk.scanned==0)for(int g=0;g<400 && !scan_step();g++){}
        }
#endif
        player.vol=vol;
        if(disk.ringtone_found && audio_start(&disk.ringtone) && send_audio(START_MP3,0)){
            ringer.playing=ringer.mp3=1;ringer.started_vol=vol;ringer.at=now;ringer.error=NULL;
        }else{
#ifdef CLASSIC_BUILTIN_RINGTONE
            extern const byte builtin_ringtone_mp3[],builtin_ringtone_end[];
            if((unsigned)(builtin_ringtone_end-builtin_ringtone_mp3)>=96u){
                player.rate=24000;player.channels=0;
                if(send_audio(START_MP3,0)){
                    ringer.playing=1;ringer.mp3=2;ringer.pos=0;ringer.started_vol=vol;ringer.at=now;ringer.error=NULL;
                }else{
                    extern const char *direct_audio_err(void);
                    ringer.error=direct_audio_err();
                    goto restore;
                }
            }else
#endif
            {
            player.rate=24000;player.channels=1;
            if(send_audio(START_PCM,0)){
                ringer.playing=1;ringer.mp3=0;ringer.started_vol=vol;ringer.at=now;ringer.sent_ms=0;ringer.error=NULL;
            }else{
#ifdef CLASSIC_STANDALONE
                extern const char *direct_audio_err(void);
                ringer.error=direct_audio_err();
#else
                ringer.error="Audio unavailable";
#endif
                goto restore;
            }
            }
        }
    }
    if(vol!=ringer.started_vol){
        ringer.started_vol=vol;player.vol=vol;
        send_audio(LEVEL,0);
    }
#ifdef CLASSIC_STANDALONE
    extern void direct_poll(void);
    extern int direct_audio_space(void);
    direct_poll();
    if(direct_audio_space()<0){
        extern const char *direct_audio_err(void);
        ringer.error=direct_audio_err();
        ringer_close_audio();
        goto restore;
    }
#endif
    player.vol=vol;
    if(ringer.mp3==1){
        for(int i=0;i<6 && ringer.playing;i++){
#ifdef CLASSIC_STANDALONE
            if(direct_audio_space()<8192)break;
#endif
            if(!player.remain){
                if(!audio_start(&disk.ringtone)){ringer.mp3=0;ringer_close_audio();break;}
            }
            int ok=audio_chunk(0);
            if(ok<=0){ringer.mp3=0;ringer_close_audio();break;}
#ifdef CLASSIC_STANDALONE
            direct_poll();
#endif
        }
#ifdef CLASSIC_BUILTIN_RINGTONE
    }else if(ringer.mp3==2){
        extern const byte builtin_ringtone_mp3[],builtin_ringtone_end[];
        unsigned total=(unsigned)(builtin_ringtone_end-builtin_ringtone_mp3);
        for(int i=0;i<8 && ringer.playing;i++){
#ifdef CLASSIC_STANDALONE
            if(direct_audio_space()<8192)break;
#endif
            if(ringer.pos+4>total)ringer.pos=0;
            const byte *f=builtin_ringtone_mp3+ringer.pos;
            unsigned fsize=96u+((f[2]>>1)&1u); /* MPEG-2 L3 24 kHz 32 kbps = 72*32000/24000 = 96 B */
            if(ringer.pos+fsize>total){ringer.pos=0;continue;}
            memcpy(packet+16,f,fsize);
            player.rate=24000;player.channels=0;
            if(!send_audio(AUDIO,fsize)){ringer_close_audio();break;}
            ringer.pos+=fsize;
#ifdef CLASSIC_STANDALONE
            direct_poll();
#endif
        }
#endif
    }else{
        unsigned dt=now-ringer.at;ringer.at=now;
        if(dt>80)dt=80;
        for(int i=0;i<4;i++){
#ifdef CLASSIC_STANDALONE
            if(direct_audio_space()<4096)break;
#endif
            if(ringer.sent_ms>(now-s->ringer_at)+240u)break;
            unsigned frames=480; /* 20 ms at 24 kHz mono */
            ringer_fill_synth((int16_t*)(packet+16),frames);
            player.rate=24000;player.channels=1;
            if(!send_audio(AUDIO,frames*2)){ringer_close_audio();break;}
            ringer.sent_ms+=20;
            (void)dt;
#ifdef CLASSIC_STANDALONE
            direct_poll();
#endif
        }
    }
restore:
    player.vol=saved_vol;player.rate=saved_rate;player.channels=saved_ch;
}
static void media_tick(rf_state_t *s,unsigned now){
#ifdef CLASSIC_STANDALONE
    static unsigned last_frame;
    if(s->view!=RF_VIEW_APP||s->active_app!=RF_APP_CAMERA){
        camera_close();camera_ready=0;
    }else if(camera_live&&now-last_frame>=90){
        last_frame=now;camera_check();
    }
#endif
#ifdef CLASSIC_SCAN
    if(s->view==RF_VIEW_APP && s->active_app==RF_APP_BT && !disk.scanned){
        start_scan();
        while(!scan_step()){}
    }
    if(scan_state==1){
        if(s->view!=RF_VIEW_APP || s->active_app!=RF_APP_BT)scan_state=0;
        else if(now-scan_start>=200)scan_state=scan_radio();
    }
#endif
    if(s->ringer_active){ringer_tick(s,now);return;}
    if(s->view!=RF_VIEW_APP || (s->active_app!=RF_APP_MUSIC && s->active_app!=RF_APP_PHOTOS)){
        player.full=player.busy=gallery.mode=0;
        if(!player.playing)return;
        goto pump;
    }
    if(s->active_app==RF_APP_MUSIC && player.playing){
        player.full=1;
        goto pump;
    }
    if(!disk.scanned && !player.busy){
        reset_gallery();
        player.index[0]=player.index[1]=0;
        start_scan();
        player.busy=1;
    }
    if(player.busy==1){
        if(!scan_step())return;
        player.busy=0;
    }
    if(s->active_app==RF_APP_PHOTOS){
        if(disk.pics)browse_photos();
    }else{
        gallery.mode=0;
    }
pump:
    if(!player.playing)return;
#ifdef CLASSIC_STANDALONE
    scrub_tick(s,0);
    if(!player.playing || scrub.holding)return;
    if(scrub.scan){scrub_pump(now);return;}
#endif
    unsigned dt=now-player.at;player.at=now;
    if(s->volume_100/15!=player.vol){
        player.vol=s->volume_100/15;
        if(!send_audio(LEVEL,0)){music_error(1);return;}
    }
    if(player.paused)return;
    if(dt>80)dt=80;
    player.elapsed+=dt;
#ifdef CLASSIC_STANDALONE
    extern void direct_poll(void);
    extern int direct_audio_space(void);
    extern unsigned direct_elapsed(unsigned,unsigned,int);
    direct_poll();
    if(direct_audio_space()<0){music_error(1);return;}
    player.elapsed=scrub.base+direct_elapsed(player.elapsed-scrub.base,player.sent_ms-scrub.base,!player.remain);
#endif
    for(int i=0;i<6 && player.remain && player.sent_ms<player.elapsed+400;++i){
#ifdef CLASSIC_STANDALONE
        int space=direct_audio_space();
        if(space<0){music_error(1);return;}
        if(space<8192)break;
#endif
        int ok=audio_chunk(0);
        if(ok<=0){music_error(ok<0);return;}
#ifdef CLASSIC_STANDALONE
        direct_poll();
#endif
    }
    if(!player.remain && player.elapsed>=player.sent_ms){
        unsigned played=player.sent_ms;
        send_audio(END,0);player.playing=0;
#ifdef CLASSIC_STANDALONE
        scrub.dir=0;
#endif
        if(played && disk.songs>1 && (player.shuffle || player.full || s->view!=RF_VIEW_APP || s->active_app!=RF_APP_MUSIC)){
            player.index[0]=music_pick_index(1,now);
            player.skip_flash_dir=1;
            player.skip_flash_at=now;
            player.skip_flash_seen=1;
            player.cover_wake=1;
            play_selected(s);
        }
    }
}
static void play_selected(rf_state_t *s){
    player.confirm=0;player.vol=s->volume_100/15;
    MediaFile *f=&disk.song[player.index[0]];
    if(!audio_start(f)){music_error(0);return;}
    if(!send_audio(f->type==MP3?START_MP3:START_PCM,0)){music_error(1);return;}
#ifdef CLASSIC_STANDALONE
    memset(&scrub,0,sizeof scrub);
    mark_count=0;remember_frame();
#endif
    player.playing=1;player.at=s->time_ms;
}
static void media_key(rf_state_t *s,int k){
    int pic=s->active_app==RF_APP_PHOTOS;
    int n=pic?disk.pics:disk.songs;
    int *index=&player.index[pic];
    player.error=NULL;
    if(s->active_app==RF_APP_RINGER){
        if(k==RF_KEY_OK){
            if(s->ringer_active)rf_ringer_stop(s);
            else rf_ringer_start(s,RF_RING_SRC_UI,s->time_ms);
        }else if(k==RF_KEY_RSOFT){
            if(s->ringer_active)rf_ringer_stop(s);
            else s->view=RF_VIEW_HOME;
        }else if(k==RF_KEY_LSOFT){
            rf_ringer_stop(s);
            disk.scanned=disk.songs=disk.pics=disk.ringtone_found=0;
            start_scan();
            if(disk.scanned==0)for(int g=0;g<400 && !scan_step();g++){}
            show_toast(s,disk.ringtone_found?"Loaded RINGTONE.MP3":"Using built-in chime");
        }
        return;
    }
    if(k==RF_KEY_RSOFT){
        if(player.confirm){player.confirm=0;return;}
        if(s->active_app==RF_APP_MUSIC && player.playing && !player.paused){
            s->view=RF_VIEW_HOME;
            player.full=0;
            playing_toast(s);
            return;
        }
        if(s->active_app==RF_APP_MUSIC)stop_music();
        player.busy=gallery.mode=0;
        if(player.full)player.full=0;else s->view=RF_VIEW_HOME;
        return;
    }
    if(s->active_app==RF_APP_CAMERA){
#ifdef CLASSIC_STANDALONE
        if(k==RF_KEY_HASH){
            static const unsigned char clockwise[4]={3,2,0,1};
            cam_flip=clockwise[cam_flip&3];
            camera_status=cam_flip_label();
            return;
        }
        if(k==RF_KEY_OK){
            if(camera_live&&camera_ready){
                camera_close();
                stop_music();
                camera_status=camera_save();
                reset_gallery();disk.scanned=0;
                player.index[0]=player.index[1]=0;
            }else camera_check();
        }
        if(k==RF_KEY_LSOFT)open_app(s,RF_APP_PHOTOS);
#else
        if(k==RF_KEY_OK)open_app(s,RF_APP_PHOTOS);
#endif
        return;
    }
    if(s->active_app==RF_APP_BT){
#ifdef CLASSIC_SCAN
#ifdef CLASSIC_STANDALONE
        if(scan_state>=2){
            if(k==RF_KEY_OK)direct_key(0);
            if(k==RF_KEY_LSOFT)direct_key(1);
            if(k==RF_KEY_UP || k==RF_KEY_DOWN)direct_key(k==RF_KEY_UP?2:3);
            return;
        }
#endif
        if(k==RF_KEY_OK && (scan_state==0 || scan_state==2 || scan_state==3)){scan_start=s->time_ms;scan_state=1;}
#endif
        return;
    }
    if(player.busy==1)return;
    if(!pic && k==RF_KEY_HASH){
        player.shuffle^=1;
        music_rand(s->time_ms);
        player.skip_flash_dir=2;
        player.skip_flash_at=s->time_ms;
        player.skip_flash_seen=1;
        player.cover_wake=1;
        return;
    }
#ifdef CLASSIC_STANDALONE
    if(!pic && player.full && n){
        if(scrub.holding || scrub.scan)return;
        if(k==RF_KEY_LSOFT){player.tape^=1;return;}
        if(k==RF_KEY_UP||k==RF_KEY_DOWN){
            int value=s->volume_100+(k==RF_KEY_UP?100:-100);
            s->volume_from=s->volume_100;
            s->volume_100=value<0?0:value>1500?1500:value;
            s->volume_anchor=s->volume_100;
            s->volume_width_from=256;
            s->volume_alpha_from=s->volume_visible?256:0;
            s->volume_changed=s->time_ms;
            s->volume_released=s->time_ms;
            s->volume_visible=1;
            player.cover_vol_start=player.cover_vol_at=s->time_ms;
            player.cover_vol_seen=1;
            return;
        }
        if(k==RF_KEY_LEFT||k==RF_KEY_RIGHT){
            int d=k==RF_KEY_LEFT?-1:1;
            if(!player.playing)music_skip(s,d,0);
            else if(!scrub.dir){scrub.dir=d;scrub.down=s->time_ms;}
            return;
        }
    }
#endif
    if(k==RF_KEY_LSOFT || (k==RF_KEY_OK && !n)){
        stop_music();player.full=player.busy=0;
        disk.scanned=disk.songs=disk.pics=0;
        return;
    }
    if(!n || !disk.scanned)return;
    if(k>=RF_KEY_UP&&k<=RF_KEY_RIGHT){
        if(!pic)stop_music();
        int delta=k==RF_KEY_UP||k==RF_KEY_LEFT?-1:1;
        if(pic && !player.full && n>3 && (k==RF_KEY_UP||k==RF_KEY_DOWN)){
            int next=*index+3*delta;
            if(next<0)next=*index+3*((n-1-*index)/3);
            if(next>=n)next=*index%3;
            *index=next;
            return;
        }
        if(!pic && !player.full && (k==RF_KEY_LEFT||k==RF_KEY_RIGHT))delta*=6;
        *index=(*index+n+delta%n)%n;
        if(player.full && pic)player.busy=2;
    }else if(k==RF_KEY_OK){
        if(!player.full){
            player.full=1;
            if(pic)player.busy=2;
#ifdef CLASSIC_STANDALONE
            else play_selected(s);
#endif
        }else if(pic)player.full=player.busy=gallery.mode=0;
        else if(player.playing){
            player.paused^=1;
            if(!send_audio(player.paused?PAUSE:RESUME,0))music_error(1);
        }
#ifndef CLASSIC_STANDALONE
        else if(!player.confirm)player.confirm=1;
#endif
        else {
            play_selected(s);
        }
    }
}
#ifndef UMS9117
int media_thumb(int i){return gallery.status[i%GRID];}
int media_count(int pic){return pic?disk.pics:disk.songs;}
int media_photo_ok(void){return player.photo_ok;}
int media_failed(void){return player.error!=NULL || disk.scanned<0;}
const char *media_first(void){return disk.song[0].name;}
#endif

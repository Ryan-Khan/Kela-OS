/* Both panels share the playback clock. Framed art + clean equalizer. */
/* Mirror the last eight measured PCM peaks on the two player panels. */
static void music_meter(uint16_t *fb,unsigned w,unsigned h,int x,int baseline,unsigned low,unsigned high){
#ifdef CLASSIC_STANDALONE
    extern unsigned audio_cursor,audio_peaks[16];
    if(!player.playing)return;
    for(unsigned i=0;i<8;i++){
        unsigned level=audio_peaks[(audio_cursor-8+i)&15];
        int n=player.paused?1:1+(int)(level>13?13:level);
        fill_rect(fb,w,h,x+i*3,baseline-n,2,n,low,238);
        fill_rect(fb,w,h,x+i*3,baseline-n,2,1,high,256);
    }
#endif
}
static void track_label(char *out,int width,unsigned ms){
    const char *name=disk.song[player.index[0]].name;
    int length=rf_strlen(name),offset=0;
    if(length>width){
        int step=(ms/260)%(length-width+12);
        offset=step<6?0:step-6;
        if(offset>length-width)offset=length-width;
    }
    rf_strcpy(out,name+offset,width+1);
}
static void tape_time(char *out){
    unsigned sec=player.playing?player.elapsed/1000:0;
#ifdef CLASSIC_STANDALONE
    if(scrub.holding || scrub.scan)sec=scrub.target/1000;
#endif
    rf_utoa_buf(sec/60,out,2,10);
    int n=rf_strlen(out);
    out[n]=':';rf_utoa_buf(sec%60,out+n+1,2,10);
}
/* Rounded-rect clipped sunset scene for both 240x320 card and 128x160 cover. */
static void sunset_box(uint16_t *fb,unsigned w,unsigned h,int x0,int y0,int bw,int bh,int rad,unsigned ms){
    static const unsigned sky[]={0x131433,0x251d52,0x432770,0x6e3386,0xa84388,0xde5c82,0xff8b76,0xffbf7a};
    static const int ridge[]={36,24,29,17,22,12,7,14,9,5,2,8,13,10,20,27,18,26,34,23,29};
    int cx=x0+bw/2, horizon=y0+(bh*63)/100, sun_r=bh/4;
    int sun_y=horizon-(sun_r/5);
    for(int dy=0;dy<bh;dy++){
        if(!(dy&7))service_pcm();
        int y=y0+dy;
        if((unsigned)y>=h)continue;
        int ry=dy<rad?rad-1-dy:(dy>=bh-rad?dy-(bh-rad):0);
        int band=(dy*8)/bh; if(band>7)band=7;
        unsigned base_col=dy<horizon-y0?sky[band]:0x121530;
        for(int dx=0;dx<bw;dx++){
            int x=x0+dx;
            if((unsigned)x>=w)continue;
            int rx=dx<rad?rad-1-dx:(dx>=bw-rad?dx-(bw-rad):0);
            if(rx && ry && rx*rx+ry*ry>rad*rad)continue;
            unsigned col=base_col;
            if(y<horizon){
                int sx=x-cx, sy=y-sun_y;
                if(sx*sx+sy*sy<=sun_r*sun_r){
                    int stripe=(y-sun_y+sun_r)/5;
                    if(y>sun_y && ((y-sun_y)%6)>=4 && stripe>1) col=sky[band];
                    else col=c_lerp(0xfff0aa,0xff8f78,dy*180/bh);
                }else if((((unsigned)dx*73856093u)^((unsigned)dy*19349663u))%211u==7u && dy<bh/2){
                    int tw=((ms/220+dx+dy)&3)*40+135;
                    col=c_lerp(col,0xfff6d2,tw);
                }
                int t=(dx*160)/bw; int k=t/8; if(k>19)k=19;
                int rh=(ridge[k]+(ridge[k+1]-ridge[k])*(t%8)/8)*bh/92;
                if(horizon-y<=rh){
                    col=(horizon-y<=rh/2+(dx&1))?0x181533:0x3e2259;
                }
            }else{
                int row=y-horizon;
                int sh=row/2;
                int drift=((int)((ms/120)+row*5)%9)-4;
                int half=(sun_r*9)/10-sh*2;
                if(half>2 && (row%3)!=2 && x>=cx-half+drift && x<=cx+half+drift){
                    col=row<bh/9?0xff9d7d:0xd95f92;
                }else if(row<bh/5 && (row%4)==1){
                    int wx=(dx+(int)(ms/140)+row*3)%28;
                    if(wx<6)col=0x5c3f8d;
                }
            }
            fb[y*w+x]=c565(col);
        }
    }
    stroke_rrect(fb,w,h,x0,y0,bw,bh,rad,0xffffff,56);
}
static void draw_cassette(uint16_t *fb,unsigned w,unsigned h,int x,int y,int cw,int ch,
                          unsigned ink,unsigned panel,unsigned mint,unsigned accent,unsigned ms,unsigned pos,int compact){
    fill_rrect(fb,w,h,x,y,cw,ch,compact?8:11,panel,256);
    stroke_rrect(fb,w,h,x,y,cw,ch,compact?8:11,mint,150);
    int pad=compact?5:7, lh=compact?(ch*62)/100:68;
    fill_rrect(fb,w,h,x+pad,y+pad,cw-2*pad,lh,compact?5:6,0xfff0d4,256);
    if(!compact){
        draw_text_sm(fb,w,h,x+16,y+13,"SIDE A",ink);
        const char *fmt=disk.song[player.index[0]].type==MP3?"MP3":"WAV";
        draw_text_sm_c(fb,w,h,x+cw/2,y+13,fmt,ink);
        char num[8]; rf_utoa_buf(player.index[0]+1,num,2,10);
        draw_text_sm(fb,w,h,x+cw-28,y+13,num,ink);
        for(int i=0;i<3;i++)fill_rect(fb,w,h,x+pad,y+29+i*11,cw-2*pad,11,i==0?accent:i==1?0xffb968:mint,256);
    }else{
        int sh=(lh-10)/3; if(sh<10)sh=10;
        for(int i=0;i<3;i++)fill_rect(fb,w,h,x+pad,y+pad+5+i*sh,cw-2*pad,sh,i==0?accent:i==1?0xffb968:mint,256);
    }
    int wx=x+(compact?12:30), wy=y+(compact?(pad+(lh-30)/2):25), ww=cw-(compact?24:60), wh=compact?30:46;
    fill_rrect(fb,w,h,wx,wy,ww,wh,wh/2,ink,256);
    if(!compact){
        fill_rrect(fb,w,h,x+cw/2-22,wy+15,44,16,4,panel,256);
        fill_rect(fb,w,h,x+cw/2-19+(pos*32)/192,wy+17,5,12,mint,256);
    }
    static const int orbit[]={0,5,9,12,13,12,9,5,0,-5,-9,-12,-13,-12,-9,-5};
    int r_out=compact?11:18, r_hub=compact?4:7, r_sp=compact?7:13;
    for(int j=0;j<2;j++){
        int rx=wx+(compact?17+j*(ww-34):24+j*(ww-48)), ry=wy+wh/2;
        fill_circle(fb,w,h,rx,ry,r_out,j?accent:mint,256);
        fill_circle(fb,w,h,rx,ry,r_out-3,ink,256);
        fill_circle(fb,w,h,rx,ry,r_hub,0xfff0d4,256);
        fill_circle(fb,w,h,rx,ry,compact?2:4,ink,256);
        for(int i=0;i<4;i++){
            int ph=((ms/105)+4*i)&15;
            fill_circle(fb,w,h,rx+(orbit[ph]*r_sp)/13,ry+(orbit[(ph+4)&15]*r_sp)/13,compact?1:2,0xfff0d4,256);
        }
    }
    int bx=x+(compact?22:48), by=y+ch-(compact?13:18), bw=cw-(compact?44:96);
    fill_rrect(fb,w,h,bx,by,bw,compact?9:13,5,ink,256);
    for(int i=0;i<(compact?5:9);i++)fill_rect(fb,w,h,bx+(compact?9+i*10:12+i*9),by+(compact?3:4),2,compact?3:5,panel,256);
}
static void draw_cover_bat_tiny(const rf_state_t *s,uint16_t *fb,unsigned w,unsigned h,int bx,int by){
    const rf_battery_t *b=&s->battery;
    if(!b->valid && !b->raw && !b->usb_online)return;
    int pow=b->charging||b->usb_online;
    uint32_t col=pow?0x58ffae:!b->valid?0xa7d6d2:b->percent<=15?0xff746f:0xffffff;
    stroke_rrect(fb,w,h,bx,by,14,9,2,col,256);
    fill_rect(fb,w,h,bx+15,by+3,1,3,col,220);
    if(b->valid&&b->percent>0){
        int px=(b->percent*10+50)/100;
        fill_rect(fb,w,h,bx+2,by+2,px?px:1,5,col,256);
    }else if(pow){
        fill_rect(fb,w,h,bx+3,by+3,8,3,col,230);
    }else{
        fill_rect(fb,w,h,bx+4,by+4,6,1,col,180);
    }
}
static void cover_win95_bevel(uint16_t *fb,unsigned w,unsigned h,int x,int y,int bw,int bh,int sunken,unsigned fill){
    fill_rect(fb,w,h,x,y,bw,bh,fill,256);
    unsigned tl=sunken?0x556272:0xffffff;
    unsigned br=sunken?0xffffff:0x4a5566;
    fill_rect(fb,w,h,x,y,bw,1,tl,235);
    fill_rect(fb,w,h,x,y,1,bh,tl,235);
    fill_rect(fb,w,h,x,y+bh-1,bw,1,br,235);
    fill_rect(fb,w,h,x+bw-1,y,1,bh,br,235);
}
static int tape_ease(unsigned age,unsigned start,unsigned dur){
    if(age<=start)return 0;
    if(age>=start+dur)return 256;
    unsigned p=((age-start)*256u)/dur;
    return (int)((p*p*(768u-2*p)+32768u)>>16);
}
static inline uint16_t tape_mix565(uint16_t x,uint16_t y,unsigned a){
    unsigned r=((x>>11)*(256-a)+(y>>11)*a+128)>>8;
    unsigned g=(((x>>5)&63)*(256-a)+((y>>5)&63)*a+128)>>8;
    unsigned b=((x&31)*(256-a)+(y&31)*a+128)>>8;
    return (uint16_t)((r<<11)|(g<<5)|b);
}
static void draw_cover_toast(uint16_t *fb,unsigned w,unsigned h,int cy,int alpha,const char *txt,
                             unsigned bg,unsigned accent,unsigned fg){
    int tw=rf_strlen(txt)*FONT_SM_W+18;
    if(tw<66)tw=66;
    if(tw>108)tw=108;
    int tx=(int)w/2-tw/2,th=17,ty=cy-th/2;
    fill_rect(fb,w,h,tx+2,ty+2,tw,th,0x000000,(alpha*110)>>8);
    for(int j=0;j<th;j++)for(int i=0;i<tw;i++){
        int px=tx+i,py=ty+j;
        if((unsigned)px>=w||(unsigned)py>=h)continue;
        fb[py*w+px]=tape_mix565(fb[py*w+px],c565(bg),(unsigned)alpha);
    }
    fill_rect(fb,w,h,tx,ty,tw,1,0xffffff,(alpha*240)>>8);
    fill_rect(fb,w,h,tx,ty,1,th,0xffffff,(alpha*240)>>8);
    fill_rect(fb,w,h,tx,ty+th-1,tw,1,0x2a3646,(alpha*240)>>8);
    fill_rect(fb,w,h,tx+tw-1,ty,1,th,0x2a3646,(alpha*240)>>8);
    fill_rect(fb,w,h,tx+2,ty+2,3,th-4,accent,(alpha*255)>>8);
    if(alpha>90)draw_text_sm_c(fb,w,h,64+1,ty+5,txt,fg);
}
static void cover_bar(rf_state_t *s,uint16_t *fb,unsigned w,unsigned h,const char *hm,const char *tag,int paused,int active){
    int g=s->green_lcd;
    unsigned title_l=g?0x185240:0x0c2461;
    unsigned title_r=g?0x328564:0x1f6fd0;
    int left=active?13:6,top=active?15:6,bw=active?102:116;
    /* Win95 + macOS micro titlebar: traffic lights + clock + LIVE + battery */
    fill_rect(fb,w,h,left,top,bw,14,title_l,256);
    for(int x=0;x<bw;x++){
        unsigned c=c_lerp(title_l,title_r,(x*256)/bw);
        fill_rect(fb,w,h,left+x,top,1,14,c,256);
    }
    fill_rect(fb,w,h,left,top,bw,6,0xffffff,34);
    fill_rect(fb,w,h,left,top+13,bw,1,0x071226,160);
    static const unsigned tdot[3]={0xff5f56,0xffbd2e,0x27c93f};
    for(int i=0;i<3;i++)fill_circle(fb,w,h,left+5-active+i*(6-active),top+7,2,tdot[i],256);
    draw_text_sm(fb,w,h,30+4*active,top+3,hm,0xffffff);
    unsigned accent=paused?0xffd166:g?0x8ef0a8:0x66f0d0;
    int pulse=active&&!paused&&!s->reduced&&((s->time_ms/380)&1);
    if(pulse) fill_circle(fb,w,h,left+5-active+2*(6-active),top+7,2,g?0xffc970:0xff7ea8,256);
    draw_text_sm(fb,w,h,70-active,top+3,tag,accent);
    draw_cover_bat_tiny(s,fb,w,h,102-6*active,top+2);
}
static void cover_frame(rf_state_t *s,uint16_t *fb,unsigned w,unsigned h){
    unsigned desk=s->green_lcd?0x0d362c:0x007e81,win=s->green_lcd?0xc7dbc9:0xcfd7e0;
    /* Classic Win95 Teal / Pine desktop behind the mini player window */
    fill_rect(fb,w,h,0,0,w,h,desk,256);
    /* Outer Win95 beveled window frame with soft drop shadow */
    fill_rect(fb,w,h,12,14,108,136,0x000000,90);
    cover_win95_bevel(fb,w,h,10,12,108,136,0,win);
    fill_rect(fb,w,h,11,13,106,1,0xffffff,245);
    fill_rect(fb,w,h,11,13,1,134,0xffffff,245);
    fill_rect(fb,w,h,10,147,108,1,0x1d2938,230);
    fill_rect(fb,w,h,117,12,1,136,0x1d2938,230);
}
static void cover_volume_popup(rf_state_t *s,uint16_t *fb,unsigned w,unsigned h){
    unsigned title_l=s->green_lcd?0x185240:0x0c2461,title_r=s->green_lcd?0x328564:0x1f6fd0;
    int g=s->green_lcd;
    unsigned win=g?0xc7dbc9:0xcfd7e0;
    unsigned well=g?0x061b18:0x071224;
    unsigned mint=g?0x8ef0a8:0x66f0d0;
    unsigned pink=g?0xffc970:0xff7ea8;
    unsigned now=s->time_ms;

    if(player.cover_vol_seen && now-player.cover_vol_at<1400u){
        unsigned age=now-player.cover_vol_at;
        unsigned since=now-player.cover_vol_start;
        int va=s->reduced?256:(since<120u?64+3*tape_ease(since,0,120)/4:age>1100u?256-tape_ease(age,1100,300):256);
        if(va>10){

            int slide=s->reduced?0:((256-va)*10+128)>>8;
            int vx=15,vw=98,vh=39,vy=50+slide;
            fill_rect(fb,w,h,vx+2,vy+2,vw,vh,0x000000,(va*115)>>8);
            for(int j=0;j<vh;j++)for(int i=0;i<vw;i++){
                int px=vx+i,py=vy+j;
                if((unsigned)px>=w||(unsigned)py>=h)continue;
                fb[py*w+px]=tape_mix565(fb[py*w+px],c565(win),(unsigned)((va*248)>>8));
            }
            fill_rect(fb,w,h,vx,vy,vw,1,0xffffff,(va*245)>>8);
            fill_rect(fb,w,h,vx,vy,1,vh,0xffffff,(va*245)>>8);
            fill_rect(fb,w,h,vx,vy+vh-1,vw,1,0x2a3646,(va*245)>>8);
            fill_rect(fb,w,h,vx+vw-1,vy,1,vh,0x2a3646,(va*245)>>8);
            /* Mini blue title stripe */
            for(int x=0;x<vw-4;x++)
                fill_rect(fb,w,h,vx+2+x,vy+2,1,11,c_lerp(title_l,title_r,(x*256)/(vw-4)),va);
            int level=volume_level(s),step=(level+50)/100;
            char vbuf[12];
            if(step<=0)rf_strcpy(vbuf,"MUTE",sizeof vbuf);
            else{vbuf[0]='V';vbuf[1]='O';vbuf[2]='L';vbuf[3]=' ';rf_utoa_buf((unsigned)step,vbuf+4,0,10);}
            draw_text_sm(fb,w,h,vx+5,vy+4,vbuf,0xffffff);
            char pct[8];
            rf_utoa_buf((unsigned)((level+7)/15),pct,0,10);
            int pl=rf_strlen(pct);pct[pl++]='%';pct[pl]=0;
            draw_text_sm(fb,w,h,vx+vw-5-pl*FONT_SM_W,vy+4,pct,mint);
            cover_win95_bevel(fb,w,h,vx+7,vy+20,vw-14,11,1,well);
            /* Preserve the 15 retro blocks, blending the advancing edge. */
            for(int i=0;i<15;i++){
                int x=vx+12+i*5, amount=level-i*100;
                unsigned color=i>=12?pink:i>=8?0xffe084:mint;
                if(amount<100)fill_rect(fb,w,h,x,vy+25,4,2,g?0x183c32:0x1b3048,va);
                if(amount<=0)continue;
                int pixels=(amount>=100?100:amount)*4;
                if(pixels>=100)fill_rect(fb,w,h,x,vy+22,pixels/100,7,color,va);
                if(pixels%100)fill_rect(fb,w,h,x+pixels/100,vy+22,1,7,color,va*(pixels%100)/100);
            }
        }
    }
}
static void music_cover(rf_state_t *s,uint16_t *fb,unsigned w,unsigned h,const char *hm){
    unsigned title_l=s->green_lcd?0x185240:0x0c2461,title_r=s->green_lcd?0x328564:0x1f6fd0;
    int g=s->green_lcd;
    unsigned win=g?0xc7dbc9:0xcfd7e0;
    unsigned well=g?0x061b18:0x071224;
    unsigned mint=g?0x8ef0a8:0x66f0d0;
    unsigned pink=g?0xffc970:0xff7ea8;
    unsigned ink=g?0x0d2b22:0x0c1e38;
    unsigned ms=s->reduced?0:player.elapsed;
    unsigned now=s->time_ms;
    unsigned pos=player.playing&&stream.size?(stream.pos/128)*108/(stream.size/128+1):0;
    cover_frame(s,fb,w,h);
    cover_bar(s,fb,w,h,hm,player.paused?"PAUS":"LIVE",player.paused,1);
    /* Spacious sunken Win95 display bezel framing the Sunset or Cassette artwork */
    cover_win95_bevel(fb,w,h,15,32,98,68,1,well);
    if(!player.tape) sunset_box(fb,w,h,16,33,96,66,2,ms);
    else draw_cassette(fb,w,h,16,33,96,66,well,g?0x0f322a:0x11223a,mint,pink,ms,pos,1);
    if(!s->reduced){
        fill_rrect(fb,w,h,19,77,29,19,4,0x061226,195);
        music_meter(fb,w,h,22,94,mint,pink);
    }
    int toast_show=player.skip_flash_seen && player.skip_flash_dir && (now-player.skip_flash_at<1150u);
    /* Clean Win95 track title directly on the chassis (no EQ clutter) */
    char title[24],elapsed[16];
    track_label(title,20,ms);
    tape_time(elapsed);
    int title_x=64-rf_strlen(title)*5/2;
    for(const unsigned char *sng=(const unsigned char*)title;*sng;sng++,title_x+=5){
        unsigned ch=*sng<32||*sng>126?'?':*sng;
        const uint8_t *glyph=font_sm_bits[ch-32];
        for(int y=0;y<FONT_SM_H;y++)for(int x=0;x<5;x++)
            if(glyph[y]&(128>>x))px_set(fb,w,h,title_x+x,104+y*9/10,c565(ink));
    }
    /* Sunken Win95 scrub bar + raised beveled slider thumb */
    cover_win95_bevel(fb,w,h,14,117,100,5,1,g?0x112b23:0x13243b);
    if(pos>2)fill_rect(fb,w,h,15,118,(int)pos*98/108,3,g?0x39a975:0x1f6fd0,256);
    int tx=12+(int)pos*98/108;
    if(tx>108)tx=108;
    cover_win95_bevel(fb,w,h,tx,116,6,7,0,win);
    /* Bottom status chips: sunken time counter left + SHUF center + format badge right */
    cover_win95_bevel(fb,w,h,14,129,39,12,1,g?0xdcead9:0xe4e9ef);
    draw_text_sm_c(fb,w,h,33,131,elapsed,ink);
    if(!player.shuffle){
        char num[12];rf_utoa_buf(player.index[0]+1,num,2,10);
        draw_text_sm_c(fb,w,h,68,131,num,ink);
    }else{
        cover_win95_bevel(fb,w,h,54,129,28,12,0,g?0xb2dec0:0xdbe4ef);
        draw_text_sm_c(fb,w,h,68,131,"SHUF",ink);
    }
    cover_win95_bevel(fb,w,h,84,129,30,12,0,win);
    draw_text_sm_c(fb,w,h,99,131,disk.song[player.index[0]].type==MP3?"MP3":"WAV",ink);
    /* Tiny Win95 Volume dialog pop-up on closed-flap Vol+ / Vol- press */
    int vol_show=player.cover_vol_seen && now-player.cover_vol_at<1400u;
    /* Crisp Win95 Skip / Shuffle toast dialog */
    if(toast_show){
        unsigned age=now-player.skip_flash_at;
        int sa=s->reduced?256:(age<120u?tape_ease(age,0,120):age>880u?256-tape_ease(age,880,270):256);
        if(sa>12){
            const char *txt=player.skip_flash_dir==1?">> NEXT":
                player.skip_flash_dir==-1?"<< PREV":
                player.shuffle?"SHUF ON":"SHUF OFF";
            int cy=vol_show?36:66;
            draw_cover_toast(fb,w,h,cy,sa,txt,win,player.skip_flash_dir==2?title_r:pink,ink);
        }
    }
}

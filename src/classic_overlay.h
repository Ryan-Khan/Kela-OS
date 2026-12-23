/* Main display overlays for Classic. All time values are in milliseconds. */
#pragma once

/* Hand-lettered ry@n <3. The @ and descender have extra vertical space. */
static void boot_signature(uint16_t *fb, unsigned w, unsigned h, int y) {
    static const struct { int x, width; uint8_t rows[9]; } glyphs[] = {
        {  0,5,{ 0, 0,27,31,24,24,24, 0, 0}},
        {  6,5,{ 0, 0,27,27,27,27,15, 3,30}},
        { 12,7,{62,65,93,85,85,95,64,62, 0}},
        { 20,5,{ 0, 0,30,27,27,27,27, 0, 0}},
        { 28,5,{ 0, 3, 6,12,24,12, 6, 3, 0}},
        { 34,5,{ 0,30, 3, 3,14, 3, 3,30, 0}}
    };
    for (int shadow=1; shadow>=0; --shadow) {
        for (int k=0;k<6;k++) for (int j=0;j<9;j++) {
            const int width=glyphs[k].width;
            for (int i=0;i<width;i++) if (glyphs[k].rows[j] & (1<<(width-1-i))) {
                unsigned col=k<4 ? 0xfff8e6 : 0xff88ad;
                fill_rect(fb,w,h,62+3*(glyphs[k].x+i),y+3*j+shadow*3,3,3,
                          shadow?0x06152b:col,256);
            }
        }
    }
}

/* Pre-quantize a small radial ramp instead of recomputing RGB at each pixel.
   The two adjacent shades break up visible bands on a 16-bit panel. */
static void night_sky(uint16_t *fb, unsigned w, unsigned h) {
    uint16_t ramp[2][256];
    for (int k=0;k<256;k++) {
        int t=256-k;
        int a=(t*t)>>8;
        unsigned col=c_lerp(0x0b1028,0x006670,a);
        if (a>136) col=c_lerp(col,0x158e8b,(a-136)*2);
        ramp[0][k]=c565(col);
        ramp[1][k]=c565(col+0x040204);
    }
    for (int y=0;y<(int)h;y++) {
        int dy=y-125, v=dy*dy;
        for (int x=0;x<(int)w;x++) {
            int dx=x-120, k=(v+dx*dx)>>7;
            fb[y*w+x]=ramp[(x^y)&1][k>255?255:k];
        }
    }
}

static void starlight(uint16_t *fb,unsigned w,unsigned h,unsigned t,int lift) {
    static const uint8_t stars[][3]={
        {24,88,2},{39,174,1},{61,57,3},{95,39,1},{138,59,1},
        {204,42,2},{215,132,1},{184,160,3},{56,211,1},{172,236,1},
        {23,245,1},{216,211,2},{53,113,2},{96,235,1},{153,178,1}
    };
    for (unsigned i=0;i<sizeof(stars)/sizeof(*stars);i++) {
        int p=pulse_wave(t+i*349,1250);
        int x=stars[i][0],y=stars[i][1]-lift/2;
        unsigned c=c_lerp(0x326985,(i%3)==0?0xffda99:0xd5fff9,p);
        int r=(stars[i][2]*p+104)>>8;
        if (stars[i][2]==3) r++;
        sparkle(fb,w,h,x,y,r,c);
    }
}

/* An ascending six-colour ribbon. Draw the steps on a shared pixel grid. */
static void spectrum(uint16_t *fb,unsigned w,unsigned h,unsigned t,int lift) {
    static const unsigned stripes[]={0xff738a,0xffad57,0xffe683,0x62e7aa,0x63bfff,0xaf95ff};
    int head=(smoothstep_ms(t,30,550)*61)>>8;
    for (int i=0;i<head;i++) {
        int x=29+3*i, y=143-3*((i*5+3)/12)-lift;
        for (int j=0;j<6;j++) {
            int d=i<30?i:60-i;
            if (d<((j*7+3)%5) || (d<7 && (i+2*j)%5==0)) continue;
            fill_rect(fb,w,h,x,y+j*3,3,3,stripes[j],(d<8)?64+d*24:256);
        }
    }
}

static void boot_mac(uint16_t *fb,unsigned w,unsigned h,unsigned t,int lift) {
    /* A three-pixel grid for the case, recessed glass, feet and drive. */
    const unsigned ink=0x090f26;
    int y=81-lift;
    int wink=(t>=746 && t<972);
    #define BLOCK(x,row,a,b,c) fill_rect(fb,w,h,75+3*(x),y+3*(row),3*(a),3*(b),c,256)
    /* Rear shell and base */
    BLOCK(4,23,22,6,ink);
    BLOCK(5,24,20,4,0x777494);
    BLOCK(5,27,18,1,0xc1bad1);
    BLOCK(5,26,18,1,0x9995b8);
    BLOCK(2,0,23,26,ink);
    BLOCK(1,1,26,24,ink);
    BLOCK(0,2,29,22,ink);
    BLOCK(28,3,2,20,ink);
    BLOCK(24,2,3,22,0x9c92b1);
    BLOCK(26,3,2,20,0x827a9d);
    BLOCK(28,4,1,18,0x514e75);
    for (int j=0;j<4;j++) BLOCK(27,14+j*2,1,1,0x393858);
    /* Front bevel */
    BLOCK(2,1,23,24,0x9692b1);
    BLOCK(1,2,25,22,0xc7c2dc);
    BLOCK(2,1,22,23,0xfffae6);
    BLOCK(1,2,24,21,0xfffae6);
    BLOCK(2,2,23,21,0xe4deea);
    BLOCK(2,23,22,1,0xb8b3cd);
    BLOCK(25,3,1,20,0xaca7c3);
    BLOCK(3,3,20,16,0x9993b0);
    BLOCK(4,4,19,15,0xfff9e5);
    BLOCK(4,4,18,14,ink);
    BLOCK(5,5,16,12,0x102842);
    BLOCK(6,5,14,1,0x24415a);
    BLOCK(5,6,16,2,0x19344e);
    BLOCK(5,15,16,1,0x0e203b);
    BLOCK(5,16,16,1,0x0a1833);
    BLOCK(6,6,2,1,0x83b3bd);
    BLOCK(5,7,1,1,0x83b3bd);
    /* Face */
    BLOCK(9,9,2,3,0xb1ffec);
    if (wink) {
        BLOCK(15,10,3,1,0xb1ffec);
        BLOCK(16,9,1,1,0xb1ffec);
    } else BLOCK(15,9,2,3,0xb1ffec);
    BLOCK(7,12,2,1,0xff90ab);
    BLOCK(17,12,2,1,0xff90ab);
    BLOCK(10,13,1,1,0xb1ffec);
    BLOCK(15,13,1,1,0xb1ffec);
    BLOCK(11,14,4,1,0xb1ffec);
    /* Drive slot and two-tone power LED */
    BLOCK(15,21,7,1,0xfffcf2);
    BLOCK(15,20,7,1,0x28233e);
    BLOCK(4,20,2,2,0x128185);
    BLOCK(4,20,2,1,0x69f0b7);
    #undef BLOCK
    /* A floating pixel heart arrives just ahead of the wink. */
    static const uint8_t heart[]={54,127,127,127,62,28,8};
    int p=smoothstep_ms(t,460,250);
    int hy=y-15+((256-p)*20>>8)-(smoothstep_ms(t,800,400)*4>>8);
    for(int j=0;j<7;j++) for(int i=0;i<7;i++) {
        if(!(heart[j]&(64>>i))) continue;
        unsigned col=(j==1 && i==1)?0xfff2ed:j>=4?0xf5477b:0xff719b;
        fill_rect(fb,w,h,162+3*i,hy+3*j,3,3,col,p);
    }
}

static inline uint16_t mix565(uint16_t x,uint16_t y,unsigned a) {
    /* Round to the nearest component level for a gentle RGB565 dissolve. */
    unsigned r=((x>>11)*(256-a)+(y>>11)*a+128)>>8;
    unsigned g=(((x>>5)&63)*(256-a)+((y>>5)&63)*a+128)>>8;
    unsigned b=((x&31)*(256-a)+(y&31)*a+128)>>8;
    return (uint16_t)((r<<11)|(g<<5)|b);
}

/* A short overlap prevents a blank frame. The two foregrounds are never
   fully visible together. The final frame is the actual live lock screen. */
static uint16_t anim_fb[240*320];
static void draw_boot(rf_state_t *s,uint16_t *fb,unsigned w,unsigned h) {
    uint16_t *lock=anim_fb;
    unsigned now=s->time_ms-s->boot_at;
    unsigned t=s->reduced?1100:now;
    int reveal=smoothstep_ms(now,BOOT_MS-420,420);
    int leave=smoothstep_ms(now,BOOT_MS-590,355);
    if (leave<256) {
        int lift=(smoothstep_ms(t,0,380)*13>>8)-13+
                 (smoothstep_ms(t,510,290)*4>>8)-(smoothstep_ms(t,800,320)*4>>8);
        int rise=s->reduced?0:(leave*16+128)>>8;
        night_sky(fb,w,h);
        starlight(fb,w,h,t,rise);
        spectrum(fb,w,h,t,rise);
        boot_mac(fb,w,h,t,lift+rise);
        boot_signature(fb,w,h,190+((256-smoothstep_ms(t,0,385))*8>>8)-rise);
        int bar=smoothstep_ms(t,0,1110)*104;
        fill_rrect(fb,w,h,68,255-rise,104,4,2,0xa4d9eb,72);
        fill_rrect(fb,w,h,68,255-rise,(bar+128)>>8,4,2,0xe2fffa,256);
        draw_banana(fb,w,h,88,272-rise,0);
        draw_text_sm(fb,w,h,109,276-rise,"KELA OS",0xffe484);
        if (!leave) return;
    }
    unsigned bg=s->green_lcd?0x092d28:0x008183;
    uint16_t base=c565(bg);
    int dy=s->reduced?0:((256-reveal)*13+128)>>8;
    if (now>BOOT_MS-420) {
        fill_rect(lock,w,h,0,0,w,h,bg,256);
        draw_topbar(s,lock,w,h);
        draw_lock_screen(s,lock,w,h);
    }
    for (unsigned y=0;y<h;y++) {
        /* Bring in the clock first, then the lower controls. */
        int visible=s->reduced?reveal:smoothstep_ms(now,BOOT_MS-420+y/4,335);
        unsigned src=(y<(unsigned)dy?0:y-dy)*w;
        for (unsigned x=0;x<w;x++) {
            uint16_t c=leave>=256?base:mix565(fb[y*w+x],base,leave);
            if (visible) c=mix565(c,lock[src+x],visible);
            fb[y*w+x]=c;
        }
    }
}

/* Matching smooth boot screen for the 128x160 outer cover when flap is closed. */
static void cover_night_sky(uint16_t *fb, unsigned w, unsigned h) {
    uint16_t ramp[2][256];
    for (int k=0;k<256;k++) {
        int t=256-k, a=(t*t)>>8;
        unsigned col=c_lerp(0x0b1028,0x006670,a);
        if (a>136) col=c_lerp(col,0x158e8b,(a-136)*2);
        ramp[0][k]=c565(col);
        ramp[1][k]=c565(col+0x040204);
    }
    for (int y=0;y<(int)h;y++) {
        int dy=y-62, v=dy*dy;
        for (int x=0;x<(int)w;x++) {
            int dx=x-64, k=(v+dx*dx)>>5;
            fb[y*w+x]=ramp[(x^y)&1][k>255?255:k];
        }
    }
}

static void cover_boot_mac(uint16_t *fb, unsigned w, unsigned h, unsigned t, int lift) {
    const unsigned ink=0x090f26;
    int y=32-lift, wink=(t>=746 && t<972);
    #define CBLK(x,row,a,b,c) fill_rect(fb,w,h,35+2*(x),y+2*(row),2*(a),2*(b),c,256)
    CBLK(4,23,22,6,ink); CBLK(5,24,20,4,0x777494);
    CBLK(5,27,18,1,0xc1bad1); CBLK(5,26,18,1,0x9995b8);
    CBLK(2,0,23,26,ink); CBLK(1,1,26,24,ink); CBLK(0,2,29,22,ink); CBLK(28,3,2,20,ink);
    CBLK(24,2,3,22,0x9c92b1); CBLK(26,3,2,20,0x827a9d); CBLK(28,4,1,18,0x514e75);
    for (int j=0;j<4;j++) CBLK(27,14+j*2,1,1,0x393858);
    CBLK(2,1,23,24,0x9692b1); CBLK(1,2,25,22,0xc7c2dc);
    CBLK(2,1,22,23,0xfffae6); CBLK(1,2,24,21,0xfffae6);
    CBLK(2,2,23,21,0xe4deea); CBLK(2,23,22,1,0xb8b3cd); CBLK(25,3,1,20,0xaca7c3);
    CBLK(3,3,20,16,0x9993b0); CBLK(4,4,19,15,0xfff9e5); CBLK(4,4,18,14,ink);
    CBLK(5,5,16,12,0x102842); CBLK(6,5,14,1,0x24415a); CBLK(5,6,16,2,0x19344e);
    CBLK(5,15,16,1,0x0e203b); CBLK(5,16,16,1,0x0a1833);
    CBLK(6,6,2,1,0x83b3bd); CBLK(5,7,1,1,0x83b3bd);
    CBLK(9,9,2,3,0xb1ffec);
    if (wink) { CBLK(15,10,3,1,0xb1ffec); CBLK(16,9,1,1,0xb1ffec); }
    else CBLK(15,9,2,3,0xb1ffec);
    CBLK(7,12,2,1,0xff90ab); CBLK(17,12,2,1,0xff90ab);
    CBLK(10,13,1,1,0xb1ffec); CBLK(15,13,1,1,0xb1ffec); CBLK(11,14,4,1,0xb1ffec);
    CBLK(15,21,7,1,0xfffcf2); CBLK(15,20,7,1,0x28233e);
    CBLK(4,20,2,2,0x128185); CBLK(4,20,2,1,0x69f0b7);
    #undef CBLK
    static const uint8_t heart[]={54,127,127,127,62,28,8};
    int p=smoothstep_ms(t,460,250);
    int hy=y-11+((256-p)*14>>8)-(smoothstep_ms(t,800,400)*3>>8);
    for (int j=0;j<7;j++) for (int i=0;i<7;i++) {
        if (!(heart[j]&(64>>i))) continue;
        unsigned col=(j==1 && i==1)?0xfff2ed:j>=4?0xf5477b:0xff719b;
        fill_rect(fb,w,h,92+2*i,hy+2*j,2,2,col,p);
    }
}

static void cover_boot_sig(uint16_t *fb, unsigned w, unsigned h, int y) {
    static const struct { int x, width; uint8_t rows[9]; } glyphs[] = {
        {  0,5,{ 0, 0,27,31,24,24,24, 0, 0}},
        {  6,5,{ 0, 0,27,27,27,27,15, 3,30}},
        { 12,7,{62,65,93,85,85,95,64,62, 0}},
        { 20,5,{ 0, 0,30,27,27,27,27, 0, 0}},
        { 28,5,{ 0, 3, 6,12,24,12, 6, 3, 0}},
        { 34,5,{ 0,30, 3, 3,14, 3, 3,30, 0}}
    };
    for (int shadow=1; shadow>=0; --shadow) {
        for (int k=0;k<6;k++) for (int j=0;j<9;j++) {
            const int width=glyphs[k].width;
            for (int i=0;i<width;i++) if (glyphs[k].rows[j] & (1<<(width-1-i))) {
                unsigned col=k<4 ? 0xfff8e6 : 0xff88ad;
                fill_rect(fb,w,h,25+2*(glyphs[k].x+i),y+2*j+shadow*2,2,2,
                          shadow?0x06152b:col,256);
            }
        }
    }
}

static void draw_cover_boot(rf_state_t *s, uint16_t *fb, unsigned w, unsigned h) {
    uint16_t *cov=anim_fb;
    unsigned now=s->time_ms-s->boot_at;
    unsigned t=s->reduced?1100:now;
    int reveal=smoothstep_ms(now,BOOT_MS-420,420);
    int leave=smoothstep_ms(now,BOOT_MS-590,355);
    if (leave<256) {
        int lift=(smoothstep_ms(t,0,380)*8>>8)-8+
                 (smoothstep_ms(t,510,290)*3>>8)-(smoothstep_ms(t,800,320)*3>>8);
        int rise=s->reduced?0:(leave*10+128)>>8;
        cover_night_sky(fb,w,h);
        static const uint8_t cstars[][3]={
            {12,26,1},{26,14,2},{104,18,2},{116,44,1},{16,74,1},
            {112,86,2},{22,124,1},{108,136,1},{66,12,1}
        };
        for (unsigned i=0;i<sizeof(cstars)/sizeof(*cstars);i++) {
            int p=pulse_wave(t+i*349,1250);
            unsigned c=c_lerp(0x326985,(i%3)==0?0xffda99:0xd5fff9,p);
            int r=(cstars[i][2]*p+104)>>8;
            sparkle(fb,w,h,cstars[i][0],cstars[i][1]-rise/2,r,c);
        }
        static const unsigned stripes[]={0xff738a,0xffad57,0xffe683,0x62e7aa,0x63bfff,0xaf95ff};
        int head=(smoothstep_ms(t,30,550)*52)>>8;
        for (int i=0;i<head;i++) {
            int rx=12+2*i, ry=74-2*((i*5+3)/14)-rise;
            for (int j=0;j<6;j++) {
                int d=i<26?i:51-i;
                if (d<((j*7+3)%4)) continue;
                fill_rect(fb,w,h,rx,ry+j*2,2,2,stripes[j],(d<6)?80+d*28:256);
            }
        }
        cover_boot_mac(fb,w,h,t,lift+rise);
        cover_boot_sig(fb,w,h,98+((256-smoothstep_ms(t,0,385))*6>>8)-rise);
        int bar=smoothstep_ms(t,0,1110)*72;
        fill_rrect(fb,w,h,28,132-rise,72,4,2,0xa4d9eb,72);
        fill_rrect(fb,w,h,28,132-rise,(bar+128)>>8,4,2,0xe2fffa,256);
        draw_banana(fb,w,h,35,141-rise,1);
        draw_text_sm(fb,w,h,51,144-rise,"KELA OS",0xffe484);
        if (!leave) return;
    }
    unsigned bg=s->green_lcd?0x092d28:0x008183;
    uint16_t base=c565(bg);
    int dy=s->reduced?0:((256-reveal)*9+128)>>8;
    if (now>BOOT_MS-420) render_cover_screen(s,cov,w,h);
    for (unsigned y=0;y<h;y++) {
        int visible=s->reduced?reveal:smoothstep_ms(now,BOOT_MS-420+y/3,320);
        unsigned src=(y<(unsigned)dy?0:y-dy)*w;
        for (unsigned x=0;x<w;x++) {
            uint16_t c=leave>=256?base:mix565(fb[y*w+x],base,leave);
            if (visible) c=mix565(c,cov[src+x],visible);
            fb[y*w+x]=c;
        }
    }
}

/* Use the same edge coverage for both sizes of the pill. */
static int pill_coverage(int x,int y,int width,int height) {
    int i=x<width/2?x:width-1-x, j=y<height/2?y:height-1-y;
    return edge(width/2,i,j)*4;
}

enum { METER_WIDTH=26, METER_HEIGHT=124 };

/* Average a sparse 9 x 9 patch of the underlying screen. Source reads are
   completed before any overlay pixels are written, including shadows. */
static uint16_t meter_glass(const uint16_t *fb,unsigned w,unsigned h,int x,int y) {
    unsigned rb=0,g=0;
    for (int j=-4;j<=4;j+=2) {
        int sy=y+j;
        if (sy<0) sy=0;
        if (sy>=(int)h) sy=(int)h-1;
        for (int i=-4;i<=4;i+=2) {
            int sx=x+i;
            if (sx<0) sx=0;
            if (sx>=(int)w) sx=(int)w-1;
            uint16_t c=fb[sy*w+sx];
            rb+=c&0xf81f;
            g+=c&0x07e0;
        }
    }
    unsigned r=(rb>>11)/25, b=(rb&2047)/25;
    return (r<<11)|(((g>>5)/25)<<5)|b;
}

/* The speaker is sampled at 4x only within its 18 x 16 pixel box. The cone,
   1-2 waves and mute slash share the same tint as the fill below them. */
static unsigned speaker_alpha(int i,int j,int volume) {
    if ((unsigned)i>=18 || (unsigned)j>=16) return 0;
    int hits=0;
    for (int y=j*4-32;y<j*4-28;y++) for (int x=i*4-36;x<i*4-32;x++) {
        int v=y<0?-y:y;
        int cone=x>=-31 && x<0 && (v<11 || (x>=-17 && v<=x+27));
        int d=x*x+y*y;
        int inner=volume && x>=6 && d>=100 && d<256 && v<=x+1;
        int outer=volume>=7 && x>=13 && d>=484 && d<784 && v<x;
        int slash=!volume && x+y>=-4 && x+y<4 && v<25;
        if (!volume && x+y>=-11 && x+y<11) cone=0;
        hits+=cone||inner||outer||slash;
    }
    return hits*16;
}

static void draw_volume(const rf_state_t *s,uint16_t *fb,unsigned w,unsigned h) {
    int a=volume_alpha(s);
    if (!a || !w || !h) return;
    int wide=volume_width(s);
    int width=8+2*((9*wide+128)>>8), height=METER_HEIGHT;
    int left=6+((wide*2+128)>>8)-(((256-a)*(width+8)+128)>>8);
    int top=((int)h-height)/2;
    int level=volume_level(s);
    int line=height*256-(level*height*256+RF_VOLUME_MAX/2)/RF_VOLUME_MAX;
    int icon=wide>128?2*(wide-128):0;
    uint16_t glass[METER_HEIGHT][METER_WIDTH];
    uint16_t tint=c565(s->green_lcd?0x101c19:0x12151f);
    uint16_t white=c565(0xfcfdff);
    for (int j=0;j<height;j++) for (int i=0;i<width;i++) {
        uint16_t blur=meter_glass(fb,w,h,left+i,top+j);
        glass[j][i]=mix565(blur,tint,168);
    }
    for (int k=4;k>0;k--)
        fill_rrect(fb,w,h,left-k,top+1-k,width+2*k,height+2*k,width/2+k,0x000514,
                   (a*(5-k)*5)>>8);
    for (int j=0;j<height;j++) {
        int fill=(j+1)*256-line;
        if (fill<0) fill=0;
        if (fill>256) fill=256;
        for (int i=0;i<width;i++) {
            int x=left+i,y=top+j;
            if ((unsigned)x>=w || (unsigned)y>=h) continue;
            int shape=pill_coverage(i,j,width,height);
            if (!shape) continue;
            int rim=256-pill_coverage(i-1,j-1,width-2,height-2);
            uint16_t c=mix565(glass[j][i],white,(rim*53)>>8);
            if (fill) c=mix565(c,white,fill);
            if (icon) {
                unsigned glyph=speaker_alpha(i-width/2+9,j-height+26,(level+RF_VOLUME_STEP-1)/RF_VOLUME_STEP);
                if (glyph) {
                    uint16_t ink=fill>=128?c565(0x42444c):white;
                    c=mix565(c,ink,(icon*glyph)>>8);
                }
            }
            uint16_t *dst=&fb[y*w+x];
            *dst=mix565(*dst,c,(shape*a)>>8);
        }
    }
}

/* Smooth Win95 + macOS pop/zoom window open and menu unfurl animations. */
static void draw_app_anim(rf_state_t *s, uint16_t *fb, unsigned w, unsigned h) {
    if (!s->app_anim_active || s->reduced || w != 240 || h != 320) {
        draw_app_view(s, fb, w, h);
        return;
    }
    unsigned age = s->time_ms - s->app_opened_at;
    if (age >= 210u) {
        s->app_anim_active = 0;
        draw_app_view(s, fb, w, h);
        return;
    }
    unsigned inv = 256u - (age * 256u) / 210u;
    unsigned p = 256u - ((((inv * inv) >> 8) * inv) >> 8);
    draw_home(s, fb, w, h);
    draw_topbar(s, fb, w, h);
    memcpy(anim_fb, fb, w * h * sizeof(*fb));
    draw_app_view(s, anim_fb, w, h);
    int scale = 234 + (int)((22u * p) >> 8);
    int lift = (int)(((256u - p) * 14u + 128u) >> 8);
    int alpha = 148 + (int)((108u * p) >> 8);
    int cx = 120, cy = 156;
    int dx0 = cx + (((6 - cx) * scale) >> 8);
    int dx1 = cx + (((234 - cx) * scale) >> 8);
    int dy0 = cy + (((25 - cy) * scale) >> 8) + lift;
    int dy1 = cy + (((315 - cy) * scale) >> 8) + lift;
    if (dx0 < 0) dx0 = 0;
    if (dy0 < 20) dy0 = 20;
    if (dx1 > (int)w) dx1 = (int)w;
    if (dy1 > (int)h) dy1 = (int)h;
    for (int y = dy0; y < dy1; y++) {
        int sy = cy + (((y - lift - cy) * 256) / scale);
        if (sy < 20 || sy >= (int)h) continue;
        uint16_t *src = anim_fb + sy * w;
        uint16_t *dst = fb + y * w;
        for (int x = dx0; x < dx1; x++) {
            int sx = cx + (((x - cx) * 256) / scale);
            if ((unsigned)sx >= w) continue;
            dst[x] = mix565(dst[x], src[sx], (unsigned)alpha);
        }
    }
    if (alpha < 245) {
        fill_rect(fb, w, h, dx0, dy0, dx1 - dx0, 1, 0xffffff, (unsigned)(256 - alpha));
        fill_rect(fb, w, h, dx0, dy0, 1, dy1 - dy0, 0xffffff, (unsigned)(256 - alpha));
        fill_rect(fb, w, h, dx0, dy1 - 1, dx1 - dx0, 1, 0x1d2938, (unsigned)(256 - alpha));
        fill_rect(fb, w, h, dx1 - 1, dy0, 1, dy1 - dy0, 0x1d2938, (unsigned)(256 - alpha));
    }
}

static void draw_menu_anim(rf_state_t *s, uint16_t *fb, unsigned w, unsigned h, int is_cc) {
    if (!s->menu_anim_active || s->reduced || w != 240 || h != 320) {
        if (is_cc) draw_control_center(s, fb, w, h);
        else draw_start_menu(s, fb, w, h);
        return;
    }
    unsigned dur = is_cc ? 180u : 170u;
    unsigned age = s->time_ms - s->menu_opened_at;
    if (age >= dur) {
        s->menu_anim_active = 0;
        if (is_cc) draw_control_center(s, fb, w, h);
        else draw_start_menu(s, fb, w, h);
        return;
    }
    unsigned inv = 256u - (age * 256u) / dur;
    unsigned p = 256u - ((((inv * inv) >> 8) * inv) >> 8);
    memcpy(anim_fb, fb, w * h * sizeof(*fb));
    if (is_cc) draw_control_center(s, anim_fb, w, h);
    else draw_start_menu(s, anim_fb, w, h);
    int bx0 = is_cc ? 12 : 6, by0 = is_cc ? 76 : 86;
    int bx1 = is_cc ? 230 : 208, by1 = is_cc ? 280 : 286;
    int lift = (int)(((256u - p) * 16u + 128u) >> 8);
    int alpha = 84 + (int)((172u * p) >> 8);
    for (int y = by1 - 1; y >= by0; y--) {
        int dy = y + lift;
        if (dy < 20 || dy >= (int)h) continue;
        uint16_t *src = anim_fb + y * w;
        uint16_t *dst = fb + dy * w;
        for (int x = bx0; x < bx1; x++) {
            dst[x] = mix565(dst[x], src[x], (unsigned)alpha);
        }
    }
}

/* 5-second soft-restart countdown screens featuring the Kela OS banana. */
static void draw_restart_screen(rf_state_t *s, uint16_t *fb, unsigned w, unsigned h) {
    int g = s->green_lcd;
    unsigned elapsed = s->time_ms - s->restart_at;
    if (elapsed > RESTART_MS) elapsed = RESTART_MS;
    unsigned rem_ms = RESTART_MS - elapsed;
    int secs = (int)((rem_ms + 999u) / 1000u);
    if (secs < 1) secs = 1;
    if (secs > 5) secs = 5;
    int p = s->reduced ? 0 : pulse_wave(elapsed, 1000);
    int bob = s->reduced ? 0 : ((p * 6 + 128) >> 8) - 3;

    night_sky(fb, w, h);
    starlight(fb, w, h, s->reduced ? 0 : elapsed, 0);

    unsigned win = g ? 0xc7dbc9 : 0xcfd7e0;
    unsigned ink = g ? 0x0d2b22 : 0x0c1e38;
    unsigned well = g ? 0x072320 : 0x0a1c36;
    unsigned mint = g ? 0x93e6ae : 0x6cf0d6;
    unsigned gold = 0xffe066;

    int wx = 22, wy = 40, ww = 196, wh = 240;
    draw_win_frame(s, fb, w, h, wx, wy, ww, wh, win, mint);
    draw_win_titlebar(s, fb, w, h, wx, wy, ww, 22, "Kela OS Restart");

    /* Night backdrop well showcasing the bobbing Kela OS banana */
    rbevel_well(fb, w, h, wx + 14, wy + 31, ww - 28, 108, 0, well);
    fill_circle(fb, w, h, 120, wy + 78, 36, 0x164a5b, 140);
    fill_circle(fb, w, h, 120, wy + 78, 28, 0x266568, 110);
    sparkle(fb, w, h, 72, wy + 52 + bob / 2, 2 + (p > 140), gold);
    sparkle(fb, w, h, 168, wy + 58 - bob / 2, 2 + (p < 116), 0xb8fff0);
    sparkle(fb, w, h, 64, wy + 104, 1, 0xff9ec2);
    sparkle(fb, w, h, 174, wy + 102, 2, gold);
    draw_banana_scaled(fb, w, h, 96, wy + 54 - bob, 3);
    draw_text_md_c(fb, w, h, 120, wy + 114, "KELA OS", gold);

    /* Countdown numeral & message */
    char num[2] = { (char)('0' + secs), 0 };
    char msg[24] = "Restarting in 5s...";
    msg[14] = (char)('0' + secs);
    draw_text_big_c(fb, w, h, 120, wy + 148, num, ink, 2);
    draw_text_sm_c(fb, w, h, 120, wy + 178, msg, ink);

    /* Smooth 5-second progress bar */
    int bx = wx + 22, by = wy + 194, bw = ww - 44;
    rbevel_well(fb, w, h, bx, by, bw, 10, 0, 0x13273d);
    int fill_w = (int)(((uint32_t)elapsed * (uint32_t)(bw - 4)) / RESTART_MS);
    for (int i = 0; i < fill_w; i++) {
        unsigned col = c_lerp(0x3ad6a8, gold, (i * 256) / (bw - 4));
        fill_rect(fb, w, h, bx + 2 + i, by + 2, 1, 6, col, 256);
    }

    /* Cancel footer pill */
    rbevel_panel(fb, w, h, wx + 46, wy + 211, ww - 92, 20, 0, g ? 0xddecd9 : 0xe4e9ef);
    draw_text_sm_c(fb, w, h, 120, wy + 216, "Back: Cancel", ink);
}

static void draw_restart_cover(rf_state_t *s, uint16_t *fb, unsigned w, unsigned h) {
    int g = s->green_lcd;
    unsigned elapsed = s->time_ms - s->restart_at;
    if (elapsed > RESTART_MS) elapsed = RESTART_MS;
    unsigned rem_ms = RESTART_MS - elapsed;
    int secs = (int)((rem_ms + 999u) / 1000u);
    if (secs < 1) secs = 1;
    if (secs > 5) secs = 5;
    int p = s->reduced ? 0 : pulse_wave(elapsed, 1000);
    int bob = s->reduced ? 0 : ((p * 4 + 128) >> 8) - 2;

    cover_night_sky(fb, w, h);
    sparkle(fb, w, h, 14, 24, 1 + (p > 128), 0xffe066);
    sparkle(fb, w, h, 114, 22, 1 + (p <= 128), 0xd5fff9);
    sparkle(fb, w, h, 16, 134, 1, 0xff9ec2);
    sparkle(fb, w, h, 112, 132, 2, 0xffe066);

    int fx = 10, fy = 12, fw = 108, fh = 136;
    unsigned bar = g ? 0x1e604b : 0x164ea6;
    unsigned well = g ? 0x072320 : 0x0a1c36;
    unsigned gold = 0xffe066;

    rbevel_panel(fb, w, h, fx, fy, fw, fh, 0, g ? 0xc7dbc9 : 0xcfd7e0);
    fill_rect(fb, w, h, fx + 3, fy + 3, fw - 6, 16, bar, 256);
    draw_text_sm_c(fb, w, h, 64, fy + 6, "Kela OS", 0xffffff);

    rbevel_well(fb, w, h, fx + 10, fy + 24, fw - 20, 56, 0, well);
    fill_circle(fb, w, h, 64, fy + 52, 22, 0x19505e, 140);
    draw_banana_scaled(fb, w, h, 48, fy + 36 - bob, 2);

    char msg[16] = "Restart 5s";
    msg[8] = (char)('0' + secs);
    draw_text_sm_c(fb, w, h, 64, fy + 85, msg, g ? 0x0d2b22 : 0x0c1e38);
    draw_text_sm_c(fb, w, h, 64, fy + 96, "Booting soon", g ? 0x1b4639 : 0x2a4563);

    int bx = fx + 14, by = fy + 112, bw = fw - 28;
    rbevel_well(fb, w, h, bx, by, bw, 8, 0, 0x13273d);
    int fill_w = (int)(((uint32_t)elapsed * (uint32_t)(bw - 4)) / RESTART_MS);
    for (int i = 0; i < fill_w; i++) {
        unsigned col = c_lerp(0x3ad6a8, gold, (i * 256) / (bw - 4));
        fill_rect(fb, w, h, bx + 2 + i, by + 2, 1, 4, col, 256);
    }

    draw_text_sm_c(fb, w, h, 64, fy + 124, "Soft restart", g ? 0x1b4639 : 0x2a4563);

    for (int y = 0; y < 12; y++) for (int x = 0; x < 12; x++) {
        int alpha = 256 - 4 * edge(12, x, y);
        if (alpha) for (int k = 0; k < 4; k++)
            px_blend(fb, w, h, k & 1 ? (int)w - 1 - x : x, k & 2 ? (int)h - 1 - y : y, 0, alpha);
    }
}


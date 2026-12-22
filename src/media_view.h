static void media_icon(uint16_t *fb,unsigned w,unsigned h,int x,int y,int app,int scale){
    static const char *art[]={
        "................" "...........kkkk." ".......kkkkpppk." "......kpppwwppk."
        "......kpwwppppk." "......kpppkkkkk." "......kpkk..kpk." "......kpk...kpk."
        "......kpk.kkkpk." "....kkkpkkyyypk." "...kyyypkkywgpk." "..kywgppk.kkkk.."
        "..kggpppk......." "...kkkkk........" "................" "................",
        "................" ".....kkkkkk....." "....kwwwwwdk...." ".kkkkddddddkkkk."
        "kwwwwwwwwwwwwwdk" "kwpppkkkkkkwyydk" "kdddkbbbbbbkdddk" "kddkbwkkkbbbkddk"
        "kddkbkkwwkbbkddk" "kddkbkkwkkbbkddk" "kddkbbkkkkbbkddk" "kdddkbbbbbbkdddk"
        "kddddkkkkkkddddk" ".kkkkkkkkkkkkkk." "................" "................",
        "......kkkk......" "....kkbbbbkk...." "...kbbbwbbbbk..." "..kbbbbwwbbbbk.."
        "..kbbwbwbwbbbk.." "..kbbbwwwbbbbk.." "..kbbbwwbbbbbk.." "..kbbbbwwbbbbk.."
        "..kbbbwbwwbbbk.." "..kbbwbwbbwbbk.." "..kbbbbwbwbbbk.." "...kbbbwwbbbk..."
        "....kkbwbbkk...." "......kkkk......" "................" "................",
        "................" ".kkkkkkkkkkkkkk." ".kwwwwwwwwwwwwk." ".kwbbbbbbbyyywk."
        ".kwbbbbbbbyyywk." ".kwbbbwbbbbybwk." ".kwbbwwwbbbbbwk." ".kwbwwwwwbbgbwk."
        ".kwggggggbgggwk." ".kwggggggggggwk." ".kwddddgggggdwk." ".kwddddddddddwk."
        ".kwwwwwwwwwwwwk." ".kwwwwwwwwwwwwk." ".kkkkkkkkkkkkkk." "................",
        "......kkkk......" ".....kyyyyk....." "....kyywwyyk...." "...kyywyyyyyk..."
        "...kyyyyyyyyk..." "...kyyyyyyyyk..." "..kyyyyyyyyyyk.." "..kyyppppppyyk.."
        "..kyyyyyyyyyyk.." ".kyyyyyyyyyyyyk." ".kkkkkkkkkkkkkk." ".....kddddk....."
        "......kkkk......" "................" "................" "................"
    };
    const char *a=art[app-RF_APP_MUSIC];
    for(int i=0;i<256;i++){
        char v=a[i];if(v=='.')continue;
        unsigned color=v=='w'?0xfffdee:v=='p'?0xff71a7:v=='b'?0x5396ff:v=='g'?0x6ada99:
                       v=='d'?0x7961bb:v=='y'?0xffd551:0x101832;
        fill_rect(fb,w,h,x+scale*(i%16-8),y+scale*(i/16-8),scale,scale,color,256);
    }
}
static void draw_transport_skip(uint16_t *fb,unsigned w,unsigned h,int cx,int cy,int next,unsigned col){
    if(next){
        for(int i=0;i<8;i++)fill_rect(fb,w,h,cx-6+i,cy-(7-i),1,2*(7-i)+1,col,256);
        fill_rect(fb,w,h,cx+4,cy-6,2,13,col,256);
    }else{
        fill_rect(fb,w,h,cx-6,cy-6,2,13,col,256);
        for(int i=0;i<8;i++)fill_rect(fb,w,h,cx+6-i,cy-(7-i),1,2*(7-i)+1,col,256);
    }
}
static void media_view(rf_state_t *s,uint16_t *fb,unsigned w,unsigned h){
    int green=s->green_lcd,app=s->active_app,pic=app==RF_APP_PHOTOS;
    unsigned win=green?0xc7dbc9:0xcfd7e0,well=green?0x061b18:0x07182a;
    unsigned ink=green?0x0c2c22:0x0b1d38,fg=green?0xfff4cf:0xf1fff9;
    unsigned mint=green?0x93e6ae:0x6cf0d6,accent=green?0xffca72:0xff87b2;
    unsigned panel=green?0xddebd9:0xe6ebf1,hi=green?0x2c7e5f:0x1f6fd0;
    unsigned sub=green?0x2e5546:0x36506e,dim=green?0x456b5b:0x4f6884;
    int n=pic?disk.pics:disk.songs,index=player.index[pic];
    const char *left="Scan",*mid="Open",*back="Back";
    draw_win_frame(s,fb,w,h,6,25,228,259,win,mint);
    const char *titlebar=pic?"Photos  /  microSD":app==RF_APP_MUSIC?"Music  /  microSD":app==RF_APP_RINGER?"Ringer  /  Alert":kApps[app].name;
    draw_win_titlebar(s,fb,w,h,6,25,228,22,titlebar);
    if(app==RF_APP_RINGER){
        int on=s->ringer_active;
        int pulse=on&&((s->time_ms/220)&1);
        if(pulse){
            for(int i=0;i<222;i++)fill_rect(fb,w,h,9+i,28,1,20,c_lerp(0x8f1022,0xe0243c,(i*256)/222),256);
            fill_rect(fb,w,h,9,28,222,9,0xffffff,36);
            fill_circle(fb,w,h,18,38,3,0xff5f56,256);
            fill_circle(fb,w,h,29,38,3,0xffbd2e,256);
            fill_circle(fb,w,h,40,38,3,0x27c93f,256);
            draw_text_sm_c(fb,w,h,128,35,"RINGING! / Alert",0x061024);
            draw_text_sm_c(fb,w,h,127,34,"RINGING! / Alert",0xffffff);
            fill_circle(fb,w,h,219,38,3,0xffe066,256);
        }
        rbevel_well(fb,w,h,16,54,208,98,0,well);
        draw_spidey_scene(fb,w,h,18,56,204,94,green,s->time_ms,on,s->reduced,0);
        if(pulse)stroke_rrect(fb,w,h,16,54,208,98,0,0xff4d6d,235);
        /* Crisp pill badge with clean 4x4 LED dot */
        fill_rect(fb,w,h,168,60,48,13,on?(pulse?0xc82333:0x6e0e1e):(green?0x0b2a22:0x0f2542),245);
        stroke_rrect(fb,w,h,168,60,48,13,0,on?(pulse?0xffe066:0xff6b81):(green?0x68c4a0:0x6095cc),230);
        fill_rect(fb,w,h,173,65,4,4,on?(pulse?0xffe066:0xff4d6d):(green?0x68e6a6:0x6cf0d6),256);
        draw_text_sm(fb,w,h,181,62,on?"LIVE":"IDLE",on?0xffffff:(green?0xc8f7d6:0xcde8ff));
        rbevel_well(fb,w,h,16,158,208,22,0,panel);
        /* Tiny crisp speaker icon inside tone bar */
        fill_rect(fb,w,h,24,166,3,6,hi,256);
        fill_rect(fb,w,h,27,164,2,10,hi,256);
        if(on){
            fill_rect(fb,w,h,31,165,1,8,0xc82333,235);
            if(pulse)fill_rect(fb,w,h,33,163,1,12,0xc82333,220);
        }
        draw_text_sm_c(fb,w,h,126,164,disk.ringtone_found?"Tone: SD RINGTONE.MP3":
#ifdef CLASSIC_BUILTIN_RINGTONE
            "Tone: Built-in Ringtone",
#else
            "Tone: Built-in Chime",
#endif
            ink);
        rbevel_panel(fb,w,h,30,187,180,42,0,on?(pulse?0xdf2b3f:0xc82333):hi);
        if(on && pulse)stroke_rrect(fb,w,h,32,189,176,38,0,0xffe066,220);
        if(on)fill_rect(fb,w,h,60,204,8,8,0xffffff,256);
        else { fill_rect(fb,w,h,65,202,2,12,0xffffff,256);fill_rect(fb,w,h,67,204,2,8,0xffffff,256);fill_rect(fb,w,h,69,206,2,4,0xffffff,256); }
        draw_text_md_c(fb,w,h,128,201,on?"STOP ALARM":"RING NOW",0xffffff);
        draw_text_sm_c(fb,w,h,120,238,ringer.error?ringer.error:on?"Close flip or press STOP":"Hold side key 7s to ring",on?0xc82333:sub);
        draw_text_sm_c(fb,w,h,120,254,"No calls/SMS (RAM only)",dim);
        left="Scan";mid=on?"Stop":"Ring";back=on?"Stop":"Back";
        rbevel_panel(fb,w,h,8,289,224,25,11,green?0xd6ebcb:0xdfe7f5);
        draw_text_sm(fb,w,h,20,297,left,ink);
        draw_text_sm_c(fb,w,h,120,297,mid,ink);
        draw_text_sm(fb,w,h,220-rf_strlen(back)*FONT_SM_W,297,back,ink);
        return;
    }
#ifdef CLASSIC_SCAN
    if(app==RF_APP_BT){
        const char *status=scan_state==0?"Find devices":scan_state==1?"Scanning...":
            scan_state==2||scan_state==5?(nearby_count?"Devices found":"No devices found"):
            scan_state==3?"Scan failed":"Power off phone";
#ifdef CLASSIC_STANDALONE
        if(scan_state>=2)status=scan_state==3?"Boot failed":bt_status;
        rbevel_well(fb,w,h,16,56,208,34,9,well);
        fill_circle(fb,w,h,30,73,5,scan_state==8?0x58ffae:scan_state==1?accent:mint,256);
        draw_text_md(fb,w,h,42,67,status,fg);
        for(unsigned i=0;i<nearby_count;i++){
            int ry=98+i*25, on=i==selected;
            rbevel_panel(fb,w,h,16,ry,208,22,7,on?hi:panel);
            draw_text_sm(fb,w,h,26,ry+6,nearby[i],on?0xffffff:ink);
            if(on)draw_text_sm(fb,w,h,192,ry+6,"OK",mint);
        }
        if(!nearby_count && scan_state<2){
            rbevel_well(fb,w,h,82,118,76,76,38,well);
            media_icon(fb,w,h,120,156,RF_APP_BT,3);
        }
        left=scan_state==8?"Drop":scan_state==2 && nearby_count?"Pair":"";
        mid=scan_state==0?"Scan":scan_state==2?"Refresh":"";
#ifdef UMS9117
        extern int bt_saved_count(void);
        if(!btkeys_ready())draw_text_sm_c(fb,w,h,120,256,"No BTKEYS.BIN on SD",dim);
        else if(bt_saved_count()>0)draw_text_sm_c(fb,w,h,120,256,"* Saved on SD  /  OK Scan",sub);
        else draw_text_sm_c(fb,w,h,120,256,scan_state==2?"Up / Down to select":"Bluetooth audio",dim);
#else
        draw_text_sm_c(fb,w,h,120,256,scan_state==2?"Up / Down to select":"Bluetooth audio",dim);
#endif
#else
        rbevel_well(fb,w,h,16,56,208,34,9,well);
        draw_text_md_c(fb,w,h,120,67,status,fg);
        if(scan_state==2||scan_state==5){
            for(unsigned i=0;i<nearby_count;i++){
                int ry=98+i*24;
                rbevel_panel(fb,w,h,16,ry,208,20,7,panel);
                draw_text_sm_c(fb,w,h,120,ry+5,nearby[i],ink);
            }
        }else if(scan_state<2){
            rbevel_well(fb,w,h,76,108,88,88,44,well);
            media_icon(fb,w,h,120,152,RF_APP_BT,4);
            draw_text_sm_c(fb,w,h,120,214,scan_state?"Please wait":"Set device discoverable",sub);
        }
        draw_text_sm_c(fb,w,h,120,256,scan_state>=4?"Power off phone now":"Discovery only",dim);
        left="";mid=scan_state==0?"Scan":(scan_state==2||scan_state==3)?"Refresh":"";
#endif
    }else
#endif
    if(app==RF_APP_CAMERA || app==RF_APP_BT){
#ifndef CLASSIC_STANDALONE
        int camera=app==RF_APP_CAMERA;
#endif
#ifdef CLASSIC_STANDALONE
        rbevel_well(fb,w,h,12,53,216,166,10,0x050e18);
        if(camera_ready && w>=232 && h>=224){
            if(cam_is_portrait()){
                unsigned pw=122,ph=162,ox=14+(212-pw)/2;
                for(unsigned y=0;y<ph;y++)for(unsigned x=0;x<pw;x++){
                    unsigned rgb=camera_rgb_xy(x*480u/pw,y*640u/ph);
                    fb[(y+55)*w+ox+x]=((rgb>>8)&0xf800)|((rgb>>5)&0x7e0)|((rgb>>3)&31);
                }
            }else{
                for(unsigned y=0;y<162;y++)for(unsigned x=0;x<212;x++){
                    unsigned rgb=camera_rgb_xy(x*640u/212u,y*480u/162u);
                    fb[(y+55)*w+x+14]=((rgb>>8)&0xf800)|((rgb>>5)&0x7e0)|((rgb>>3)&31);
                }
            }
        }else{
            fill_circle(fb,w,h,120,136,42,well,256);
            media_icon(fb,w,h,120,136,app,4);
        }
        if(camera_live){
            fill_rrect(fb,w,h,19,60,44,14,7,0x081523,215);
            fill_circle(fb,w,h,27,67,3,0xff6476,256);
            draw_text_sm(fb,w,h,34,63,"LIVE",0xffffff);
        }
        rbevel_panel(fb,w,h,14,225,212,26,8,panel);
        draw_text_sm_c(fb,w,h,120,234,camera_status,ink);
        if(camera_ready)draw_text_sm_c(fb,w,h,120,260,cam_flip==0?"# Rot (90R)  /  OK Snap":cam_flip==1?"# Rot (90L)  /  OK Snap":cam_flip==2?"# Rot (180)  /  OK Snap":"# Rot (0)  /  OK Snap",sub);
        else {
            char irq[12],count[12];
            rf_utoa_buf(camera_irq,irq,4,16);rf_utoa_buf(camera_count,count,8,16);
            draw_text_sm_c(fb,w,h,74,260,irq,sub);
            draw_text_sm_c(fb,w,h,166,260,count,sub);
        }
        mid=camera_live?"Snap":"Start";left="Photos";
#else
        rbevel_well(fb,w,h,74,66,92,92,46,well);
        media_icon(fb,w,h,120,112,app,4);
        draw_text_md_c(fb,w,h,120,174,camera?"Camera unavailable":"Radio unavailable",ink);
        draw_text_sm_c(fb,w,h,120,200,camera?"No camera driver in Classic":"No Bluetooth driver in Classic",sub);
        draw_text_sm_c(fb,w,h,120,220,camera?"OK opens your SD photos":"Use Nokia mode for pairing",dim);
        mid=camera?"Photos":"";left="";
#endif
    }else if(!n || player.busy==1){
        rbevel_well(fb,w,h,68,72,104,100,20,well);
        media_icon(fb,w,h,120,122,app,4);
        const char *title=player.busy?"Reading card...":disk.scanned<0?"Card unavailable":
            disk.scanned?pic?"No photos found":"No music found":pic?"Meri photos":"Mere gaane";
        draw_text_md_c(fb,w,h,120,188,title,ink);
        rbevel_panel(fb,w,h,20,212,200,24,8,panel);
        draw_text_sm_c(fb,w,h,120,219,disk.scanned<0?(sd_err?sd_err:"Check FAT16 / FAT32"):
            pic?"JPEG + BMP  /  microSD":"MP3 + 16-bit WAV  /  microSD",disk.scanned<0?0xb82436:sub);
        draw_text_sm_c(fb,w,h,120,250,disk.incomplete?"Partial scan":"Tap OK to scan card",dim);
        left="";mid=player.busy?"Wait":"Scan";
    }else if(pic && !player.full){
        int first=index/GRID*GRID;
        rbevel_well(fb,w,h,12,51,216,18,6,well);
        draw_text_sm(fb,w,h,20,56,disk.incomplete?"Partial scan":"Gallery",fg);
        char count[24];
        rf_itoa_buf(index+1,count);
        int end=rf_strlen(count);count[end++]='/';rf_itoa_buf(n,count+end);
        draw_text_sm(fb,w,h,220-rf_strlen(count)*FONT_SM_W,56,count,mint);
        for(int i=0;i<GRID && first+i<n;i++){
            int x=16+71*(i%3),y=75+62*(i/3);
            int ready=gallery.page==first?gallery.status[i]:0;
            int active=first+i==index;
            if(active)rbevel_panel(fb,w,h,x-2,y-2,70,58,6,hi);
            else rbevel_well(fb,w,h,x-1,y-1,68,56,5,well);
            if(ready>0){
                int side=gallery.crop[i],start=(TW-side)/2;
                int map[66];
                for(int u=0;u<66;u++)map[u]=start+u*side/66;
                for(int v=0;v<54;v++){
                    uint16_t *row=thumbs[i]+(start+v*side/54)*TW;
                    for(int u=0;u<66;u++)fb[(y+v)*w+x+u]=row[map[u]];
                }
            }else{
                fill_rrect(fb,w,h,x,y,66,54,4,well,256);
                media_icon(fb,w,h,x+33,y+21,app,2);
                draw_text_sm_c(fb,w,h,x+33,y+39,ready<0?"Bad file":"...",ready<0?accent:mint);
            }
        }
        char name[33];rf_strcpy(name,disk.pic[index].name,sizeof name);
        draw_text_sm_c(fb,w,h,120,264,name,ink);
    }else if(!player.full){
        rbevel_well(fb,w,h,14,52,212,22,7,well);
        draw_text_sm(fb,w,h,24,58,pic?"Meri photos":"All tracks",mint);
        char label[12];rf_itoa_buf(n,label);
        fill_rrect(fb,w,h,188,55,32,16,6,0x14304c,256);
        draw_text_sm_c(fb,w,h,204,58,label,accent);
        int first=index/6*6;
        for(int i=0;i<6 && i+first<n;++i){
            int j=i+first,y=80+i*30,on=j==index;
            MediaFile *f=pic?&disk.pic[j]:&disk.song[j];
            rbevel_panel(fb,w,h,14,y,212,26,8,on?hi:panel);
            if(on)fill_circle(fb,w,h,25,y+13,3,mint,256);
            else{
                char num[12];rf_utoa_buf(j+1,num,2,10);
                draw_text_sm(fb,w,h,20,y+8,num,dim);
            }
            char name[25];
            if(on&&!s->reduced)track_label(name,23,s->time_ms);
            else rf_strcpy(name,f->name,sizeof name);
            draw_text_sm(fb,w,h,36,y+8,name,on?0xffffff:ink);
            rbevel_well(fb,w,h,192,y+5,28,16,5,on?well:win);
            draw_text_sm_c(fb,w,h,206,y+8,pic?"PIC":f->type==MP3?"MP3":"WAV",on?mint:ink);
        }
        draw_text_sm_c(fb,w,h,120,264,disk.incomplete?"Partial scan":pic?"L/R Move  /  OK opens":player.shuffle?"SHUF ON  /  # Toggle":"L/R Page  /  # Shuffle",dim);
    }else if(pic){
        rbevel_well(fb,w,h,12,53,216,184,9,0x050e18);
        if(player.busy==2)draw_text_sm_c(fb,w,h,120,138,"Loading photo...",mint);
        else if(player.photo_ok)for(int y=0;y<PH;y++)memcpy(fb+(y+55)*w+14,photo+y*PW,PW*2);
        else draw_text_sm_c(fb,w,h,120,138,"Unsupported or damaged photo",accent);
        char name[33];rf_strcpy(name,disk.pic[index].name,sizeof name);
        draw_text_sm_c(fb,w,h,120,246,name,ink);
        draw_text_sm_c(fb,w,h,120,264,"L Prev    OK Grid    R Next",dim);
        mid="Grid";
    }else{
#ifdef CLASSIC_STANDALONE
        MediaFile *f=&disk.song[index];
        unsigned ms=player.playing?player.elapsed:0;
        unsigned pos=player.playing&&stream.size?(stream.pos/128)*192/(stream.size/128+1):0;
        char title[26],elapsed[16],number[12];
        track_label(title,24,s->reduced?0:ms);tape_time(elapsed);
        rf_utoa_buf(index+1,number,2,10);
        /* Sunken rounded art display bezel */
        rbevel_well(fb,w,h,14,54,212,104,10,well);
        if(!player.tape){
            sunset_box(fb,w,h,14,54,212,104,0,s->reduced?0:ms);
            rbevel_panel(fb,w,h,21,61,32,14,5,win);
            draw_text_sm_c(fb,w,h,37,63,f->type==MP3?"MP3":"WAV",ink);
            rbevel_panel(fb,w,h,192,61,27,14,5,win);
            draw_text_sm_c(fb,w,h,205,63,number,ink);
        }else{
            draw_cassette(fb,w,h,14,54,212,104,well,green?0x0f322a:0x11223a,mint,accent,s->reduced?0:ms,pos,0);
        }
        /* Transient Win95 skip / shuffle dialog over lower art edge */
        if(player.skip_flash_seen && player.skip_flash_dir && s->time_ms-player.skip_flash_at<1100u){
            const char *msg=player.skip_flash_dir==1?">> NEXT":
                player.skip_flash_dir==-1?"<< PREV":
                player.shuffle?"SHUFFLE ON":"SHUFFLE OFF";
            rbevel_panel(fb,w,h,68,134,104,19,6,win);
            fill_rect(fb,w,h,71,137,3,13,player.skip_flash_dir==2?hi:accent,256);
            draw_text_sm_c(fb,w,h,122,139,msg,ink);
        }
        if(rf_strlen(title)<=18)draw_text_lg_c(fb,w,h,120,164,title,ink);
        else draw_text_md_c(fb,w,h,120,167,title,ink);
        /* Sunken status well */
        extern const char *direct_route_name(void);
        const char *st=player.error?player.error:player.confirm?"Play track?":
            player.paused?"Paused":player.playing?
#ifdef CLASSIC_STANDALONE
            direct_route_name():
#else
            "Bluetooth audio":
#endif
            "Ready";
        if(scrub.holding)st=scrub.dir>0?"Fast forward >>":"<< Rewind";
        else if(scrub.scan)st="Seeking...";
        int sw=rf_strlen(st)*FONT_SM_W+20; if(sw>206)sw=206;
        rbevel_well(fb,w,h,120-sw/2,184,sw,15,6,well);
        draw_text_sm_c(fb,w,h,120,187,st,player.error?0xff7a86:mint);
        if(!s->reduced && player.playing && sw<=144){
            music_meter(fb,w,h,19,198,hi,ink);
            music_meter(fb,w,h,198,198,hi,ink);
        }
        /* Sunken rounded scrub track + raised beveled thumb */
        rbevel_well(fb,w,h,24,207,192,5,2,green?0x112b23:0x13243b);
        if(pos>3)fill_rrect_hgrad(fb,w,h,25,208,pos,3,1,mint,accent,256);
        rbevel_panel(fb,w,h,20+(int)pos,204,9,11,3,panel);
        /* Sunken time chip + SHUF toggle button + sunken volume blocks */
        rbevel_well(fb,w,h,24,217,42,14,5,panel);
        draw_text_sm_c(fb,w,h,45,219,elapsed,ink);
        rbevel_panel(fb,w,h,96,217,48,14,5,player.shuffle?hi:panel);
        draw_text_sm_c(fb,w,h,120,219,player.shuffle?"SHUF":"#SHF",player.shuffle?0xffffff:sub);
        rbevel_well(fb,w,h,154,217,62,14,5,well);
        for(int i=0;i<15;i++)fill_rect(fb,w,h,157+4*i,220,2,8,i*100<s->volume_100?mint:0x22364c,256);
        /* Raised tactile rounded Aqua 95 transport buttons */
        rbevel_panel(fb,w,h,34,238,38,32,12,panel);
        draw_transport_skip(fb,w,h,53,254,0,ink);
        rbevel_panel(fb,w,h,88,236,64,36,14,hi);
        if(player.playing&&!player.paused){
            for(int i=0;i<2;i++)fill_rect(fb,w,h,112+10*i,246,5,16,0xffffff,256);
        }else{
            for(int i=0;i<13;i++)fill_rect(fb,w,h,115+i,246+i*2/3,1,17-2*(i*2/3),0xffffff,256);
        }
        rbevel_panel(fb,w,h,168,238,38,32,12,panel);
        draw_transport_skip(fb,w,h,187,254,1,ink);
        left=player.tape?"Sunset":"Tape";mid=player.playing&&!player.paused?"Pause":"Play";back=player.confirm?"Cancel":player.playing&&!player.paused?"Hide":"List";
#else
        MediaFile *f=&disk.song[index];
        unsigned ms=player.playing?player.elapsed:0;
        unsigned pos=stream.size?(stream.pos/128)*192/(stream.size/128+1):0;
        rbevel_well(fb,w,h,14,54,212,104,0,well);
        sunset_box(fb,w,h,14,54,212,104,0,s->reduced?0:ms);
        char name[23];rf_strcpy(name,f->name,sizeof name);
        draw_text_md_c(fb,w,h,120,168,name,ink);
        rbevel_well(fb,w,h,22,188,196,16,6,well);
        draw_text_sm_c(fb,w,h,120,191,player.error?player.error:player.confirm?"Send track to USB computer?":
            player.playing?player.paused?"USB  /  Paused":"USB  /  Streaming":f->type==MP3?"MP3  /  USB audio":"WAV  /  USB audio",mint);
        rbevel_well(fb,w,h,24,214,192,5,2,green?0x112b23:0x13243b);
        if(player.playing&&pos)fill_rrect_hgrad(fb,w,h,25,215,pos,3,1,mint,accent,256);
        rbevel_panel(fb,w,h,34,238,38,32,12,panel);
        draw_transport_skip(fb,w,h,53,254,0,ink);
        rbevel_panel(fb,w,h,88,236,64,36,14,hi);
        draw_text_sm_c(fb,w,h,120,249,player.confirm?"Send":player.playing&&!player.paused?"Pause":"Play",0xffffff);
        rbevel_panel(fb,w,h,168,238,38,32,12,panel);
        draw_transport_skip(fb,w,h,187,254,1,ink);
        mid=player.confirm?"Send":player.playing&&!player.paused?"Pause":"Play";back=player.confirm?"Cancel":"List";
#endif
    }
    /* Crisp raised rounded footer bar */
    rbevel_panel(fb,w,h,8,289,224,25,11,green?0xd6ebcb:0xdfe7f5);
    draw_text_sm(fb,w,h,20,297,left,ink);
    draw_text_sm_c(fb,w,h,120,297,mid,ink);
    draw_text_sm(fb,w,h,220-rf_strlen(back)*FONT_SM_W,297,back,ink);
}

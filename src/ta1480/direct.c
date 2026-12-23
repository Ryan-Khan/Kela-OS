#include "classic/avdtp_util.h"
// Single-threaded Nokia CM4 H4 transport and A2DP source.
#include "btstack_config.h"
#include "btstack_memory.h"
#include "btstack_event.h"
#include "classic/a2dp_source.h"
#include "classic/sdp_server.h"
#include "btstack_run_loop_embedded.h"
#include "classic/btstack_sbc_bluedroid.h"
#include "classic/btstack_link_key_db_memory.h"
#define MINIMP3_IMPLEMENTATION
#define MINIMP3_NO_SIMD
#define MINIMP3_ONLY_MP3
#include "minimp3.h"
extern uint32_t sys_timer_ms(void);
extern int controller_pump(void);
extern int ums9117_cm4_mailbox_h4_write(const uint8_t*,size_t,size_t*);
extern int ums9117_cm4_mailbox_h4_read(uint8_t*,size_t,size_t*);
extern const uint8_t *ums9117_cm4_setup_rx_prefix(size_t*);
uint32_t hal_time_ms(void){return sys_timer_ms();}
void hal_cpu_disable_irqs(void){}
void hal_cpu_enable_irqs(void){}
void hal_cpu_enable_irqs_and_sleep(void){}
int scan_state;
unsigned selected,nearby_count;
char nearby[6][18];
const char *bt_status="Starting radio";
static bd_addr_t addr[6];
static unsigned boot_ms;
static int live,ready,configured,waiting,paused,ending;
static uint16_t cid;
static uint8_t seid;
static void (*receive)(uint8_t,uint8_t*,uint16_t);
static uint8_t tx[1040],storage[1056] __attribute__((aligned(8)));
static unsigned pos,len,used;
static void bind_rx(void (*fn)(uint8_t,uint8_t*,uint16_t)){receive=fn;}
static int available(uint8_t type){return !len;}
static int transport_ok(void){return 0;}
static int send_packet(uint8_t type,uint8_t *p,int n){
    if(len || (unsigned)n>1039)return -1;
    pos=0;len=(n+8)&~7u;
    memset(tx,0,len);tx[0]=type;memcpy(tx+1,p,n);
    return 0;
}
static const hci_transport_t transport={
    .name="CM4",.open=transport_ok,.close=transport_ok,.register_packet_handler=bind_rx,
    .can_send_packet_now=available,.send_packet=send_packet
};
static int ingest(uint8_t b){
    uint8_t *p=storage+15;
    if(!used && b!=2 && b!=4)return -1;
    p[used++]=b;
    unsigned h=p[0]==2?5:3;
    if(used<h)return 0;
    unsigned n=h+(h==5?little_endian_read_16(p,3):p[2]);
    if(n>1026)return -1;
    if(n==used){used=0;receive(p[0],p+1,n-1);}
    return 0;
}
static int pump(void){
    if(controller_pump())return -1;
    size_t n;
    if(len){
        if(ums9117_cm4_mailbox_h4_write(tx+pos,len-pos,&n))return -1;
        pos+=n;
        if(pos==len){
            len=0;
            uint8_t done[]={HCI_EVENT_TRANSPORT_PACKET_SENT,0};
            receive(4,done,2);
        }
    }
    uint8_t data[256];
    if(ums9117_cm4_mailbox_h4_read(data,sizeof data,&n))return -1;
    for(unsigned i=0;i<n;i++)if(ingest(data[i]))return -1;
    return controller_pump();
}

static mp3dec_t decoder;
static int16_t decoded[MINIMP3_MAX_SAMPLES_PER_FRAME],pcm[65536][2];
unsigned audio_peaks[16],audio_cursor;
static unsigned peak,peak_samples;
static unsigned rd,wr,phase,volume,stamp,last,credit,spk_ramp;
static int spk_hp_x[2],spk_hp_y[2],spk_env=4096;
static const char *last_audio_err="BT audio unavailable";
static btstack_sbc_encoder_bluedroid_t enc;
static const btstack_sbc_encoder_t *codec;
const char *direct_audio_err(void){return last_audio_err;}
extern int local_jack(void);
extern const char *local_open(int,unsigned);
extern void local_close(void),local_level(unsigned);
static int route,failed;
static unsigned stable_at;
const char *direct_route_name(void){return route==2?"Wired AUX":route?"Speaker":"Bluetooth audio";}
unsigned direct_elapsed(unsigned ms,unsigned sent,int done){
    return route?(done&&rd==wr?sent:rd/48):ms;
}
static int open_route(int jack){
    const char *error=jack<0?"Jack unavailable":local_open(jack,volume);
    if(error){last_audio_err=error;failed=1;return 0;}
    route=jack+1;spk_ramp=0;spk_env=4096;spk_hp_x[0]=spk_hp_x[1]=spk_hp_y[0]=spk_hp_y[1]=0;stable_at=sys_timer_ms();return 1;
}
// VBC exposes circular pointers, not a sample count.
static unsigned fifo_used(unsigned status){
    unsigned r=(status>>9)&511,w=status&511;
    if(r>=320||w>=320||(status&0x80000))return 320;
    return status&0x40000?0:(w+320-r)%320;
}
void feed_output(void){
    if(!route||paused||failed)return;
    static unsigned checked;
    unsigned now=sys_timer_ms();
    if(now-checked>=10){
    checked=now;
    int jack=local_jack();
    if(jack+1!=route){
        local_level(0);
        if(sys_timer_ms()-stable_at>=150){
            local_close();
            if(!open_route(jack))return;
        }else return;
    }
    stable_at=sys_timer_ms();
    local_level(volume);
    }
    volatile unsigned *v=(void*)0x40020000u;
    unsigned a=v[48],b=v[47];
    if((a|b)&0x80000)return;
    a=fifo_used(a);b=fifo_used(b);
    for(unsigned i=a>b?a:b;i<310 && rd!=wr;i++){
        int16_t *sample=pcm[rd++&65535];
        /* Safe loudness boost across all three audio routes:
         * - Speaker (route==1): ~600 Hz 1-pole HPF (a=236/256) strips sub-bass
         *   the tiny flip speaker can't radiate (saves Class-D current), plus
         *   stereo-linked AGC (target=6000, max 4.0x, fast attack / ~85 ms rel)
         *   and soft-knee ceiling at 6000 + 250 ms ramp -> +4.4 dB denser than
         *   d676b16 while peak stays ~5.9 dB BELOW crashing 1608fe9 (10922).
         * - Wired AUX (route==2): full-scale 1.0x (+6.0 dB vs old div=2);
         *   headphones take zero speaker Class-D current. */
        int s0=(int)sample[0],s1=(int)sample[1];
        if(route==1){
            int y0=(s0-spk_hp_x[0])+((spk_hp_y[0]*236)/256);
            int y1=(s1-spk_hp_x[1])+((spk_hp_y[1]*236)/256);
            spk_hp_x[0]=s0; spk_hp_x[1]=s1;
            if(y0>32767)y0=32767; else if(y0<-32768)y0=-32768;
            if(y1>32767)y1=32767; else if(y1<-32768)y1=-32768;
            spk_hp_y[0]=y0; spk_hp_y[1]=y1;
            int ay0=y0<0?-y0:y0, ay1=y1<0?-y1:y1;
            int ay=ay0>ay1?ay0:ay1;
            if(ay>spk_env){int d=(ay-spk_env)>>4; spk_env+=d?d:1;}
            else if(ay<spk_env){int d=(spk_env-ay)>>12; spk_env-=d?d:1; if(spk_env<512)spk_env=512;}
            int g=(6000*256)/spk_env;
            if(g>1024)g=1024; else if(g<16)g=16;
            int v0=(y0*g)/256, v1=(y1*g)/256;
            const int half=3000;
            int a0s=v0<0?-v0:v0, a1s=v1<0?-v1:v1;
            if(a0s>half){int ex=a0s-half; int c=half+(ex*half)/(half+ex); v0=v0>0?c:-c;}
            if(a1s>half){int ex=a1s-half; int c=half+(ex*half)/(half+ex); v1=v1>0?c:-c;}
            int gain_q8=256;
            if(spk_ramp<12000u){gain_q8=(int)((spk_ramp*256u)/12000u);spk_ramp++;}
            s0=(v0*gain_q8)/256;
            s1=(v1*gain_q8)/256;
        }
        v[1025]=volume?s0:0;
        v[1024]=volume?s1:0;
        int a0=(int)sample[0];
        unsigned mag=(unsigned)(a0<0?-a0:a0);
        if(mag>peak)peak=mag;
        if(++peak_samples==3072){
            unsigned bars=0;
            for(unsigned t=48;bars<13&&peak>=t;t+=t/2)bars++;
            audio_peaks[audio_cursor++&15]=bars;peak=peak_samples=0;
        }
    }
}
int direct_audio_space(void){
    if(failed)return -1;
    if(!ready&&!route){last_audio_err=bt_status?bt_status:"BT disconnected";return -1;}
    unsigned used=wr-rd;
    return used>=65536?0:(int)(65536u-used);
}
int direct_audio(unsigned op,const uint8_t *p,unsigned n,unsigned rate,unsigned ch,unsigned vol){
    volume=vol>100?100:vol;
    if(op==8||op==1||op==2){
        local_close();route=failed=0;rd=wr=spk_ramp=0;spk_env=4096;
        spk_hp_x[0]=spk_hp_x[1]=spk_hp_y[0]=spk_hp_y[1]=0;
        if(op==8)return 1;
        int jack=local_jack();
        if((jack==1||!ready)&&!open_route(jack))return 0;
    }
    if(failed||(!ready&&!route))return 0;
    switch(op){
    case 1:case 2:
        memset(&decoder,0,sizeof decoder);mp3dec_init(&decoder);
        memset(audio_peaks,0,sizeof audio_peaks);peak=peak_samples=0;
        rd=wr=phase=credit=ending=paused=spk_ramp=0;spk_env=4096;
        spk_hp_x[0]=spk_hp_x[1]=spk_hp_y[0]=spk_hp_y[1]=0;last=sys_timer_ms();
        last_audio_err="BT audio unavailable";return 1;
    case 3:break;
    case 4:if(route)local_level(volume);return 1;
    case 5:local_close();paused=1;return 1;
    case 6:if(route&&!open_route(local_jack()))return 0;paused=0;spk_ramp=0;spk_env=4096;spk_hp_x[0]=spk_hp_x[1]=spk_hp_y[0]=spk_hp_y[1]=0;last=sys_timer_ms();return 1;
    case 7:if(route){local_close();route=0;}ending=1;return 1;

    default:last_audio_err="Audio op error";return 0;
    }
    const int16_t *src=(const int16_t*)p;
    unsigned frames;
    if(!ch){
        mp3dec_frame_info_t info={0};
        feed_output();
        frames=mp3dec_decode_frame(&decoder,p,n,decoded,&info);
        feed_output();
        if(info.frame_bytes<=0){last_audio_err="MP3 decode error";return 0;}
        if(!frames)return 1;
        if(info.hz>=8000&&info.hz<=48000)rate=(unsigned)info.hz;
        src=decoded;ch=info.channels;
    }else frames=n/(2*ch);
    if(!ch||ch>2||rate<8000||rate>48000){last_audio_err="Audio format error";return 0;}
    for(unsigned i=0;i<frames;i++){
        int target=route?48000:44100;
        while(phase<(unsigned)target){
            if(wr-rd>=65536){last_audio_err="Audio buffer full";return 2;}
            int16_t *out=pcm[wr++&65535];
            for(unsigned c=0;c<2;c++){
                int a=src[i*ch+c%ch],b=i+1<frames?src[(i+1)*ch+c%ch]:a;
                out[c]=a+(int)(((b-a)/2)*(int)phase)/(target/2);
            }
            phase+=rate;
        }
        phase-=target;
    }
    return 1;
}
static void stream(void){
    waiting=0;
    if(route||!ready||paused)return;
    uint8_t payload[900];
    int16_t block[256];
    int mtu=a2dp_max_media_payload_size(cid,seid);
    if(mtu>900)mtu=900;
    int bytes=12+2*enc.params.s16BitPool,n=1,count=0;
    if(bytes<=0)return;
    while(n+bytes<=mtu && count<12 && credit>=128000 && wr!=rd && (wr-rd>=128||ending)){
        for(int i=0;i<128;i++){
            for(int c=0;c<2;c++){
                int bv=rd==wr?0:(pcm[rd&65535][c]*(int)volume)/100;
                if(bv>32767)bv=32767; else if(bv<-32768)bv=-32768;
                block[i*2+c]=(int16_t)bv;
            }
            for(int c=0;c<2;c++){
                int v=block[i*2+c];
                unsigned magnitude=v<0?-v:v;
                if(magnitude>peak)peak=magnitude;
            }
            if(++peak_samples==3072){
                unsigned bars=0;
                for(unsigned threshold=48;bars<13 && peak>=threshold;threshold+=threshold/2)bars++;
                audio_peaks[audio_cursor++&15]=bars;
                peak=peak_samples=0;
            }
            if(rd!=wr)rd++;
        }
        codec->encode_signed_16(&enc,block,payload+n);
        n+=bytes;count++;credit-=128000;
    }
    if(count){
        payload[0]=count;
        a2dp_source_stream_send_media_payload_rtp(cid,seid,0,stamp,payload,n);
        stamp+=128*count;
    }
}
extern int btkeys_ready(void);
extern int btkeys_save(const uint8_t *sec512);
enum { BT_MAX_SAVED = 6 };
typedef struct {
    uint8_t addr[6];
    uint8_t key[16];
    uint8_t type;
    uint8_t valid;
    char name[20];
} bt_saved_t;
static bt_saved_t bt_saved[BT_MAX_SAVED];
static unsigned bt_fnv1a(const uint8_t *p,unsigned n){
    unsigned h=2166136261u;
    for(unsigned i=0;i<n;i++){h^=p[i];h*=16777619u;}
    return h;
}
static void bt_keys_persist(void){
    if(!btkeys_ready())return;
    uint8_t sec[512];
    memset(sec,0,sizeof sec);
    memcpy(sec,"BTKEYSV1",8);
    sec[8]=1;
    memcpy(sec+16,bt_saved,sizeof bt_saved);
    unsigned sum=bt_fnv1a(sec+16,496);
    sec[12]=sum;sec[13]=sum>>8;sec[14]=sum>>16;sec[15]=sum>>24;
    btkeys_save(sec);
}
void bt_keys_load(const uint8_t *sec){
    if(!sec||memcmp(sec,"BTKEYSV1",8))return;
    unsigned stored=(unsigned)sec[12]|((unsigned)sec[13]<<8)|((unsigned)sec[14]<<16)|((unsigned)sec[15]<<24);
    if(stored!=bt_fnv1a(sec+16,496))return;
    memcpy(bt_saved,sec+16,sizeof bt_saved);
    for(int i=0;i<BT_MAX_SAVED;i++){
        bt_saved[i].name[19]=0;
        if(bt_saved[i].valid>1)bt_saved[i].valid=0;
    }
}
int bt_saved_count(void){
    int n=0;
    for(int i=0;i<BT_MAX_SAVED;i++)if(bt_saved[i].valid)n++;
    return n;
}
static void sd_db_noop(void){}
static void sd_db_addr(bd_addr_t a){(void)a;}
static int sd_db_get(bd_addr_t a,link_key_t key,link_key_type_t *type){
    for(int i=0;i<BT_MAX_SAVED;i++){
        if(bt_saved[i].valid && !memcmp(bt_saved[i].addr,a,6)){
            memcpy(key,bt_saved[i].key,16);
            if(type)*type=(link_key_type_t)bt_saved[i].type;
            return 1;
        }
    }
    return 0;
}
static void sd_db_put(bd_addr_t a,link_key_t key,link_key_type_t type){
    int slot=-1;
    for(int i=0;i<BT_MAX_SAVED;i++){
        if(bt_saved[i].valid && !memcmp(bt_saved[i].addr,a,6)){slot=i;break;}
    }
    if(slot<0){
        for(int i=0;i<BT_MAX_SAVED;i++)if(!bt_saved[i].valid){slot=i;break;}
    }
    if(slot<0)slot=0;
    memcpy(bt_saved[slot].addr,a,6);
    memcpy(bt_saved[slot].key,key,16);
    bt_saved[slot].type=(uint8_t)type;
    bt_saved[slot].valid=1;
    for(unsigned i=0;i<nearby_count;i++){
        if(!memcmp(addr[i],a,6)){
            const char *src=nearby[i];
            if(src[0]=='*'&&src[1]==' ')src+=2;
            unsigned k=0;
            while(src[k]&&k<19){bt_saved[slot].name[k]=src[k];k++;}
            bt_saved[slot].name[k]=0;
            break;
        }
    }
    if(!bt_saved[slot].name[0])memcpy(bt_saved[slot].name,bd_addr_to_str(a),18);
    bt_keys_persist();
}
static void sd_db_del(bd_addr_t a){
    for(int i=0;i<BT_MAX_SAVED;i++){
        if(bt_saved[i].valid && !memcmp(bt_saved[i].addr,a,6)){
            memset(&bt_saved[i],0,sizeof bt_saved[i]);
            bt_keys_persist();
            return;
        }
    }
}
static int sd_db_it_init(btstack_link_key_iterator_t *it){it->context=(void*)(uintptr_t)0;return 1;}
static int sd_db_it_next(btstack_link_key_iterator_t *it,bd_addr_t a,link_key_t key,link_key_type_t *type){
    unsigned idx=(unsigned)(uintptr_t)it->context;
    while(idx<BT_MAX_SAVED){
        if(bt_saved[idx].valid){
            memcpy(a,bt_saved[idx].addr,6);
            memcpy(key,bt_saved[idx].key,16);
            if(type)*type=(link_key_type_t)bt_saved[idx].type;
            it->context=(void*)(uintptr_t)(idx+1);
            return 1;
        }
        idx++;
    }
    return 0;
}
static void sd_db_it_done(btstack_link_key_iterator_t *it){(void)it;}
static const btstack_link_key_db_t sd_link_key_db={
    sd_db_noop,sd_db_addr,sd_db_noop,sd_db_get,sd_db_put,sd_db_del,
    sd_db_it_init,sd_db_it_next,sd_db_it_done
};
static void seed_saved_nearby(void){
    for(int i=0;i<BT_MAX_SAVED && nearby_count<6;i++){
        if(!bt_saved[i].valid)continue;
        int dup=0;
        for(unsigned j=0;j<nearby_count;j++)if(!memcmp(addr[j],bt_saved[i].addr,6))dup=1;
        if(dup)continue;
        unsigned k=nearby_count++;
        memcpy(addr[k],bt_saved[i].addr,6);
        nearby[k][0]='*';nearby[k][1]=' ';
        unsigned c=0;
        while(bt_saved[i].name[c]&&c<15){nearby[k][2+c]=bt_saved[i].name[c];c++;}
        nearby[k][2+c]=0;
    }
}
static void idle(const char *msg){
    ready=waiting=configured=0;if(!route)rd=wr=0;scan_state=2;bt_status=msg;last_audio_err=msg;
}
void direct_key(int action){
    if(scan_state==8 && action==1){if(!a2dp_source_disconnect(cid)){ready=0;bt_status="Disconnecting";}return;}
    if(scan_state!=2)return;
    if(!action){
        selected=nearby_count=0;
        seed_saved_nearby();
        if(gap_inquiry_start(5)){bt_status=nearby_count?"Select saved":"Scan failed";return;}
        scan_state=6;bt_status="Scanning...";
    }else if(nearby_count){
        if(action==1){
            scan_state=7;bt_status="Connecting...";
            if(a2dp_source_establish_stream(addr[selected],&cid))idle("Connect failed");
        }else selected=(selected+(action==2?nearby_count-1:1))%nearby_count;
    }
}
static void event(uint8_t type,uint16_t channel,uint8_t *p,uint16_t size){
    if(type!=4)return;
    switch(p[0]){
    case BTSTACK_EVENT_STATE:
        if(btstack_event_state_get_state(p)==HCI_STATE_WORKING){idle("Ready");direct_key(0);}
        break;
    case GAP_EVENT_INQUIRY_RESULT:{
        bd_addr_t a;gap_event_inquiry_result_get_bd_addr(p,a);
        unsigned i=nearby_count;
        int existed=0;
        for(unsigned j=0;j<nearby_count;j++)if(!memcmp(addr[j],a,6)){i=j;existed=1;break;}
        if(!existed){
            if(nearby_count==6)return;
            i=nearby_count++;
            memcpy(addr[i],a,6);memcpy(nearby[i],bd_addr_to_str(a),18);
        }
        if(gap_event_inquiry_result_get_name_available(p)){
            unsigned n=gap_event_inquiry_result_get_name_len(p);
            if(n>17)n=17;
            if(n && !existed){memcpy(nearby[i],gap_event_inquiry_result_get_name(p),n);nearby[i][n]=0;}
            for(int s=0;s<BT_MAX_SAVED;s++){
                if(bt_saved[s].valid && !memcmp(bt_saved[s].addr,a,6) && n){
                    unsigned c=n>19?19:n;
                    if(memcmp(bt_saved[s].name,gap_event_inquiry_result_get_name(p),c)){
                        memcpy(bt_saved[s].name,gap_event_inquiry_result_get_name(p),c);
                        bt_saved[s].name[c]=0;
                        bt_keys_persist();
                    }
                }
            }
        }
        break;}
    case GAP_EVENT_INQUIRY_COMPLETE:idle(nearby_count?"Select headphones":"None found");break;
    case HCI_EVENT_USER_CONFIRMATION_REQUEST:{
        bd_addr_t a;hci_event_user_confirmation_request_get_bd_addr(p,a);
        if(scan_state==7 && selected<nearby_count && !memcmp(a,addr[selected],6))
            gap_ssp_confirmation_response(a);
        else gap_ssp_confirmation_negative(a);
        break;}
    case HCI_EVENT_DISCONNECTION_COMPLETE:idle("Disconnected");break;
    case HCI_EVENT_A2DP_META:
        switch(p[2]){
        case A2DP_SUBEVENT_SIGNALING_CONNECTION_ESTABLISHED:
            if(a2dp_subevent_signaling_connection_established_get_status(p))idle("Pair failed");
            break;
        case A2DP_SUBEVENT_SIGNALING_MEDIA_CODEC_SBC_CONFIGURATION:{
            unsigned pool=a2dp_subevent_signaling_media_codec_sbc_configuration_get_max_bitpool_value(p);
            if(pool<2 || pool>35 || a2dp_subevent_signaling_media_codec_sbc_configuration_get_sampling_frequency(p)!=44100 || a2dp_subevent_signaling_media_codec_sbc_configuration_get_num_channels(p)!=2){configured=0;break;}
            codec=btstack_sbc_encoder_bluedroid_init_instance(&enc);
            configured=!codec->configure(&enc,SBC_MODE_STANDARD,16,8,SBC_ALLOCATION_METHOD_LOUDNESS,44100,pool,SBC_CHANNEL_MODE_STEREO);
            break;}
        case A2DP_SUBEVENT_STREAM_ESTABLISHED:
            if(a2dp_subevent_stream_established_get_status(p)||!configured||a2dp_source_start_stream(cid,seid))idle("Stream failed");
            break;
        case A2DP_SUBEVENT_STREAM_STARTED:
            if(configured){ready=1;bt_status="Audio connected";scan_state=8;last=sys_timer_ms();}
            break;
        case A2DP_SUBEVENT_STREAMING_CAN_SEND_MEDIA_PACKET_NOW:stream();break;
        case A2DP_SUBEVENT_STREAM_SUSPENDED:ready=0;bt_status="BT suspended";last_audio_err="BT suspended";break;
        case A2DP_SUBEVENT_STREAM_RELEASED:
        case A2DP_SUBEVENT_SIGNALING_CONNECTION_RELEASED:idle("Disconnected");break;
        }
    }
}
void direct_start(void){
    static btstack_packet_callback_registration_t cb;
    static uint8_t caps[]={0x22,0x15,2,35},config[4],record[256];
    btstack_memory_init();
    btstack_run_loop_init(btstack_run_loop_embedded_get_instance());
    hci_init(&transport,NULL);
    hci_set_link_key_db(&sd_link_key_db);
    hci_set_inquiry_mode(INQUIRY_MODE_RSSI_AND_EIR);
    gap_set_local_name("Classic TA-1480");
    gap_ssp_set_io_capability(SSP_IO_CAPABILITY_NO_INPUT_NO_OUTPUT);

    l2cap_init();sdp_init();a2dp_source_init();
    a2dp_source_register_packet_handler(event);
    avdtp_stream_endpoint_t *ep=a2dp_source_create_stream_endpoint(AVDTP_AUDIO,AVDTP_CODEC_SBC,caps,4,config,4);
    if(!ep){bt_status="No endpoint";return;}
    seid=avdtp_local_seid(ep);
    a2dp_source_create_sdp_record(record,sdp_create_service_record_handle(),AVDTP_SOURCE_FEATURE_MASK_PLAYER,NULL,NULL);
    sdp_register_service(record);gap_connectable_control(0);
    cb.callback=event;hci_add_event_handler(&cb);
    boot_ms=sys_timer_ms();live=1;hci_power_control(HCI_POWER_ON);
    size_t n;const uint8_t *p=ums9117_cm4_setup_rx_prefix(&n);
    for(size_t i=0;i<n;i++)if(ingest(p[i]))live=0;
}
int direct_is_live(void){return live||route;}
void direct_poll(void){
    feed_output();
    if(!live)return;
    if(scan_state==6 && hci_get_state()!=HCI_STATE_WORKING && sys_timer_ms()-boot_ms>15000){
        live=0;scan_state=4;bt_status="Radio timeout";return;
    }
    if(pump()){live=ready=0;scan_state=4;bt_status="CM4 link error";last_audio_err="CM4 link error";return;}
    btstack_run_loop_embedded_execute_once();
    if(route||!ready)return;
    unsigned now=sys_timer_ms(),dt=now-last;last=now;
    if(dt>100)dt=100;
    if(paused||wr==rd){credit=0;return;}
    credit+=dt*44100;
    if(credit>4410000)credit=4410000;
    if(!waiting && credit>=512000 && (wr-rd>=512||ending)){
        waiting=1;a2dp_source_stream_endpoint_request_can_send_now(cid,seid);
    }
}

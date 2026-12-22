// TA-1480 HW3.0, 24.00.17.00. Both stock routes select DALR (Headset=0x66, Handsfree=0x55).
// Stock kernel.bin proves external speaker PA is AP GPIO 114 active-high (GPIO_PROD id=31,
// table 0x814843ac; pinmux 0x402a0224=0x30 at 0x8148abd4), pulsed mode 2 (H-L-H) by
// codec_hp_pa_ctl -> codec_ext_pa_ctl(2) at 0x80bff3c0, disabled LOW + 1 ms wait.
#include "sc2720.inc"
#ifndef LA_SPK_REGS_DEFINED
#define LA_SPK_MUX_REG  (*(volatile unsigned *)0x402a0224u)
#define LA_SPK_DATA_REG (*(volatile unsigned *)0x40280380u)
#define LA_SPK_DMSK_REG (*(volatile unsigned *)0x40280384u)
#define LA_SPK_DIR_REG  (*(volatile unsigned *)0x40280388u)
#endif
#define LA_SPK_BIT 4u /* 1u << (114 & 15), bank 7 = 0x40280000 + 7 * 0x80 */
#define LA_SPK_MUX_MASK 0x30u
static struct regmap local_map;
static struct ums9117_sc2720_codec local_codec={&local_map,0};
static volatile unsigned *const la_aon=(void*)0x402e0000u,*const la_clk=(void*)0x402d0258u;
static volatile unsigned *const la_aud=(void*)0x40000000u,*const la_vbc=(void*)0x40020000u;
static const unsigned la_masks[]={1,3,1,65536};
static unsigned la_saved[4],la_gates,la_old[11],la_on,la_wired;
static unsigned la_spk_on,la_spk_mux,la_spk_dmsk,la_spk_dir,la_spk_data;
static volatile unsigned *const la_regs[]={la_aud+3,la_aud+2,la_vbc+14,la_vbc+15,la_vbc+16,la_vbc+57,
    la_aud+4,la_aud+5,la_aud+14,la_aud+15,la_vbc+17};
static void spk_pa_enable(void){
    la_spk_mux=LA_SPK_MUX_REG;
    la_spk_dmsk=LA_SPK_DMSK_REG;
    la_spk_dir=LA_SPK_DIR_REG;
    la_spk_data=LA_SPK_DATA_REG;
    la_spk_on=1;
    if((la_spk_mux&LA_SPK_MUX_MASK)!=LA_SPK_MUX_MASK)
        LA_SPK_MUX_REG=(la_spk_mux&~LA_SPK_MUX_MASK)|LA_SPK_MUX_MASK;
    LA_SPK_DMSK_REG|=LA_SPK_BIT;
    LA_SPK_DATA_REG&=~LA_SPK_BIT;
    LA_SPK_DIR_REG|=LA_SPK_BIT;
    sys_wait_ms(1);
    /* Mode 2 (two rising edges: H-L-H) matches TA-1480 codec_ext_pa_ctl(2). */
    LA_SPK_DATA_REG|=LA_SPK_BIT;
    sys_wait_us(3);
    LA_SPK_DATA_REG&=~LA_SPK_BIT;
    sys_wait_us(3);
    LA_SPK_DATA_REG|=LA_SPK_BIT;
    sys_wait_us(3);
}
static void spk_pa_disable(void){
    if(!la_spk_on)return;
    LA_SPK_DMSK_REG|=LA_SPK_BIT;
    LA_SPK_DATA_REG&=~LA_SPK_BIT;
    sys_wait_ms(1);
    LA_SPK_DATA_REG=(LA_SPK_DATA_REG&~LA_SPK_BIT)|(la_spk_data&LA_SPK_BIT);
    LA_SPK_DIR_REG=(LA_SPK_DIR_REG&~LA_SPK_BIT)|(la_spk_dir&LA_SPK_BIT);
    LA_SPK_DMSK_REG=(LA_SPK_DMSK_REG&~LA_SPK_BIT)|(la_spk_dmsk&LA_SPK_BIT);
    if((la_spk_mux&LA_SPK_MUX_MASK)!=LA_SPK_MUX_MASK)
        LA_SPK_MUX_REG=(LA_SPK_MUX_REG&~LA_SPK_MUX_MASK)|(la_spk_mux&LA_SPK_MUX_MASK);
    la_spk_on=0;
}
static void local_clocks_off(void){
    la_aon[0x2000/4]=la_gates;
    for(int i=0;i<4;i++)la_clk[i]=(la_clk[i]&~la_masks[i])|la_saved[i];
}
void local_close(void){
    if(!la_on)return;
    spk_pa_disable();
    la_aud[3]|=0x4000;
    for(int i=0;i<25 && (la_aud[8]&3)!=2;i++)sys_wait_ms(1);
    if(la_on==2)ums9117_sc2720_codec_close_headphones(&local_codec);
    la_aud[0]&=~5u;
    la_vbc[6]&=~3u;la_vbc[0]=1;la_vbc[0]=2;la_vbc[50]&=~3u;
    while(local_map.count){
        __typeof__(local_map.data[0]) s=local_map.data[--local_map.count];
        unsigned a=0x40608000u+s.offset;
        if(s.offset==SC2720_ANA_STS2){
            adi_write(a,s.old&SC2720_STS2_RESTORE_MASK);
        }else adi_write(a,(adi_read(a)&~s.mask)|(s.old&s.mask));
    }
    for(int i=10;i>=0;i--)*la_regs[i]=la_old[i];
    (void)la_aud[3];
    if(jack_count==JACK_COUNT)for(unsigned i=0;i<JACK_COUNT;i++){
        const struct jack_field *f=jack_fields+i;
        unsigned addr=0x40608000u+f->offset;
        adi_write(addr,(adi_read(addr)&~f->mask)|f->value);
    }
    local_clocks_off();
    la_on=0;
}
void local_level(unsigned volume){
    static const unsigned char curves[2][9]={{71,58,52,47,42,38,34,30,26},{86,75,65,55,51,47,43,35,27}};
    if(!la_on)return;
    unsigned idx=volume?(volume-1)*9/100:0;
    unsigned gain=volume?curves[la_wired][idx>8?8:idx]:127;
    unsigned prev=la_vbc[17],next=(prev&~65535u)|0xc000|(gain<<7)|gain;
    if(prev!=next)la_vbc[17]=next;
}
int local_jack(void){return jack_count==JACK_COUNT?!!(eic_read()&4096):-1;}
const char *local_open(int wired,unsigned volume){
    local_close();
    if(local_jack()!=wired)return "Check audio jack";
    if((la_aon[8]&0xc3cf0u)||(la_aon[2]&0x1c0000u))return "Audio busy";
    la_gates=0xe0000u&~la_aon[0];
    for(int i=0;i<4;i++){
        la_saved[i]=la_clk[i]&la_masks[i];
        la_clk[i]&=~la_masks[i];
    }
    la_aon[0x1000/4]=la_gates;
    sys_wait_ms(5);
    if((la_aon[0]&0xe0000)!=0xe0000 || (la_aud[0]&15)||(la_vbc[6]&65535)||
       (la_vbc[50]&255)||la_vbc[40]||(adi_read(0x40608724)&0x3fff)||
       (adi_read(0x40608728)&0x3c0)||(adi_read(0x40608c14)&0x3100)){
        local_clocks_off();return "Codec busy";
    }
    for(int i=0;i<11;i++)la_old[i]=*la_regs[i];
    la_on=1;la_wired=wired;
    la_aud[4]=256;la_aud[5]=8;la_aud[14]=0x9999;la_aud[15]=1;
    la_aud[3]=0xc0b1;la_aud[2]=(la_old[1]&~0x598au)|0x180;
    la_vbc[14]=0;la_vbc[15]&=~0x1c0u;la_vbc[16]=0;la_vbc[57]=0xa0a0;
    local_level(volume);
    la_vbc[0]=1;la_vbc[0]=2;la_vbc[50]|=3;la_vbc[6]|=3;
    const char *err="Codec power error";
    if(regmap_update_bits(&local_map,0xde8,256,256)||ums9117_sc2720_codec_power_up(&local_codec))goto fail;
    // Reapply the detector after the audio reset.
    for(unsigned i=0;i<JACK_COUNT;i++)
        if(regmap_update_bits(&local_map,jack_fields[i].offset,jack_fields[i].mask,jack_fields[i].value))goto fail;
    err="DC calibration";
    if(ums9117_sc2720_calibrate_headphones(NULL,&local_map))goto fail;
    err="Output setup error";
    la_on=2;
    if(ums9117_sc2720_codec_open_headphones(&local_codec))goto fail;
    if(local_jack()!=wired){err="Jack changed";goto fail;}
    if(regmap_update_bits(&local_map,SC2720_ANA_CDC4,255,wired?0x66:0x55))goto fail;
    for(int i=0;i<192;i++){la_vbc[1025]=0;la_vbc[1024]=0;}
    la_aud[0]|=5;la_aud[3]&=~0x4000u;
    if(!wired){sys_wait_ms(10);spk_pa_enable();}
    return NULL;
fail:
    local_close();
    return err;
}

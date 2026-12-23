#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include "common.h"
#include "syscode.h"
#include "efuse.h"
#include "lid.h"
int flip_level(void);
unsigned input_bank(unsigned n);
extern uint32_t last_panel_probe;
#include "ryanos_flip_ui.h"
#ifdef CLASSIC_STANDALONE
uint16_t *g_camera_fb;
#endif

#define PMIC_TORCH_REG    0x40608df4u
#define PMIC_LDO_VIBR_REG 0x40608e00u

int eic_read(void);
int ta1480_panel(int cover, void *fb);
void ta1480_panel_sleep(int sleep);
void ta1480_wait_frame(void);
#ifdef CLASSIC_STANDALONE
#define TA1480_HW_WFI         1
#define TA1480_HW_PANEL_SLEEP 1
#define TA1480_HW_SD_SLEEP    1
#define TA1480_HW_USB_PD      1
#if TA1480_HW_SD_SLEEP
void sdio_power_sleep(void);
int sdio_is_slept(void);
#endif
#if TA1480_HW_WFI
#include "ta1480/power_dfs.h"
#include "ta1480/ca7_sleep.h"
#endif
#endif
uint32_t adi_read(uint32_t addr);
void adi_write(uint32_t addr, uint32_t val);

#ifdef CLASSIC_STANDALONE
/* UMS9117 digital playback check. Keep DAC muted, leave the analog
 * outputs and pin mux untouched. Never take over another audio owner. */
static const char *aux_probe(void) {
    volatile unsigned *aon=(volatile unsigned *)0x402e0000u;
    volatile unsigned *clk=(volatile unsigned *)0x402d0258u;
    volatile unsigned *aud=(volatile unsigned *)0x40000000u;
    volatile unsigned *vbc=(volatile unsigned *)0x40020000u;
    const unsigned masks[]={1,3,1,65536};
    unsigned saved[4], gates=0xe0000u & ~aon[0];
    if(aon[8]&0xc3cf0u)return "AUX owner busy";
    if(aon[2]&0x1c0000u)return "AUX in reset";
    if((aon[0]&0x40000u) && (aud[0]&15))return "DAC busy";
    if((aon[0]&0x80000u) && ((vbc[6]&65535)||(vbc[50]&255)))return "VBC busy";
    const char *msg="AUX clock error";
    for(unsigned i=0;i<4;i++){
        saved[i]=clk[i]&masks[i];
        clk[i]=clk[i]&~masks[i];
    }
    aon[0x1000/4]=gates;
    if((aon[0]&0xe0000u)!=0xe0000u)goto release;
    sys_wait_ms(5);
    if((aud[0]&15)||(vbc[6]&65535)||(vbc[50]&255)||vbc[0xa0/4]){
        msg="AUX block busy";
        goto release;
    }
    /* Snapshot changed fields before the silence burst. */
    volatile unsigned *regs[]={aud+3,aud+2,vbc+14,vbc+15,vbc+16,vbc+57};
    unsigned old[6];
    for(unsigned i=0;i<6;i++)old[i]=*regs[i];
    aud[3]=0xc0b1; /* 48 kHz muted */
    aud[2]=(old[1]&~0x598au)|0x180;
    vbc[14]=0; vbc[15]=0; vbc[16]=0; vbc[57]=0xa0a0;
    vbc[0]=1; vbc[0]=2;
    vbc[50]|=3; vbc[6]|=3;
    for(unsigned i=0;i<192;i++){vbc[0x1004/4]=0; vbc[0x1000/4]=0;}
    unsigned l=vbc[48],r=vbc[47];
    msg="AUX fill error";
    if(!(l&0xc0000)&&!(r&0xc0000)&&(l&511)==192&&(r&511)==192){
        aud[0]|=5;
        sys_wait_ms(12);
        msg=(vbc[48]&vbc[47]&0x40000)?"AUX FIFO OK":"AUX drain error";
        aud[0]&=~5u;
    }
    vbc[6]&=~3u;
    vbc[0]=1; vbc[0]=2;
    vbc[50]&=~3u;
    for(int i=5;i>=0;i--)*regs[i]=old[i];
    (void)aud[3];
release:
    aon[0x2000/4]=gates;
    for(unsigned i=0;i<4;i++)clk[i]=(clk[i]&~masks[i])|saved[i];
    return msg;
}

/* SC2720 codec jack_detect_fields, then EIC12. No output stage. */
static const struct jack_field { unsigned short offset, mask, value; } jack_fields[] = {
    {0xc08,0x10,0x10}, {0x838,4,4},
    {0x730,0xa0f,0xa02}, {0x734,0xffff,0xce05}, {0x738,0x7f4,0x534},
    {0x700,0x44,0x40}, {0x700,0x8000,0x8000}, {0x700,1,1},
    {0x284,0x1000,0x1000}
};
#define JACK_COUNT (sizeof jack_fields / sizeof jack_fields[0])
static unsigned jack_saved[JACK_COUNT], jack_count;

static void jack_restore(void) {
    while (jack_count) {
        const struct jack_field *f = &jack_fields[--jack_count];
        unsigned addr = 0x40608000u + f->offset;
        adi_write(addr, (adi_read(addr) & ~f->mask) | jack_saved[jack_count]);
    }
}

static const char *jack_begin(void) {
    if (adi_read(0x40608c00) != 0xa003 || adi_read(0x40608c04) != 0x2720)
        return "Jack chip ID error";
    while (jack_count < JACK_COUNT) {
        const struct jack_field *f = &jack_fields[jack_count];
        unsigned addr = 0x40608000u + f->offset;
        unsigned old = adi_read(addr);
        jack_saved[jack_count++] = old & f->mask;
        adi_write(addr, (old & ~f->mask) | f->value);
        if ((adi_read(addr) & f->mask) != f->value) {
            jack_restore();
            return "Jack setup error";
        }
    }
    return NULL;
}
#include "ta1480/local_audio.inc"
#endif

/* Strictly isolate bit 1 so EIC Pin 9 (Key 8) never masquerades as Power! */
static inline int read_power_button(void) {
    return ((eic_read() >> 1) & 1) ^ 1;
}

static void hw_set_brightness(int pct) {
    if (pct < 10) pct = 10;
    if (pct > 100) pct = 100;
    sys_brightness((unsigned)pct);
}

static void hw_set_torch(int on, int level) {
    uint32_t cur = adi_read(PMIC_TORCH_REG);
    if (on) {
        if (level < 0) level = 0;
        if (level > 15) level = 15;
        adi_write(PMIC_TORCH_REG, (cur & ~0x800fu) | 0x8000u | (uint32_t)level);
    } else {
        adi_write(PMIC_TORCH_REG, cur & ~0x8000u);
    }
}

static void hw_set_vibe(int on) {
    uint32_t val = adi_read(PMIC_LDO_VIBR_REG);
    if (on) {
        val = (val & ~0x7u) | 5u; /* ~3.3V crisp rumble */
        val &= ~0x300u;           /* clear LDO_VIBR_PD & SLP_LDOVIBR_PD_EN */
    } else {
        val |= 0x300u;
    }
    adi_write(PMIC_LDO_VIBR_REG, val);
}

static int g_exit = 0;
static void hw_request_exit(void) {
    g_exit = 1;
}

static void read_hw_info(rf_hw_info_t *info) {
    memset(info, 0, sizeof(*info));
    info->is_real_hw = 1;
    info->chip_id = sys_data.chip_id;
    info->lcd_id  = sys_data.lcd_id;
    info->aon_sec = MEM4(0x402e0568u);
    info->sec_gate1 = (int)(info->aon_sec & 1u);

    efuse_init();
    info->efuse_r0 = efuse_read(0, 0);
    info->efuse_r1 = efuse_read(1, 0);
    info->efuse_r2 = efuse_read(2, 1);
    efuse_off();

    if (((info->efuse_r1 << 30) & 0x80000000u) != 0) {
        info->sec_gate2 = ((info->efuse_r0 >> 22) == 0x3FFu && ((~info->efuse_r1 & 0x3Fu) == 0)) ? 1 : 0;
    } else {
        info->sec_gate2 = (((info->efuse_r0 >> 6) & 0xFFFFu) == 0xFFFFu) ? 1 : 0;
    }
}

static rf_key_t map_key(int code) {
    switch (code & 0x7fff) {
        case 0x01: return RF_KEY_DIAL;
        case 0x04: return RF_KEY_UP;
        case 0x05: return RF_KEY_DOWN;
        case 0x06: return RF_KEY_LEFT;
        case 0x07: return RF_KEY_RIGHT;
        case 0x08: return RF_KEY_LSOFT;
        case 0x09: return RF_KEY_RSOFT;
        case 0x0d: return RF_KEY_OK;
        case 0x23: return RF_KEY_HASH;
        case 0x24: return RF_KEY_VOL_UP;
        case 0x25: return RF_KEY_VOL_DOWN;
        case 0x2a: return RF_KEY_STAR;
        case 0x30: return RF_KEY_0;
        case 0x31: return RF_KEY_1;
        case 0x32: return RF_KEY_2;
        case 0x33: return RF_KEY_3;
        case 0x34: return RF_KEY_4;
        case 0x35: return RF_KEY_5;
        case 0x36: return RF_KEY_6;
        case 0x37: return RF_KEY_7;
        case 0x38: return RF_KEY_8;
        case 0x39: return RF_KEY_9;
        default:   return RF_KEY_NONE;
    }
}

void lcd_appinit(void) {
    struct sys_display *disp = &sys_data.display;
    disp->w2 = disp->w1;
    disp->h2 = disp->h1;
}

void keytrn_init(void) {
    uint8_t keymap[64];
    int i, flags = sys_getkeymap(keymap);
    (void)flags;
    for (i = 0; i < 64; i++) {
        sys_data.keytrn[0][i] = keymap[i];
        sys_data.keytrn[1][i] = (uint16_t)(keymap[i] | (1 << 15));
    }
}

/* Bounded ADI bridge write for read-only PMIC eFuse guard/index control. */
static int write_pmic(unsigned off, uint32_t val) {
    volatile uint32_t *status = (volatile uint32_t *)0x40600030u;
    for (unsigned spin = 0; spin < 4096; ++spin) {
        if (!(*status & 0x800u)) {
            *(volatile uint32_t *)(0x40608000u + off) = val;
            return 0;
        }
    }
    return -1;
}

/* Fixed-width local timestamp in the RAM copy only. */
static const volatile uint8_t clock_slot[16] = "TKFclock";

/* The ADI bridge accepts an address in its read-request port. Avoid an
   unbounded wait if the gauge fails to return a sample. */
static int read_pmic(unsigned off) {
    volatile uint32_t *request = (volatile uint32_t *)0x40600028u;
    volatile uint32_t *reply = (volatile uint32_t *)0x4060002cu;
    *request = 0x40608000u + off;
    for (unsigned spin=0;spin<4096;spin++) {
        uint32_t v=*reply;
        if (!(v & 0x80000000u)) return (int)(v & 0xffff);
    }
    return -1;
}

static void pwr_utoa(uint32_t v, char *out) {
    char tmp[12]; int n = 0;
    do { tmp[n++] = (char)('0' + (v % 10u)); v /= 10u; } while (v && n < 11);
    while (n > 0) *out++ = tmp[--n];
    *out = 0;
}

int main(void) {
    struct sys_display *disp = &sys_data.display;
    unsigned w = disp->w2, h = disp->h2;
    size_t fb_bytes = (size_t)w * (size_t)h * 2u;
    uint8_t *fb_mem = malloc(fb_bytes + 31u);
    if (!fb_mem) {
        printf("[-] Out of DRAM for %ux%u framebuffer\n", w, h);
        return 1;
    }
    uint16_t *fb = (uint16_t *)(fb_mem + (-(intptr_t)fb_mem & 31));
#ifdef CLASSIC_STANDALONE
    g_camera_fb = fb;
#endif

    sys_framebuffer(fb);
    sys_start();

    rf_hw_ops_t ops = {
        .set_brightness = hw_set_brightness,
        .set_torch      = hw_set_torch,
        .set_vibe       = hw_set_vibe,
        .request_exit   = hw_request_exit,
    };
    rf_hw_info_t info;
    read_hw_info(&info);

    static rf_state_t state;
    rf_init(&state, &ops, &info);
    rf_begin_boot(&state, sys_timer_ms());
    state.brightness = sys_data.brightness ? (int)sys_data.brightness : 85;

    if (clock_slot[11] && clock_slot[12]) {
        rf_set_clock(&state, clock_slot[8], clock_slot[9], clock_slot[10],
                     clock_slot[11], clock_slot[12],
                     clock_slot[13] + 256 * clock_slot[14], clock_slot[15]);
    }

    power_state_t power = {0};
    int pb_prev = 0, pb_ignore_exit = 0;
    uint32_t pb_down_at = 0;
    const int dual = w == 240 && h == 320 && info.lcd_id == 0x9307 && sys_data.spi;
    int outer = 0, failed = 0;
    cover_timer_t timer = {0};
    /* Verified TA-1480 HW3.0 GPIO 45 (bank 2 bit 13 = 0x2000): 1 = open, 0 = closed
       (from hw-1797857518065437634.txt, split-1797857645783130618.txt, stock kernel.bin 0xa7e4e0).
       Never capture flip_level() at boot, or booting closed inverts both displays! */
    lid_t lid = lid_start(dual ? 1 : 0);
    int side_down = 0, side_fired = 0;
    uint32_t side_down_at = 0;
#ifdef CLASSIC_STANDALONE
    extern void direct_poll(void);
    extern int direct_is_live(void);
    extern int rf_music_active(void);
    extern int rf_music_playing(void);
    extern int rf_music_consume_wake(void);
    extern int rf_ui_animating(const rf_state_t *s);
    uint32_t last_activity_ms = sys_timer_ms(), last_render_ms = 0;
    int dimmed = 0, force_draw = 1;
#define sys_wait_ms(n) do { \
    if (!direct_is_live()) { sys_wait_ms(n); } \
    else { \
        unsigned start_ms=sys_timer_ms(), step_ms=la_on?1u:rf_music_active()?2u:8u; \
        for(;;) { direct_poll(); unsigned el=sys_timer_ms()-start_ms; if(el>=(n)) break; unsigned rem=(n)-el; sys_wait_ms(rem<step_ms?rem:step_ms); } \
    } \
} while(0)
#endif
#ifdef CLASSIC_STANDALONE
    /* Optional startup power-down (disabled until baseline screen wake is confirmed). */
#if TA1480_HW_USB_PD
    /* Shut down unused BootROM blocks + SC2720 LDO_USB33 (all verified from fplinux):
     *   0x20e02000: BIT(4)=OTG, BIT(9)=NANDC, BIT(10)=DCAM, BIT(13)=ROTA
     *   0x402e20b0: BIT(11)=USB_ANALOG_EB
     *   0x40608d30: BIT(0)=SC2720 LDO_USB33_PD (PMIC 0xe14 reads VBUS directly; reboot resets PMIC) */
    *(volatile uint32_t *)0x20e02000u = (1u << 4) | (1u << 9) | (1u << 10) | (1u << 13);
    *(volatile uint32_t *)0x402e20b0u = (1u << 11);
    adi_write(0x40608d30u, adi_read(0x40608d30u) | 1u);
#endif
    unsigned jack_since=0,last_chg_ms=0,chg_popup_until=0,last_pwr_ms=0,dark_since=0;
    int jack_last=-1,jack_stable=-1,jack_failed=0,was_plugged=-1,cover_sleeping=0,cover_boot_played=0;
    int cover_pb_wake=0;
#endif
    while (!g_exit) {
        uint32_t now = sys_timer_ms();
        state.time_ms = now;
#ifdef CLASSIC_STANDALONE
        /* Throttle full PMIC gauge/ADC polls to every 10 s when cover is dark. */
        if (!(outer && timer.dark) || !last_pwr_ms || now-last_pwr_ms>=10000u) {
            power_poll_ex(&power,now,&state.battery,read_pmic,write_pmic);
            last_pwr_ms=now;
        }
#else
        power_poll_ex(&power,now,&state.battery,read_pmic,write_pmic);
#endif
        int chg_wake=0;
#ifdef CLASSIC_STANDALONE
        unsigned chg_period=(outer && timer.dark)?500u:100u;
        if (was_plugged<0 || now-last_chg_ms>=chg_period) {
            int online=0; enum charger_type ctype=CHGR_NONE;
            last_chg_ms=now;
            if (sc2720_read_charger(read_pmic,&online,&ctype)) {
                state.battery.usb_online=online;
                state.battery.charger=ctype;
                if (!online) state.battery.charging=0;
            }
            int plugged=state.battery.usb_online || state.battery.charging;
            if (was_plugged>=0 && plugged!=was_plugged) {
                force_draw=1;
                if (plugged) {
                    chg_popup_until=now+3500u;
                    chg_wake=1;
                    if (!outer && dimmed) {
                        dimmed=0;
                        hw_set_brightness(state.brightness);
                        last_activity_ms=now;
                    }
                } else {
                    chg_popup_until=0;
                }
            } else if (was_plugged<0 && plugged) {
                chg_popup_until=now+(state.booting?1750u:0u)+3500u;
            }
            was_plugged=plugged;
        }
        int prev_popup=state.chg_popup;
        state.chg_popup=(chg_popup_until && (int32_t)(now-chg_popup_until)<0 &&
            (state.battery.usb_online || state.battery.charging));
        if (state.chg_popup!=prev_popup) {
            if (!state.chg_popup) chg_popup_until=0;
            force_draw=1;
        }
#endif
        int raw = dual ? flip_level() : 0;
        int was_closed = lid.closed;
        int requested = lid_update(&lid, raw, now);
        if (!was_closed && requested) rf_lock_on_close(&state);
        if (was_closed != requested) rf_ringer_lid_change(&state, requested);
        /* Drain events across both hinge transitions without unlocking. */
        int open_keys = !was_closed && !requested && !lid.candidate;
        int cover_keys = was_closed && requested && lid.candidate && outer;
        state.cover_closed = cover_keys;
#ifdef CLASSIC_STANDALONE
        int audio_open=open_keys && state.view==RF_VIEW_APP && (state.active_app==RF_APP_MUSIC || state.active_app==RF_APP_RINGER);
        if(!audio_open && !rf_music_playing() && !state.ringer_active && !la_on){
            jack_restore();
            jack_last=jack_stable=-1;
            jack_failed=0;
        }else if(!jack_count && !jack_failed){
            const char *error=jack_begin();
            if(error){
                jack_failed=1;
                strcpy(state.toast_text,error);
                state.toast_timer_ms=5000;
                force_draw=1;
            }
        }else if(jack_count){
            int plugged=!!(eic_read()&4096);
            if(plugged!=jack_last){
                jack_last=plugged;
                jack_since=now;
            }else if(plugged!=jack_stable && now-jack_since>=200){
                if(plugged || jack_stable==1){
                    strcpy(state.toast_text,plugged?"AUX detected":"AUX unplugged");
                    state.toast_timer_ms=1800;
                    force_draw=1;
                }
                jack_stable=plugged;
            }
        }
#endif
#ifdef CLASSIC_STANDALONE
        if (state.view == RF_VIEW_APP && state.active_app == RF_APP_SYSINFO) {
            int p_wfi = 0, p_src = 0, p_sd = 0, p_chk = -9;
            uint32_t p_dc = 0;
#if TA1480_HW_WFI
            p_wfi = g_power_dfs.wfi_state;
            p_src = g_power_dfs.src_state;
            p_chk = ca7_sleep_check(NULL, NULL, NULL, NULL);
            p_dc  = g_ca7_sleep.count;
#endif
#if TA1480_HW_SD_SLEEP
            p_sd = sdio_is_slept();
#endif
            char *o = state.pwr_line;
            *o++='W'; if(p_wfi<0)*o++='-'; *o++=(char)('0'+(p_wfi<0?-p_wfi:p_wfi));
            *o++=' '; *o++='C'; if(p_src<0)*o++='-'; *o++=(char)('0'+(p_src<0?-p_src:p_src));
            *o++=' '; *o++='S'; *o++=(char)('0'+(p_sd?1:0));
            *o++=' '; *o++='U'; *o++=(char)('0'+TA1480_HW_USB_PD);
            *o++=' '; *o++='D'; *o++='S'; *o++=':';
            if(p_chk==0) *o++='R';
            else { if(p_chk<0) *o++='-'; *o++=(char)('0'+((p_chk<0?-p_chk:p_chk)%10)); }
            *o++='/'; pwr_utoa(p_dc, o);
        }
#endif
        int toggle = 0;
        int key, type;
        for (;;) {
            type = sys_event(&key);
            if (type == EVENT_QUIT) { g_exit = 1; break; }
            if (type == EVENT_END) break;
            /* TA-1480 outer key (SOS on stock Nokia). Never route to the dialer.
             * Local-only: short press wakes/sleeps cover (or stops active ring);
             * hold >= 7 seconds triggers local speaker ringtone alert. */
            if ((key & 0x7fff) == 0x29) {
                int down = type == EVENT_KEYDOWN;
                if (down && !side_down) {
                    side_down_at = now;
                    side_fired = 0;
                    if (state.ringer_active) {
                        rf_ringer_stop(&state);
                        side_fired = 1;
                        force_draw = 1;
                    }
                } else if (!down && side_down) {
                    if (!side_fired && cover_keys && (now - side_down_at < 7000u)) toggle ^= 1;
                    side_fired = 0;
                }
                side_down = down;
                continue;
            }
            rf_key_t rk = map_key(key);
            extern int rf_music_playing(void);
            int volume_key = rk == RF_KEY_VOL_UP || rk == RF_KEY_VOL_DOWN;
            if (rk != RF_KEY_NONE && (open_keys || (cover_keys && volume_key) || type != EVENT_KEYDOWN)) {
#ifdef CLASSIC_STANDALONE
                if(rk==RF_KEY_0 && open_keys && state.view==RF_VIEW_APP && state.active_app==RF_APP_MUSIC){
                    if(type==EVENT_KEYDOWN){
                        const char *msg=rf_music_playing()?"Stop music first":
                            jack_failed?"Detector error":
                            la_on || jack_stable!=1 || !(eic_read()&4096)?"Plug in AUX first":aux_probe();
                        strcpy(state.toast_text,msg);
                        state.toast_timer_ms=8500;
                        force_draw=1;
                    }
                    continue;
                }
#if TA1480_HW_WFI
                if(rk==RF_KEY_OK && open_keys && state.view==RF_VIEW_APP && state.active_app==RF_APP_SYSINFO){
                    if(type==EVENT_KEYDOWN){
                        if(rf_music_playing() || state.ringer_active || la_on){
                            strcpy(state.toast_text,"Stop audio first");
                            state.toast_timer_ms=2200;
                            force_draw=1;
                            continue;
                        }
                        sys_brightness(0);
                        int woke = ca7_sleep_enter(sys_timer_ms);
                        if (woke) g_power_dfs.wfi_state = 0; /* Re-verify GIC IRQ 60 after PD_CA7_TOP */
                        hw_set_brightness(state.brightness);
                        pb_down_at = 0;
                        pb_ignore_exit = 1;
                        last_activity_ms = sys_timer_ms();
                        force_draw = 1;
                        if (woke) {
                            strcpy(state.toast_text, "Deep Sleep OK! #");
                            pwr_utoa(g_ca7_sleep.count, state.toast_text + 16);
                        } else if (g_ca7_sleep.last_rc == -5) {
                            strcpy(state.toast_text, "DS WFI wake (no PD)");
                        } else {
                            int rc = g_ca7_sleep.last_rc;
                            char *t = state.toast_text;
                            strcpy(t, "DS skip "); t += 8;
                            if (rc < 0) { *t++ = '-'; rc = -rc; }
                            pwr_utoa((uint32_t)rc, t);
                        }
                        state.toast_timer_ms = 3500;
                    }
                    continue;
                }
#endif
#endif
                rf_key_event(&state, rk, type == EVENT_KEYDOWN);
#ifdef CLASSIC_STANDALONE
                last_activity_ms = now;
                force_draw = 1;
                if (dimmed && !outer) { dimmed = 0; hw_set_brightness(state.brightness); }
#endif
            }
        }
#ifdef CLASSIC_STANDALONE
        if (cover_pb_wake) { toggle = 1; cover_pb_wake = 0; }
#endif
        int pb = read_power_button();
        if (pb != pb_prev) {
            if (open_keys || !pb) rf_key_event(&state, RF_KEY_POWER, pb);
            pb_prev = pb;
        }
        if (side_down && !side_fired && (now - side_down_at >= 7000u)) {
#ifdef CLASSIC_STANDALONE
            if (!jack_count && !jack_failed) (void)jack_begin();
#endif
            rf_ringer_start(&state, lid.closed ? RF_RING_SRC_SIDE_CLOSED : RF_RING_SRC_SIDE_OPEN, now);
            side_fired = 1;
            force_draw = 1;
        }
        if (pb) {
            uint32_t pb_now = sys_timer_ms();
            if (!pb_down_at) pb_down_at = pb_now ? pb_now : 1u;
            if (!pb_ignore_exit && (uint32_t)(pb_now - pb_down_at) >= 2500u) {
                break;
            }
        } else {
            pb_down_at = 0;
            pb_ignore_exit = 0;
        }

#ifdef CLASSIC_STANDALONE
        if(requested && !was_closed){extern void camera_close(void);camera_close();}
#endif
        int prev_alert=state.clock_alert;
        rf_tick(&state, now);
        if (!requested) failed = 0;
        int switched = 0;
        if (dual && requested != outer && !failed) {
            int ok = ta1480_panel(requested, fb);
            if (ok) {
                outer = requested;
#ifdef CLASSIC_STANDALONE
                cover_sleeping = 0;
                /* Start full cover boot animation cleanly from t=0 on first close/boot-closed
                   (avoid losing frames to 140 ms debounce + panel init, or missing it when USB
                   sets state.chg_popup=1 at boot!). Defer the Charging popup until after boot. */
                if (outer && !cover_boot_played && !state.restarting && !state.ringer_active && !rf_music_playing()) {
                    uint32_t t_boot = sys_timer_ms();
                    state.time_ms = t_boot;
                    rf_begin_boot(&state, t_boot);
                    if (state.chg_popup) chg_popup_until = t_boot + 1750u + 3500u;
                    cover_boot_played = 1;
                } else if (outer) {
                    cover_boot_played = 1;
                }
#endif
            }
            else {
                /* Recover to the inner panel once. No repeated probing. */
                if (!ta1480_panel(0, fb)) break;
                outer = 0;
#ifdef CLASSIC_STANDALONE
                cover_sleeping = 0;
#endif
                failed = requested;
            }
            w = disp->w2;
            h = disp->h2;
            switched = 1;
        }
        extern int rf_music_active(void);
        extern int rf_music_playing(void);
        extern int rf_music_consume_wake(void);
        extern int rf_ui_animating(const rf_state_t *s);
        int wake = outer && (chg_wake || rf_music_consume_wake() || rf_ringer_consume_wake(&state) || (state.clock_alert && state.clock_alert!=prev_alert));
        /* Relight only after painting a complete cover frame. Match stock
           GC9104_EnterSleep(0) by re-initializing GC9104 + LCDC after SLPIN. */
        if (outer && (toggle || wake) && timer.dark) {
#ifdef CLASSIC_STANDALONE
#if TA1480_HW_PANEL_SLEEP
            if (cover_sleeping) {
                if (!ta1480_panel(1, fb)) {
                    if (!ta1480_panel(0, fb)) break;
                    outer = 0;
                    failed = 1;
                }
                w = disp->w2;
                h = disp->h2;
                cover_sleeping = 0;
            }
#endif
#endif
            switched = 1;
        }
        if (outer && wake && !timer.dark) cover_light(&timer, sys_timer_ms());
        if (outer && !switched) {
            unsigned display_now=sys_timer_ms();
            int keep_music=state.booting || state.restarting || state.ringer_active || (state.chg_popup && display_now-timer.lit_at<15000u) || (rf_music_active() && display_now-timer.lit_at<15000u);
            if (toggle || (!keep_music && cover_expire(&timer, display_now))) {
                timer.dark = 1;
                sys_brightness(0);
                memset(fb, 0, w*h*sizeof(*fb));
                sys_start_refresh();
                sys_wait_refresh();
#ifdef CLASSIC_STANDALONE
#if TA1480_HW_PANEL_SLEEP
                if (!cover_sleeping) { ta1480_panel_sleep(1); cover_sleeping = 1; dark_since = display_now; }
#else
                (void)cover_sleeping; (void)dark_since;
#endif
#endif
            }
            if (timer.dark) {
#ifdef CLASSIC_STANDALONE
                int busy_dark = state.restarting || rf_music_active() || state.ringer_active ||
                    state.timer_running || state.pomo_running || state.sw_running || state.clock_alert || la_on;
#if TA1480_HW_SD_SLEEP
                if (busy_dark) dark_since = now;
                else if (now - dark_since >= 15000u) sdio_power_sleep();
#endif
#if TA1480_HW_WFI
                /* Automatic verified PD_CA7_TOP deep sleep when lid is closed & dark >= 4 s
                 * with no active audio/timers: wakes in <=1.0 s via SC2720 RTC (lid/USB check)
                 * or instantly via red Power button (EIC1). Falls back to WFI if skipped. */
                if (!busy_dark && !pb && !side_down && lid.candidate == lid.closed && (now - dark_since >= 4000u)) {
#if TA1480_HW_SD_SLEEP
                    sdio_power_sleep();
#endif
                    int woke = ca7_sleep_enter(sys_timer_ms);
                    if (woke) g_power_dfs.wfi_state = 0; /* Re-verify GIC IRQ 60 after PD_CA7_TOP */
                    if (woke && read_power_button()) {
                        cover_pb_wake = 1;
                        pb_down_at = 0;
                        pb_ignore_exit = 1;
                    }
                    if (!woke) power_dfs_idle_ms(500u, 1, sys_timer_ms);
                } else {
                    unsigned dk_wait = busy_dark ? 32u : (lid.candidate != lid.closed ? 24u : 500u);
                    if (rf_music_active() || state.ringer_active || la_on)
                        sys_wait_ms(dk_wait);
                    else
                        power_dfs_idle_ms(dk_wait, !busy_dark, sys_timer_ms);
                }
#else
                sys_wait_ms(busy_dark ? 32u : 500u);
#endif
#else
                sys_wait_ms(48);
#endif
                continue;
            }
        }
#ifdef CLASSIC_STANDALONE
        if (switched) { force_draw = 1; last_activity_ms = now; dimmed = 0; }
        /* Auto-dim backlight when idle on open screen to save battery. */
        if (!outer && !state.booting && !state.restarting && !state.torch_on) {
            int busy_app = (state.view == RF_VIEW_APP &&
                (state.active_app == RF_APP_CAMERA || state.active_app == RF_APP_SNAKE || state.active_app == RF_APP_TETRIS));
            unsigned dim_after = (state.view == RF_VIEW_LOCK || rf_music_active()) ? 15000u : 30000u;
            if (!busy_app && !dimmed && now - last_activity_ms >= dim_after) {
                dimmed = 1;
                hw_set_brightness(state.brightness<18?state.brightness:18);
            }
        }
        /* Adaptive frame pacing: 60fps during motion/games/music, 4fps when idle (93% fewer redraws). */
        int fast_ui = !outer && !state.reduced && (rf_ui_animating(&state) ||
            (state.view == RF_VIEW_APP && (state.active_app == RF_APP_CAMERA ||
             state.active_app == RF_APP_PHOTOS || state.active_app == RF_APP_SNAKE ||
             state.active_app == RF_APP_TETRIS || state.active_app == RF_APP_VIBE ||
             (state.active_app == RF_APP_CLOCK && state.clock_mode == 1 && state.sw_running))) ||
            (now - last_activity_ms < 450u));
        /* A paused cover is static after its volume/skip overlay settles. */
        int cover_motion = outer && !state.reduced && (state.booting || state.restarting || rf_music_active() || state.volume_visible ||
            (rf_music_playing() && now-last_activity_ms<1500u));
        unsigned idle_period = state.chg_popup ? 120u : ((outer && rf_music_playing()) ? 500u : 250u);
        int do_draw = force_draw || switched || cover_motion || fast_ui ||
            (now - last_render_ms >= idle_period);
        if (do_draw) {
            rf_render(&state, fb, w, h);
            sys_start_refresh();
            sys_wait_refresh();
            last_render_ms = sys_timer_ms();
            force_draw = 0;
        }
        if (switched) {
            ta1480_wait_frame();
            hw_set_brightness(dimmed ? 18 : state.brightness);
            if (outer) cover_light(&timer, sys_timer_ms());
        }
        unsigned wait = outer ? (cover_motion ? 32 : 48) : (fast_ui ? (dimmed && rf_music_active() ? 32 : 16) : 24);
        if (!state.reduced && ((outer && (state.booting || state.restarting || rf_music_playing())) || (!outer && !pb && fast_ui))) {
            uint32_t elapsed = sys_timer_ms() - now;
            wait = elapsed < wait ? wait - elapsed : 1;
        }
#if TA1480_HW_WFI
        if (!fast_ui && !cover_motion && !rf_music_active() && !state.ringer_active && !la_on)
            power_dfs_idle_ms(wait, 0, sys_timer_ms);
        else
            sys_wait_ms(wait);
#else
        sys_wait_ms(wait);
#endif
#else
        rf_render(&state, fb, w, h);
        sys_start_refresh();
        sys_wait_refresh();
        if (switched) {
            hw_set_brightness(state.brightness);
            if (outer) cover_light(&timer, sys_timer_ms());
        }
        unsigned wait = outer ? (rf_music_playing() && !state.reduced ? 32 : 40) : 16;
        if (!state.reduced && ((outer && rf_music_playing()) ||
            (!outer && !pb && rf_ui_animating(&state)))) {
            uint32_t elapsed = sys_timer_ms() - now;
            wait = elapsed < wait ? wait - elapsed : 1;
        }
        sys_wait_ms(wait);
#endif
    }

    hw_set_torch(0, 0);
    hw_set_vibe(0);
    free(fb_mem);
#ifdef CLASSIC_STANDALONE
    extern void controller_shutdown(void);
    local_close();jack_restore();
    controller_shutdown();
#endif
    sys_exit();
    return 0;
}

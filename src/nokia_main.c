#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include "syscode.h"
#include "cmd_def.h"
#include "usbio.h"
#include "lid.h"
int flip_level(void);
unsigned input_bank(unsigned n);
extern uint32_t last_panel_probe;
#include "efuse.h"
#include "ryanos_flip_ui.h"

#define PMIC_TORCH_REG    0x40608df4u
#define PMIC_LDO_VIBR_REG 0x40608e00u

int eic_read(void);
int ta1480_panel(int cover, void *fb);
uint32_t adi_read(uint32_t addr);
void adi_write(uint32_t addr, uint32_t val);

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

static int parse_int(const char *s) {
    int v = 0;
    while (*s >= '0' && *s <= '9') { v = v * 10 + (*s - '0'); s++; }
    return v;
}

int main(int argc, char **argv) {
    struct sys_display *disp = &sys_data.display;
    unsigned w = disp->w2, h = disp->h2;
    size_t fb_bytes = (size_t)w * (size_t)h * 2u;
    uint8_t *fb_mem = malloc(fb_bytes + 31u);
    if (!fb_mem) {
        printf("[-] Out of DRAM for %ux%u framebuffer\n", w, h);
        return 1;
    }
    uint16_t *fb = (uint16_t *)(fb_mem + (-(intptr_t)fb_mem & 31));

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
    state.brightness = sys_data.brightness ? (int)sys_data.brightness : 85;

    /* Sync real wall clock from host PC: ryanos --time HH MM SS DD MO YYYY DOW */
    for (int i = 1; i + 7 < argc; i++) {
        if (!strcmp(argv[i], "--time")) {
            rf_set_clock(&state,
                         parse_int(argv[i + 1]),
                         parse_int(argv[i + 2]),
                         parse_int(argv[i + 3]),
                         parse_int(argv[i + 4]),
                         parse_int(argv[i + 5]),
                         parse_int(argv[i + 6]),
                         parse_int(argv[i + 7]));
            break;
        }
    }

    printf("\n=== Tigger ka fone LIVE on Nokia 2660 Flip ===\n");
    printf("LCD: %ux%u | ID: 0x%08x | Chip: 0x%08x\n", w, h, (unsigned)info.lcd_id, (unsigned)info.chip_id);
    printf("DRAM Base: 0x80100000 | NAND: 100%% Untouched\n");
    printf("SecBoot Gate1=0x%08x (%d) R0=0x%08x Gate2=%d\n",
           (unsigned)info.aon_sec, info.sec_gate1, (unsigned)info.efuse_r0, info.sec_gate2);

    int pb_prev = 0, pb_held = 0;
    const int dual = w == 240 && h == 320 && info.lcd_id == 0x9307 && sys_data.spi;
    int outer = 0, failed = 0;
    cover_timer_t timer = {0};
    int trace = 0;
    for (int i=1; i<argc; i++) if (!strcmp(argv[i],"--trace")) trace = dual;
    lid_t lid = lid_start(dual ? flip_level() : 0);
    unsigned prev[9] = {0};
    int lines = 0;
    while (!g_exit) {
        uint32_t now = sys_timer_ms();
        int raw = dual ? flip_level() : 0;
        int requested = lid_update(&lid, raw, now);
        if (trace && lines<80) {
            for (unsigned i=0;i<9;i++) {
                unsigned value = i<8 ? input_bank(i) : (unsigned)eic_read() & 0xfdfd;
                if (value!=prev[i] || !lines || (i==2 && lines==1)) {
                    fprintf(stderr,"lid t=%u raw45=%d bank=%u value=%x\n",now,raw,i,value);
                    prev[i]=value;
                    lines++;
                }
            }
        }
        int key, type;
        for (;;) {
            type = sys_event(&key);
            if (type == EVENT_QUIT) { g_exit = 1; break; }
            if (type == EVENT_END) break;
            rf_key_t rk = map_key(key);
            if (rk != RF_KEY_NONE && (!requested || type != EVENT_KEYDOWN)) {
                rf_key_event(&state, rk, type == EVENT_KEYDOWN);
            }
        }
        int pb = read_power_button();
        if (pb != pb_prev) {
            if (!requested || !pb) rf_key_event(&state, RF_KEY_POWER, pb);
            pb_prev = pb;
        }
        if (pb) {
            pb_held++;
            if (pb_held > 45) {
                break;
            }
        } else {
            pb_held = 0;
        }

        rf_tick(&state, now);
        if (!requested) failed = 0;
        int switched = 0;
        if (dual && requested != outer && !failed) {
            if (trace) fprintf(stderr,"switch closed=%d\n", requested);
            int ok = ta1480_panel(requested, fb);
            if (trace) fprintf(stderr,"panel=%x ok=%d\n",last_panel_probe,ok);
            if (ok) outer = requested;
            else {
                /* Recover to the inner panel once. No repeated probing. */
                if (!ta1480_panel(0, fb)) break;
                outer = 0;
                failed = requested;
            }
            w = disp->w2;
            h = disp->h2;
            switched = 1;
        }
        if (outer && !switched) {
            if (cover_expire(&timer, sys_timer_ms())) {
                sys_brightness(0);
                memset(fb, 0, w*h*sizeof(*fb));
                sys_start_refresh();
                sys_wait_refresh();
            }
            if (timer.dark) {
                sys_wait_ms(32);
                continue;
            }
        }
        rf_render(&state, fb, w, h);
        sys_start_refresh();
        sys_wait_refresh();
        if (switched) {
            hw_set_brightness(state.brightness);
            if (outer) cover_light(&timer, sys_timer_ms());
        }
        sys_wait_ms(outer ? 40 : 16);
    }

    hw_set_torch(0, 0);
    hw_set_vibe(0);
    free(fb_mem);
    sys_exit(); /* Avoid libc USB logging after unplug. */
    return 0;
}

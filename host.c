#include "src/ryanos_flip_ui.h"
static rf_state_t s;
static uint16_t fb[320 * 240];
void boot(int h, int m, int sec, int d, int mo, int y, int dow) {
    rf_init(&s, 0, 0);
    rf_set_clock(&s, h, m, sec, d, mo, y, dow);
    s.battery.bars = 3;
    s.battery.bars_valid = 1;
}
void begin_boot_anim(unsigned t) { rf_begin_boot(&s, t); }
void begin_restart(unsigned t) { rf_begin_restart(&s, t); }
int is_restarting(void) { return s.restarting; }
int is_booting(void) { return s.booting; }
int start_open(void) { return s.start_open; }
int start_idx(void) { return s.start_idx; }
void set_theme(int green) { s.green_lcd = green; }
void set_battery(int bars, int valid, int usb, int chg_popup, int charger) {
    s.battery.bars = bars;
    s.battery.bars_valid = valid;
    s.battery.usb_online = usb;
    s.battery.charging = usb;
    s.battery.charger = (enum charger_type)charger;
    s.chg_popup = chg_popup;
}
void set_pwr_line(const char *line) {
    int i = 0;
    while (line && line[i] && i < 23) { s.pwr_line[i] = line[i]; i++; }
    s.pwr_line[i] = 0;
}
void set_ringer(int active, unsigned t) {
    if (active) rf_ringer_start(&s, RF_RING_SRC_SIDE_CLOSED, t);
    else rf_ringer_stop(&s);
}
void set_app(int app) {
    s.view = RF_VIEW_APP;
    s.active_app = app;
}
void set_clock_mode(int mode) {
    s.view = RF_VIEW_APP;
    s.active_app = RF_APP_CLOCK;
    s.clock_mode = mode;
}
void key(int k) { rf_key_event(&s, k, 1); rf_key_event(&s, k, 0); }
const char *number(void) {
    return s.view == RF_VIEW_APP && s.active_app == RF_APP_PHONE && !s.dial_calling ? s.dial_num : "";
}
int frame(unsigned t, unsigned char *out) {
    rf_tick(&s, t);
    rf_render(&s, fb, 240, 320);
    for (int i = 0; i < 240 * 320; i++) {
        unsigned c = fb[i];
        *out++ = (c >> 8) & 248;
        *out++ = (c >> 3) & 252;
        *out++ = (c << 3) & 248;
    }
    return s.exit_requested;
}
int current(void) {
    if (s.cc_open) return 16;
    if (s.view == RF_VIEW_HOME) return -1 - s.selected;
    return s.view == RF_VIEW_APP ? s.active_app : 99;
}
void coverframe(unsigned t, unsigned char *out) {
    static uint16_t cover[128 * 160];
    rf_tick(&s, t);
    rf_render(&s, cover, 128, 160);
    for (int i = 0; i < 128 * 160; i++) {
        unsigned c = cover[i];
        *out++ = (c >> 8) & 248;
        *out++ = (c >> 3) & 252;
        *out++ = (c << 3) & 248;
    }
}

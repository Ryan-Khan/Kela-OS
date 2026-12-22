#ifndef CLASSIC_SERVICES_H
#define CLASSIC_SERVICES_H
#include <stdint.h>

#define CLASSIC_MAGIC 0x31534c43u
enum { HAS_SOC=1, CHARGING=2, HAS_TRIM=4, HAS_RTC=8, HAS_LID=16 };
struct classic_inputs {
    uint32_t seq, magic, flags, percent, trim;
    uint32_t year, month, day, dow, hour, minute, second, open_level;
};
extern volatile struct classic_inputs board_inputs;
enum gauge_state { GAUGE_UNKNOWN, GAUGE_OK, GAUGE_TIMEOUT, GAUGE_ID, GAUGE_DISABLED,
                   GAUGE_CLOCK, GAUGE_RESET, GAUGE_CONFIG, GAUGE_WAIT, GAUGE_RANGE };
enum trim_state { TRIM_UNKNOWN, TRIM_OK, TRIM_TIMEOUT, TRIM_ID, TRIM_PROTECTED,
                  TRIM_BUSY, TRIM_CLOCK, TRIM_IO, TRIM_BOARD };
enum charger_type { CHGR_NONE = 0, CHGR_UNKNOWN, CHGR_SDP, CHGR_CDP, CHGR_DCP };
typedef struct {
    int valid, percent, charging, mv, raw, estimated;
    enum gauge_state status;
    int average, trend; /* Filtered ADC counts and relative voltage direction only. */
    int trim;           /* Factory SC2720 fgu_calib trim (0..511), or -1 if unavailable. */
    enum trim_state trim_status;
    int usb_online;     /* Read-only SC2720 CHGR_STATUS bit 3. */
    enum charger_type charger;
    int estimated_ocv;  /* 1 when percent comes from generic 4.2V OCV curve, not board SOC. */
    int bars;           /* Hysteresis-stabilized 0..4 battery bars (classic Nokia style). */
    int bars_valid;     /* 1 once bars have been latched (survives dark-cover sleep). */
} rf_battery_t;
int battery_bars_step(int prev_bars, int prev_valid, int pct);
typedef struct { int adc, percent; } cell_point_t;
int cell_estimate(const cell_point_t *pts, unsigned count, int raw);
int ocv_estimate_mv(int mv);
enum { GAUGE_WINDOW = 10 };
typedef struct {
    uint32_t seq, changed, last;
    int started, fresh, trim;
    enum trim_state trim_status;
    uint16_t window[GAUGE_WINDOW];
    int used, average, trend;
    int bars, bars_valid;
    int bar_streak, bar_pending, rearm_bars;
} power_state_t;
typedef struct { uint32_t since; int released, armed, down; } power_key_t;

int inputs_read(struct classic_inputs *out);
int month_length(int month, int year);
int inputs_clock_valid(const struct classic_inputs *in);
int gauge_raw(int (*read_reg)(unsigned));
int gauge_mv(int raw, int trim);
int sc2720_read_fgu_trim(int (*read_reg)(unsigned),
                         int (*write_reg)(unsigned, uint32_t),
                         int *trim_out, enum trim_state *status_out);
int sc2720_read_charger(int (*read_reg)(unsigned),
                        int *online_out, enum charger_type *type_out);
void power_poll(power_state_t *p, uint32_t now, rf_battery_t *b, int (*read_reg)(unsigned));
void power_poll_ex(power_state_t *p, uint32_t now, rf_battery_t *b,
                   int (*read_reg)(unsigned),
                   int (*write_reg)(unsigned, uint32_t));
enum { POWER_NONE, POWER_PRESS, POWER_RELEASE, POWER_REBOOT };
int power_edge(power_key_t *key, uint32_t now, int down);
#endif

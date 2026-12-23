#pragma once
#include <stdint.h>
#include "services.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    RF_THEME_TEAL = 0,
    RF_THEME_TIGGER,
    RF_THEME_MIDNIGHT,
    RF_THEME_VAPOR,
    RF_THEME_GAMEBOY,
    RF_THEME_POKEMON,
    RF_THEME_COUNT
} rf_theme_t;

typedef enum {
    RF_APP_PHONE = 0,
    RF_APP_MESSAGES,
    RF_APP_GAMES,
    RF_APP_CLOCK,
    RF_APP_CALC,
    RF_APP_TORCH,
    RF_APP_SETTINGS,
    RF_APP_SYSINFO,
    /* Sub-apps launched from Games Hub / Settings / Start Menu */
    RF_APP_SNAKE,
    RF_APP_TETRIS,
    RF_APP_2048,
    RF_APP_TTT,
    RF_APP_VIBE,
    RF_APP_KEYS,
    RF_APP_THEMES,
    RF_APP_COVER,
    RF_APP_MUSIC, RF_APP_CAMERA, RF_APP_BT, RF_APP_PHOTOS, RF_APP_RINGER,
    RF_APP_COUNT
} rf_app_t;

#define RF_HOME_GRID_COUNT 12

typedef enum {
    RF_VIEW_LOCK = 0,   /* Time-first lock / Nokia idle screen (default boot view!) */
    RF_VIEW_HOME,
    RF_VIEW_APP,
} rf_view_t;

typedef enum {
    RF_KEY_NONE = 0,
    RF_KEY_UP,
    RF_KEY_DOWN,
    RF_KEY_LEFT,
    RF_KEY_RIGHT,
    RF_KEY_OK,
    RF_KEY_LSOFT,
    RF_KEY_RSOFT,
    RF_KEY_DIAL,
    RF_KEY_STAR,
    RF_KEY_HASH,
    RF_KEY_0, RF_KEY_1, RF_KEY_2, RF_KEY_3, RF_KEY_4,
    RF_KEY_5, RF_KEY_6, RF_KEY_7, RF_KEY_8, RF_KEY_9,
    RF_KEY_POWER, RF_KEY_VOL_UP, RF_KEY_VOL_DOWN
} rf_key_t;

typedef struct {
    void (*set_brightness)(int pct);
    void (*set_torch)(int on, int level);
    void (*set_vibe)(int on);
    void (*request_exit)(void);
} rf_hw_ops_t;

typedef struct {
    uint32_t chip_id;
    uint32_t lcd_id;
    uint32_t aon_sec;
    uint32_t efuse_r0;
    uint32_t efuse_r1;
    uint32_t efuse_r2;
    int sec_gate1;
    int sec_gate2;
    uint8_t is_real_hw;
} rf_hw_info_t;

#define SNAKE_COLS 18
#define SNAKE_ROWS 13
#define SNAKE_MAX  (SNAKE_COLS * SNAKE_ROWS)

#define TET_COLS 10
#define TET_ROWS 15

#define DIAL_MAX 16

typedef struct {
    uint32_t time_ms;
    uint32_t last_step_ms;
    uint32_t last_input_ms;
    uint32_t frame;

    /* Optional local time provided by the board at entry */
    int has_clock;
    int base_sec_of_day;  /* 0..86399 */
    int base_day;         /* 1..31 */
    int base_month;       /* 1..12 */
    int base_year;        /* e.g. 2026 */
    int base_dow;         /* 0=Sun..6=Sat */
    uint32_t clock_sync_ms;

    rf_theme_t theme;
    rf_view_t view;
    int active_app;
    int selected;         /* 0..RF_HOME_GRID_COUNT-1 */
    int from_settings, offset, offset_y, green_lcd, reduced; uint32_t moved;
    int games_idx;        /* 0..3 inside Games Hub */
    int settings_idx;     /* 0..6 inside Settings */
    int auto_lock_sec;    /* 0=off, 20, 45 */
    int start_open;
    int start_idx;
    int cc_open;
    int cc_idx;
    int brightness;       /* 10..100 */
    int torch_on;
    int torch_level;      /* 1..15 */
    int torch_mode;       /* 0=Steady, 1=Pulse, 2=SOS */
    int vibe_active;
    uint32_t vibe_until_ms;
    int vibe_mode;

    int toast_timer_ms;
    char toast_text[32];

    /* Phone / T9 Dialer state */
    char dial_num[DIAL_MAX + 1];
    int dial_len;
    int dial_tab;         /* 0=Dial/Favs, 1=Recents */
    int dial_calling;
    int dial_fav_idx;

    /* Messages state */
    int msg_idx;
    int msg_reading;

    /* Clock / Stopwatch / Pomodoro state */
    int clock_mode;       /* 0=Clock, 1=Stopwatch, 2=Focus, 3=Countdown */
    int sw_running;
    uint32_t sw_accum_ms;
    uint32_t sw_start_ms;
    uint32_t timer_total, timer_left, timer_last;
    int timer_running;
    uint32_t clock_alert_at;
    int clock_alert;
    int pomo_running;
    uint32_t pomo_rem_ms;
    uint32_t pomo_last_ms;

    /* Calculator state */
    int32_t calc_acc;
    int32_t calc_cur;
    int calc_op;          /* 0=none, 1=+, 2=-, 3=*, 4=/ */
    int calc_new;         /* next digit starts new entry */
    int calc_err;

    /* Keypad live state */
    rf_key_t last_key;
    int last_key_down;
    uint32_t key_mask;
    int power_down;
    uint32_t key_events;

    /* Snake II */
    uint8_t snake_x[SNAKE_MAX];
    uint8_t snake_y[SNAKE_MAX];
    int snake_len;
    int snake_dir;
    int snake_next_dir;
    int snake_food_x, snake_food_y;
    int snake_score, snake_best;
    int snake_over, snake_paused;
    uint32_t snake_tick_ms;

    /* Tetris */
    uint8_t tet_board[TET_ROWS][TET_COLS];
    int tet_piece, tet_rot, tet_x, tet_y, tet_next;
    int tet_score, tet_lines, tet_best;
    int tet_over;
    uint32_t tet_tick_ms;

    /* 2048 */
    uint16_t g2048[4][4];
    int g2048_score, g2048_best;
    int g2048_over;

    /* Tic-Tac-Toe */
    uint8_t ttt[9];       /* 0=empty, 1=X (player), 2=O (CPU) */
    int ttt_cur;          /* 0..8 */
    int ttt_state;        /* 0=playing, 1=X wins, 2=O wins, 3=draw */
    int ttt_wins, ttt_losses;

    uint32_t rng;
    rf_hw_ops_t ops;
    rf_hw_info_t info;
    int exit_requested;
    int booting, volume_100, volume_visible, volume_from;
    uint32_t boot_at, volume_changed;
    int volume_width_from, volume_alpha_from;
    int volume_dir, volume_anchor; /* signed direction and level after the initial tap */
    uint32_t volume_released;
    rf_battery_t battery;
    int music_vol_dir;
    int cover_closed, pending_tap;
    uint32_t tap_at;
    uint32_t music_vol_down_at, volume_hold_at;
    int app_anim_active;
    uint32_t app_opened_at;
    int menu_anim_active;
    uint32_t menu_opened_at;
    int ringer_active, ringer_source, ringer_wake;
    uint32_t ringer_at;
    int chg_popup;
    int restarting;
    uint32_t restart_at;
    char pwr_line[36];
} rf_state_t;

enum {
    RF_RING_NONE = 0,
    RF_RING_SRC_UI,
    RF_RING_SRC_SIDE_OPEN,
    RF_RING_SRC_SIDE_CLOSED
};

enum { RF_VOLUME_STEP = 100, RF_VOLUME_MAX = 15 * RF_VOLUME_STEP };

void rf_init(rf_state_t *s, const rf_hw_ops_t *ops, const rf_hw_info_t *info);
void rf_set_clock(rf_state_t *s, int hh, int mm, int ss, int dd, int mo, int yyyy, int dow);
void rf_begin_boot(rf_state_t *s, uint32_t now_ms);
void rf_begin_restart(rf_state_t *s, uint32_t now_ms);
void rf_lock_on_close(rf_state_t *s);
void rf_key_event(rf_state_t *s, rf_key_t key, int is_down);
void rf_ringer_start(rf_state_t *s, int source, uint32_t now_ms);
void rf_ringer_stop(rf_state_t *s);
void rf_ringer_lid_change(rf_state_t *s, int now_closed);
int rf_ringer_consume_wake(rf_state_t *s);
void rf_tick(rf_state_t *s, uint32_t now_ms);
void rf_render(rf_state_t *s, uint16_t *fb, unsigned w, unsigned h);
const char *rf_theme_name(rf_theme_t t);
void rf_render_wallpaper(rf_theme_t theme, uint16_t *fb, unsigned w, unsigned h);

#ifdef __cplusplus
}
#endif

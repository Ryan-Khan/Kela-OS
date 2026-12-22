#include "services.h"
#include "../board/cell.h"

volatile struct classic_inputs board_inputs /* Zeroed at startup, no board provider on USB */;

int inputs_read(struct classic_inputs *out) {
    uint32_t seq = board_inputs.seq;
    if (!seq || (seq & 1)) return 0;
    __atomic_thread_fence(__ATOMIC_ACQUIRE);
    *out = board_inputs;
    __atomic_thread_fence(__ATOMIC_ACQUIRE);
    return board_inputs.seq == seq && out->seq == seq && out->magic == CLASSIC_MAGIC;
}

int month_length(int m, int y) {
    static const uint8_t days[] = {0,31,28,31,30,31,30,31,31,30,31,30,31};
    if (m < 1 || m > 12) return 0;
    return days[m] + (m==2 && y%4==0 && (y%100!=0 || y%400==0));
}
int inputs_clock_valid(const struct classic_inputs *in) {
    return (in->flags & HAS_RTC) && in->year>=2000 && in->year<=2099 &&
        in->month>=1 && in->month<=12 && in->day>=1 &&
        in->day<=(unsigned)month_length(in->month,in->year) &&
        in->dow<=6 && in->hour<24 && in->minute<60 && in->second<60;
}

/* SC2720 voltage channel. Only observe a gauge which the board has already
   configured. Leave the charger, clocks, reset, calibration and IRQs alone. */
static int sample_gauge(int (*read_reg)(unsigned), enum gauge_state *status) {
    static const struct {uint16_t off, mask, want, reason;} checks[] = {
        {0xc00,0xffff,0xa003,GAUGE_ID}, {0xc04,0xffff,0x2720,GAUGE_ID},
        {0xc08,0x80,0x80,GAUGE_DISABLED}, {0xc10,0x40,0x40,GAUGE_CLOCK},
        {0xc14,0x10,0,GAUGE_RESET}, {0xe18,0x3000,0,GAUGE_CONFIG},
        {0xa04,0x1800,0,GAUGE_CONFIG}, {0xa08,3,0,GAUGE_CONFIG},
        {0xa0c,0x40,0x40,GAUGE_WAIT}, {0xa18,0x40,0x40,GAUGE_WAIT}
    };
    *status=GAUGE_UNKNOWN;
    if (!read_reg) return 0;
    *status=GAUGE_TIMEOUT;
    for(unsigned i=0;i<sizeof(checks)/sizeof(checks[0]);i++) {
        int v=read_reg(checks[i].off);
        if (v<0) return 0;
        if ((v & checks[i].mask)!=checks[i].want) {
            *status=checks[i].reason;
            return 0;
        }
    }
    int a=read_reg(0xa20);
    if (a<0) return 0;
    int b=read_reg(0xa20);
    if (b<0) return 0;
    int c=read_reg(0xa20);
    if (c<0) return 0;
    *status=GAUGE_RANGE;
    if (a<=0 || b<=0 || c<=0 || a>4095 || b>4095 || c>4095) return 0;
    *status=GAUGE_OK;
    if (a>b) {int tmp=a; a=b; b=tmp;}
    return c<a ? a : c>b ? b : c;
}

int gauge_raw(int (*read_reg)(unsigned)) {
    enum gauge_state status;
    return sample_gauge(read_reg,&status);
}

int gauge_mv(int raw,int trim) {
    if (trim<0 || trim>511 || raw<=0 || raw>4095) return 0;
    int counts_per_volt=((2611+trim)*10+21)/42;
    int mv=(raw*1000 + counts_per_volt/2)/counts_per_volt;
    return mv>=2500 && mv<=4800 ? mv : 0;
}

/* Only interpolate inside a validated, monotonically increasing table.
   Validate the entire profile even if the first interval matches. */
int cell_estimate(const cell_point_t *pts, unsigned count, int raw) {
    if (!pts || count<3 || count>101 || raw<1 || raw>4095) return -1;
    int answer=-1;
    for (unsigned i=0; i<count; ++i) {
        cell_point_t hi=pts[i];
        if (hi.adc<1 || hi.adc>4095 || hi.percent<0 || hi.percent>100) return -1;
        if (!i) continue;
        cell_point_t lo=pts[i-1];
        int dx=hi.adc-lo.adc, dy=hi.percent-lo.percent;
        if (dx<=0 || dy<=0 || dy>20) return -1;
        if (raw>=lo.adc && raw<=hi.adc)
            answer=lo.percent+((raw-lo.adc)*dy+dx/2)/dx;
    }
    return answer;
}

/* Generic 4.2 V Li-ion open-circuit curve from fplinux/session-battery.c.
   Used only as a clearly labeled estimate when factory-trimmed mV is known
   and USB/charger power is disconnected. */
int ocv_estimate_mv(int mv) {
    static const struct { int mv, pct; } table[] = {
        { 4200, 100 }, { 4060, 90 }, { 3980, 80 }, { 3920, 70 },
        { 3870, 60 },  { 3820, 50 }, { 3790, 40 }, { 3770, 30 },
        { 3740, 20 },  { 3680, 10 }, { 3600, 5 },  { 3400, 0 },
    };
    const unsigned n = (unsigned)(sizeof(table) / sizeof(table[0]));
    if (mv < 2500 || mv > 4800) return -1;
    if (mv >= table[0].mv) return table[0].pct;
    if (mv <= table[n - 1].mv) return table[n - 1].pct;
    for (unsigned i = 1; i < n; ++i) {
        if (mv >= table[i].mv) {
            int dx = table[i - 1].mv - table[i].mv;
            int dy = table[i - 1].pct - table[i].pct;
            return table[i].pct + ((mv - table[i].mv) * dy + dx / 2) / dx;
        }
    }
    return 0;
}

/* Read-only SC2720 charger status (fplinux sc2720-charger-ums9117.c). */
int sc2720_read_charger(int (*read_reg)(unsigned),
                        int *online_out, enum charger_type *type_out) {
    *online_out = 0;
    *type_out = CHGR_NONE;
    if (!read_reg) return 0;
    int id_lo = read_reg(0xc00), id_hi = read_reg(0xc04);
    if (id_lo < 0 || id_hi < 0 || id_lo != 0xa003 || id_hi != 0x2720) return 0;
    int st = read_reg(0xe14);
    if (st < 0) return 0;
    if (!(st & (1 << 3))) return 1;
    *online_out = 1;
    if (!(st & (1 << 11))) {
        *type_out = CHGR_UNKNOWN;
        return 1;
    }
    switch (st & 0xe0) {
        case 0x80: *type_out = CHGR_SDP; break;
        case 0x20: *type_out = CHGR_CDP; break;
        case 0x40: *type_out = CHGR_DCP; break;
        default:   *type_out = CHGR_UNKNOWN; break;
    }
    return 1;
}

/* Guarded read-only read of SC2720 PMIC eFuse block 3 (fgu_calib, offset 0x6).
   Never sets PG_START (bit 0) and restores clock/index registers on exit. */
static int efuse_wait(int (*read_reg)(unsigned), unsigned req, unsigned forb) {
    for (unsigned i = 0; i < 4096; ++i) {
        int v = read_reg(0x314);
        if (v < 0) return -1;
        if (((unsigned)v & req) == req && !((unsigned)v & forb)) return 0;
    }
    return -2;
}

static int efuse_clear_done(int (*read_reg)(unsigned),
                            int (*write_reg)(unsigned, uint32_t)) {
    int rc = efuse_wait(read_reg, 0x4u, 0x3u);
    if (rc) return rc;
    int mode = read_reg(0x310);
    if (mode < 0) return -1;
    /* Force PG_START (bit 0) and RD_START (bit 1) off while setting CLR_RDDONE (bit 2). */
    if (write_reg(0x310, ((uint32_t)mode & ~0x7u) | 0x4u) < 0) return -1;
    return efuse_wait(read_reg, 0x4u, 0x13u);
}

int sc2720_read_fgu_trim(int (*read_reg)(unsigned),
                         int (*write_reg)(unsigned, uint32_t),
                         int *trim_out, enum trim_state *status_out) {
    *trim_out = -1;
    *status_out = TRIM_UNKNOWN;
    if (!read_reg || !write_reg) return 0;

    int id_lo = read_reg(0xc00), id_hi = read_reg(0xc04);
    if (id_lo < 0 || id_hi < 0) { *status_out = TRIM_TIMEOUT; return 0; }
    if (id_lo != 0xa003 || id_hi != 0x2720) { *status_out = TRIM_ID; return 0; }

    int mod_orig = read_reg(0xc08), rtc_orig = read_reg(0xc10);
    if (mod_orig < 0 || rtc_orig < 0) { *status_out = TRIM_TIMEOUT; return 0; }

    int own_mod = !(mod_orig & 0x40);
    int own_rtc = !(rtc_orig & 0x800);
    int blk_valid = 0, blk_orig = 0, unsafe = 0;
    enum trim_state fail = TRIM_TIMEOUT;
    int efuse3 = -1;

    if (own_mod && write_reg(0xc08, (uint32_t)mod_orig | 0x40u) < 0) { fail = TRIM_IO; goto out; }
    if (own_rtc && write_reg(0xc10, (uint32_t)rtc_orig | 0x800u) < 0) { fail = TRIM_IO; goto out; }

    int glb = read_reg(0x300), sts = read_reg(0x314);
    if (glb < 0 || sts < 0) goto out;
    if (sts & 0x1) { fail = TRIM_BUSY; unsafe = 1; goto out; }
    if (glb != 0) { fail = TRIM_PROTECTED; unsafe = 1; goto out; }

    int rc = efuse_clear_done(read_reg, write_reg);
    if (rc) { fail = (rc == -2) ? TRIM_TIMEOUT : TRIM_IO; goto out; }

    blk_orig = read_reg(0x30c);
    if (blk_orig < 0) goto out;
    if (blk_orig & ~0x1f) { fail = TRIM_PROTECTED; goto out; }
    blk_valid = 1;

    /* fgu_calib is at nvmem offset 0x6, width 2 => block index 3. */
    if (write_reg(0x30c, ((uint32_t)blk_orig & ~0x1fu) | 3u) < 0) { fail = TRIM_IO; goto out; }

    int mode = read_reg(0x310);
    if (mode < 0) goto out;
    /* Set RD_START (bit 1) only; force PG_START (bit 0) and CLR_RDDONE (bit 2) to 0. */
    if (write_reg(0x310, ((uint32_t)mode & ~0x7u) | 0x2u) < 0) { fail = TRIM_IO; goto out; }

    rc = efuse_wait(read_reg, 0x10u, 0x1u);
    if (rc) { fail = (rc == -2) ? TRIM_TIMEOUT : TRIM_IO; goto out; }

    efuse3 = read_reg(0x304);
    if (efuse3 < 0) goto out;
    fail = TRIM_OK;

out:
    if (!unsafe) {
        (void)efuse_clear_done(read_reg, write_reg);
        if (blk_valid) (void)write_reg(0x30c, (uint32_t)blk_orig);
        if (own_rtc) (void)write_reg(0xc10, (uint32_t)rtc_orig);
        if (own_mod) (void)write_reg(0xc08, (uint32_t)mod_orig);
    }
    if (fail == TRIM_OK && efuse3 >= 0) {
        *trim_out = efuse3 & 0x1ff;
        *status_out = TRIM_OK;
        return 1;
    }
    *status_out = fail;
    return 0;
}

/* A change in voltage can reflect load. Never infer charging or capacity
   from direction. Drop the two extremes on each side of each ten-sample
   window. Compare successive windows with a dead band in ADC counts. */
static void filter_voltage(power_state_t *p, int raw, uint32_t gap) {
    if (!raw || gap >= 3000) {
        p->used = p->average = p->trend = 0;
        if (!raw) return;
    }
    int i = p->used++;
    while (i && p->window[i-1] > raw) {
        p->window[i] = p->window[i-1];
        --i;
    }
    p->window[i] = (uint16_t)raw;
    if (p->used < GAUGE_WINDOW) return;
    int sum = 0;
    for (i = 2; i < GAUGE_WINDOW-2; ++i) sum += p->window[i];
    int avg = (sum + (GAUGE_WINDOW-4)/2) / (GAUGE_WINDOW-4);
    int diff = p->average ? avg - p->average : 0;
    if (diff >= 12) p->trend = 1;
    else if (diff <= -12) p->trend = -1;
    else if (diff * p->trend < 6) p->trend = 0;
    p->average = avg;
    p->used = 0;
}

/* Classic Nokia-style 4-bar hysteresis: changes by at most 1 bar and only
   when percent clearly crosses a wide dead-band (~12-14%), stopping load flicker. */
int battery_bars_step(int prev_bars, int prev_valid, int pct) {
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    if (!prev_valid) {
        if (pct >= 75) return 4;
        if (pct >= 50) return 3;
        if (pct >= 25) return 2;
        if (pct >= 8)  return 1;
        return 0;
    }
    if (prev_bars < 0) prev_bars = 0;
    if (prev_bars > 4) prev_bars = 4;
    if (prev_bars == 4 && pct <= 68) return 3;
    if (prev_bars == 3) {
        if (pct >= 82) return 4;
        if (pct <= 43) return 2;
    } else if (prev_bars == 2) {
        if (pct >= 57) return 3;
        if (pct <= 18) return 1;
    } else if (prev_bars == 1) {
        if (pct >= 32) return 2;
        if (pct <= 5)  return 0;
    } else if (prev_bars == 0 && pct >= 12) {
        return 1;
    }
    return prev_bars;
}

void power_poll_ex(power_state_t *p, uint32_t now, rf_battery_t *b,
                   int (*read_reg)(unsigned),
                   int (*write_reg)(unsigned, uint32_t)) {
    if (p->started && now-p->last<1000) return;
    uint32_t gap = now-p->last;
    p->last=now;
    struct classic_inputs in;
    int ok=inputs_read(&in);
    if (!p->started) {
        if (ok && (in.flags & HAS_TRIM) && in.trim<=511) {
            p->trim = (int)in.trim;
            p->trim_status = TRIM_BOARD;
        } else if (write_reg) {
            (void)sc2720_read_fgu_trim(read_reg, write_reg, &p->trim, &p->trim_status);
        } else {
            p->trim = -1;
            p->trim_status = TRIM_UNKNOWN;
        }
        p->started=1;
    }
    if (ok && in.seq!=p->seq) {
        p->seq=in.seq;
        p->changed=now;
        p->fresh=1;
    }
    if (now-p->changed>=15000) p->fresh=0;
    b->valid=ok && p->fresh && (in.flags & HAS_SOC) && in.percent<=100;
    b->percent=b->valid ? (int)in.percent : 0;
    b->charging=b->valid && (in.flags & CHARGING);
    b->usb_online = 0;
    b->charger = CHGR_NONE;
    if (write_reg) (void)sc2720_read_charger(read_reg, &b->usb_online, &b->charger);
    b->raw=sample_gauge(read_reg,&b->status);
    filter_voltage(p,b->raw,gap);
    b->average=p->average;
    b->trend=p->trend;
    b->trim=p->trim;
    b->trim_status=p->trim_status;
    b->mv=gauge_mv(b->average ? b->average : b->raw,p->trim);
    b->estimated=0;
    b->estimated_ocv=0;
    if (!b->valid && b->average && (p->trim<0 || b->mv) &&
        !(ok && p->fresh && (in.flags & CHARGING)) && !b->usb_online) {
        int level=cell_estimate(cell_profile,sizeof(cell_profile)/sizeof(cell_profile[0])-1,b->average);
        if (level>=0) {
            b->estimated=b->valid=1;
            b->percent=level;
        } else if (b->mv && p->trim>=0) {
            level=ocv_estimate_mv(b->mv);
            if (level>=0) {
                b->estimated=b->estimated_ocv=b->valid=1;
                b->percent=level;
            }
        }
    }
    if (b->usb_online || b->charging) {
        /* Remember that USB charged the cell so bars can re-latch higher after unplug. */
        p->rearm_bars = 1;
        p->bar_streak = 0;
        p->bar_pending = -1;
    } else if (b->valid && p->used == 0 && b->average) {
        /* Only update once per completed 10-sample window (never on intermediate ticks). */
        if (!p->bars_valid) {
            p->bars = battery_bars_step(0, 0, b->percent);
            p->bars_valid = 1;
            p->rearm_bars = 0;
            p->bar_streak = 0;
            p->bar_pending = -1;
        } else if (p->rearm_bars) {
            /* After unplugging USB, wait 2 settled windows (~20s) then re-latch cleanly. */
            if (++p->bar_streak >= 2) {
                p->bars = battery_bars_step(0, 0, b->percent);
                p->rearm_bars = 0;
                p->bar_streak = 0;
                p->bar_pending = -1;
            }
        } else {
            /* On battery: monotone-down only + 3 consecutive windows (~30s) to drop 1 bar.
               Prevents bars from ever climbing up or bouncing down on fluctuating voltage. */
            int next = battery_bars_step(p->bars, 1, b->percent);
            if (next < p->bars) {
                if (p->bar_pending == next) {
                    if (++p->bar_streak >= 3) {
                        p->bars = next;
                        p->bar_streak = 0;
                        p->bar_pending = -1;
                    }
                } else {
                    p->bar_pending = next;
                    p->bar_streak = 1;
                }
            } else {
                p->bar_streak = 0;
                p->bar_pending = -1;
            }
        }
    }
    b->bars = p->bars;
    b->bars_valid = p->bars_valid;
}

void power_poll(power_state_t *p, uint32_t now, rf_battery_t *b, int (*read_reg)(unsigned)) {
    power_poll_ex(p, now, b, read_reg, 0);
}

/* A cold start can enter with Power still down. Ignore that entire press. */
int power_edge(power_key_t *key, uint32_t now, int down) {
    if (!key->armed) {
        if (down) key->released=0;
        else if (!key->released) { key->since=now; key->released=1; }
        else if (now-key->since>=80) key->armed=1;
        return POWER_NONE;
    }
    if (down!=key->down) {
        key->down=down;
        key->since=now;
        return down ? POWER_PRESS : POWER_RELEASE;
    }
    return down && now-key->since>=1500 ? POWER_REBOOT : POWER_NONE;
}

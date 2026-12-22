#pragma once
/* Safe UMS9117 low-power idle engine:
 *  1) Cortex-A7 idle source scaling (verified: fplinux clk-ums9117-inherited.c)
 *       0x20e00054 bits [1:0] = ca7_source (0 = 26 MHz XTAL, 3 = ~1 GHz MPLL)
 *     NOTE: ca7_divider (0x20e00038) is intentionally NOT touched — neither stock
 *     TA-1480 kernel.bin nor fplinux modifies it, and ARMv7 WFI already gates
 *     the Cortex-A7 core clock to 0 MHz while sleeping.
 *  2) Real hardware ARMv7 WFI driven by sprd,pike2-timer (verified: ums9117.dtsi,
 *     bootstrap.c):
 *       AON_APB 0x402e0000: EB0 (0x000) BIT(11)|BIT(10), RTC_EB (0x010) BIT(4)|BIT(3),
 *                           CLK_EB0 (0x134) BIT(11), SET regs at +0x1000
 *       TIMER   0x40050000 (32.768 kHz, GIC_SPI 28 = IRQ 60, IRQ_TYPE_LEVEL_HIGH):
 *         LOAD_LO 0x00, LOAD_HI 0x04, CTL 0x10 (BIT(0) period, BIT(1) en, BIT(16) 64b),
 *         INT 0x14 (BIT(0) en, BIT(1) raw, BIT(2) mask, BIT(3) clear)
 *       GIC-400: GICD 0x12001000, GICC 0x12002000 (mapped in entry.c tab[0x120])
 *
 * Uses 32-bit aligned GICD accesses, configures IGROUPR1 / ICFGR3 / EnableGrp0+1,
 * clears FIQEn, waits for 32.768 kHz async clear propagation, and verifies
 * GICC_HPPIR reports IRQ 60 (or 1022 for Group 1 NS with EnableGrp1 set) BEFORE
 * ever executing a single WFI instruction. Keeps CPSR.I=1 masked at all times.
 */
#include <stdint.h>

#ifndef POWER_DFS_REGS_DEFINED
#define POWER_CA7_SRC_REG    (*(volatile uint32_t *)0x20e00054u)
#define POWER_AON_EB0_SET    (*(volatile uint32_t *)0x402e1000u)
#define POWER_AON_RTC_SET    (*(volatile uint32_t *)0x402e1010u)
#define POWER_AON_CLK0_SET   (*(volatile uint32_t *)0x402e1134u)
#define POWER_TMR_LOAD_LO    (*(volatile uint32_t *)0x40050000u)
#define POWER_TMR_LOAD_HI    (*(volatile uint32_t *)0x40050004u)
#define POWER_TMR_CTL        (*(volatile uint32_t *)0x40050010u)
#define POWER_TMR_INT        (*(volatile uint32_t *)0x40050014u)
#define POWER_GICD_CTLR      (*(volatile uint32_t *)0x12001000u)
#define POWER_GICD_IGROUP1   (*(volatile uint32_t *)0x12001084u)
#define POWER_GICD_ISEN1     (*(volatile uint32_t *)0x12001104u)
#define POWER_GICD_ICEN1     (*(volatile uint32_t *)0x12001184u)
#define POWER_GICD_ISPEN1    (*(volatile uint32_t *)0x12001204u)
#define POWER_GICD_ICPEN1    (*(volatile uint32_t *)0x12001284u)
#define POWER_GICD_IPRIO60W  (*(volatile uint32_t *)0x1200143cu)
#define POWER_GICD_ITARG60W  (*(volatile uint32_t *)0x1200183cu)
#define POWER_GICD_ICFGR3    (*(volatile uint32_t *)0x12001c0cu)
#define POWER_GICC_CTLR      (*(volatile uint32_t *)0x12002000u)
#define POWER_GICC_PMR       (*(volatile uint32_t *)0x12002004u)
#define POWER_GICC_BPR       (*(volatile uint32_t *)0x12002008u)
#define POWER_GICC_HPPIR     (*(volatile uint32_t *)0x12002018u)
#endif

#ifndef POWER_DFS_BARRIER
#define POWER_DFS_BARRIER() __asm__ volatile("dsb sy\n\tisb" ::: "memory")
#endif
#ifndef POWER_DFS_PAUSE
#define POWER_DFS_PAUSE()   __asm__ volatile("nop\n\tnop\n\tnop\n\tnop")
#endif
#ifndef POWER_DFS_WFI
#define POWER_DFS_WFI()     __asm__ volatile("dsb sy\n\tisb\n\twfi" ::: "memory")
#endif

#define POWER_CA7_SRC_MASK  3u
#define POWER_TMR_CTL_PER   (1u << 0)
#define POWER_TMR_CTL_EN    (1u << 1)
#define POWER_TMR_CTL_64B   (1u << 16)
#define POWER_TMR_INT_EN    (1u << 0)
#define POWER_TMR_INT_RAW   (1u << 1)
#define POWER_TMR_INT_MASK  (1u << 2)
#define POWER_TMR_INT_CLR   (1u << 3)
#define POWER_GIC_SPI28     (1u << 28) /* GIC_SPI 28 = IRQ 60 */
#define POWER_GIC_IRQ60     60u
#define POWER_GIC_ID_NS_GRP1 1022u

typedef struct {
    int src_state;   /* 0=unprobed, 1=ok, -1=disabled */
    int wfi_state;   /* 0=unprobed, 1=ok, -1=disabled */
    uint32_t orig_src;
    uint32_t wfi_count;
} power_dfs_t;

static power_dfs_t g_power_dfs;

static int power_tmr_stop_clear(uint32_t (*now_ms)(void)) {
    POWER_TMR_CTL &= ~POWER_TMR_CTL_EN;
    POWER_TMR_INT = POWER_TMR_INT_CLR;
    POWER_DFS_BARRIER();
    uint32_t t0 = now_ms();
    int cleared = 0;
    while ((uint32_t)(now_ms() - t0) < 3u) {
        if (!(POWER_TMR_INT & (POWER_TMR_INT_RAW | POWER_TMR_INT_MASK))) {
            cleared = 1;
            break;
        }
        POWER_TMR_INT = POWER_TMR_INT_CLR;
        POWER_DFS_PAUSE();
    }
    POWER_TMR_INT = 0u;
    POWER_GICD_ICPEN1 = POWER_GIC_SPI28;
    POWER_DFS_BARRIER();
    return cleared;
}

static void power_wfi_probe(uint32_t (*now_ms)(void)) {
    /* Turn on verified AON timer gates (SET registers are write-1-to-set). */
    POWER_AON_EB0_SET  = (1u << 11) | (1u << 10);
    POWER_AON_RTC_SET  = (1u << 4)  | (1u << 3);
    POWER_AON_CLK0_SET = (1u << 11);
    POWER_DFS_BARRIER();

    /* Stop & clear any inherited timer state across 32.768 kHz domain. */
    if (!power_tmr_stop_clear(now_ms)) {
        g_power_dfs.wfi_state = -1;
        return;
    }

    /* Configure GIC-400 SPI 28 (IRQ 60) with 32-bit aligned writes BEFORE probing
     * so GICC_HPPIR verifies the full path to CPU0's nIRQ line. */
    POWER_GICD_IGROUP1 &= ~POWER_GIC_SPI28;                    /* Prefer Group 0 (RAZ/WI in NS) */
    POWER_GICD_ICFGR3  &= ~(3u << 24);                         /* IRQ 60 = level-sensitive high */
    POWER_GICD_IPRIO60W = (POWER_GICD_IPRIO60W & ~0xffu) | 0x80u; /* Valid < 0xff in S & NS */
    POWER_GICD_ITARG60W = (POWER_GICD_ITARG60W & ~0xffu) | 0x01u; /* Route to CPU0 */
    POWER_GICD_ICPEN1   = POWER_GIC_SPI28;
    POWER_GICD_ISEN1    = POWER_GIC_SPI28;
    POWER_GICC_BPR      = 0u;
    POWER_GICC_PMR      = 0xffu;
    POWER_GICC_CTLR     = (POWER_GICC_CTLR & ~(1u << 3)) | 3u; /* Clear FIQEn, Enable Grp0+Grp1 */
    POWER_GICD_CTLR    |= 3u;                                  /* Enable Grp0+Grp1 */
    POWER_DFS_BARRIER();

    if (!(POWER_GICD_ISEN1 & POWER_GIC_SPI28) ||
        !(POWER_GICD_CTLR & 3u) ||
        !(POWER_GICC_CTLR & 3u)) {
        POWER_GICD_ICEN1 = POWER_GIC_SPI28;
        g_power_dfs.wfi_state = -1;
        return;
    }

    /* Probe 2 ms one-shot countdown (66 ticks @ 32768 Hz) and confirm GICC_HPPIR
     * actually asserts IRQ 60 (or 1022 if Group 1 NS with EnableGrp1 active). */
    POWER_TMR_LOAD_HI = 0u;
    POWER_TMR_LOAD_LO = 66u;
    POWER_TMR_INT = POWER_TMR_INT_EN;
    POWER_TMR_CTL = (POWER_TMR_CTL & ~(POWER_TMR_CTL_PER | POWER_TMR_CTL_64B)) | POWER_TMR_CTL_EN;
    POWER_DFS_BARRIER();

    uint32_t t0 = now_ms();
    int tmr_ok = 0, gic_ok = 0, hppir_ok = 0;
    while ((uint32_t)(now_ms() - t0) < 12u) {
        if (POWER_TMR_INT & (POWER_TMR_INT_RAW | POWER_TMR_INT_MASK)) tmr_ok = 1;
        if (POWER_GICD_ISPEN1 & POWER_GIC_SPI28) gic_ok = 1;
        uint32_t hppir = POWER_GICC_HPPIR & 0x3ffu;
        if (hppir == POWER_GIC_IRQ60) {
            hppir_ok = 1;
        } else if (hppir == POWER_GIC_ID_NS_GRP1 &&
                   (POWER_GICD_CTLR & 2u) && (POWER_GICC_CTLR & 2u)) {
            hppir_ok = 1;
        }
        if (tmr_ok && gic_ok && hppir_ok) break;
        POWER_DFS_PAUSE();
    }
    int cleared = power_tmr_stop_clear(now_ms);

    if (!tmr_ok || !gic_ok || !hppir_ok || !cleared) {
        POWER_GICD_ICEN1 = POWER_GIC_SPI28;
        g_power_dfs.wfi_state = -1;
        return;
    }

    g_power_dfs.wfi_state = 1;
}

static void power_dfs_idle_ms(uint32_t ms, int deep, uint32_t (*now_ms)(void)) {
    (void)deep;
    if (!ms) return;
    if (ms < 2u) {
        uint32_t st = now_ms();
        while ((uint32_t)(now_ms() - st) < ms) POWER_DFS_PAUSE();
        return;
    }
    if (g_power_dfs.wfi_state == 0) power_wfi_probe(now_ms);

    /* WFI already gates Cortex-A7 core clock to 0 MHz; only switch CA7_SRC to
     * 26 MHz XTAL on non-WFI fallback so we avoid unnecessary MPLL<->XTAL mux
     * transitions on every wake. */
    int did_src = 0;
    if (g_power_dfs.wfi_state < 0) {
        if (g_power_dfs.src_state == 0) {
            g_power_dfs.orig_src = POWER_CA7_SRC_REG;
            if ((g_power_dfs.orig_src & POWER_CA7_SRC_MASK) == 0u) {
                g_power_dfs.src_state = 1;
            } else {
                POWER_CA7_SRC_REG = g_power_dfs.orig_src & ~POWER_CA7_SRC_MASK;
                POWER_DFS_BARRIER();
                if ((POWER_CA7_SRC_REG & POWER_CA7_SRC_MASK) != 0u) {
                    POWER_CA7_SRC_REG = g_power_dfs.orig_src;
                    POWER_DFS_BARRIER();
                    g_power_dfs.src_state = -1;
                } else {
                    g_power_dfs.src_state = 1;
                    did_src = 1;
                }
            }
        } else if (g_power_dfs.src_state > 0) {
            POWER_CA7_SRC_REG = g_power_dfs.orig_src & ~POWER_CA7_SRC_MASK;
            POWER_DFS_BARRIER();
            did_src = 1;
        }
    }

    if (g_power_dfs.wfi_state > 0 &&
        (!(POWER_GICD_ISEN1 & POWER_GIC_SPI28) ||
         !(POWER_GICD_CTLR & 3u) ||
         !(POWER_GICC_CTLR & 3u) ||
         POWER_GICC_PMR < 0x80u)) {
        /* GIC state was disturbed (e.g. across PD_CA7_TOP): re-probe before WFI! */
        g_power_dfs.wfi_state = 0;
        power_wfi_probe(now_ms);
    }

    if (g_power_dfs.wfi_state > 0) {
        /* 32768 Hz ticks (rounded up by 1 tick so wait is never short). */
        uint32_t ticks = ((ms * 32768u) + 999u) / 1000u;
        if (ticks < 33u) ticks = 33u;
        POWER_TMR_CTL &= ~POWER_TMR_CTL_EN;
        POWER_TMR_INT = POWER_TMR_INT_CLR;
        POWER_GICD_ICPEN1 = POWER_GIC_SPI28;
        POWER_TMR_LOAD_HI = 0u;
        POWER_TMR_LOAD_LO = ticks;
        POWER_TMR_INT = POWER_TMR_INT_EN;
        POWER_TMR_CTL = (POWER_TMR_CTL & ~(POWER_TMR_CTL_PER | POWER_TMR_CTL_64B)) | POWER_TMR_CTL_EN;
        POWER_DFS_BARRIER();
        /* Only halt core if timer is definitely armed and not already asserted. */
        if ((POWER_TMR_CTL & POWER_TMR_CTL_EN) &&
            (POWER_TMR_INT & POWER_TMR_INT_EN) &&
            !(POWER_TMR_INT & (POWER_TMR_INT_RAW | POWER_TMR_INT_MASK))) {
            POWER_DFS_WFI();
            g_power_dfs.wfi_count++;
        }
        if (!power_tmr_stop_clear(now_ms)) {
            POWER_GICD_ICEN1 = POWER_GIC_SPI28;
            g_power_dfs.wfi_state = -1;
        }
    } else {
        uint32_t start = now_ms();
        while ((uint32_t)(now_ms() - start) < ms) POWER_DFS_PAUSE();
    }

    if (did_src) {
        POWER_CA7_SRC_REG = g_power_dfs.orig_src;
        POWER_DFS_BARRIER();
    }
}

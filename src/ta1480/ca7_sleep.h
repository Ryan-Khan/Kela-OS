#pragma once
/* Real UMS9117 PD_CA7_TOP deep-sleep standby engine (for 5+ day standby).
 * Modeled verbatim on:
 *   - fplinux arch/arm/mach-ums9117/ums9117-ca7-suspend.c
 *   - fplinux arch/arm/mach-ums9117/ums9117-ca7-resume.S
 *   - Stock Nokia TA-1480 kernel.bin 0xbe2b00..0xbe346c
 *
 * Powers down Cortex-A7 cluster (CPU0 + L1/L2 caches) while keeping DDR (PUB)
 * powered and GIC retained. Wakes on AON_INTC0 BIT(18) (SC2720 PMIC IRQ: brief
 * Power button tap or USB charger plug-in).
 *
 * Every precondition is verified before touching SRAM or PMU; any mismatch
 * refuses cleanly with a diagnostic code so the phone never hangs.
 */
#include <stdint.h>
#include <string.h>

#ifndef CA7_SLEEP_REGS_DEFINED
#define CA7_PMU_BASE         0x402b0000u
#define CA7_AON_APB_BASE     0x402e0000u
#define CA7_AON_INTC_BASE    0x40200000u
#define CA7_RESUME_SRAM      ((volatile uint32_t *)0x00000000u)
#define CA7_REG(base, off)   (*(volatile uint32_t *)((base) + (off)))
#endif

#define CA7_SYSCON_SET       0x1000u
#define CA7_SYSCON_CLR       0x2000u

#define CA7_PMU_PD_CA7_CFG   0x0000u
#define CA7_PMU_DBG_SD_EN    (1u << 28)
#define CA7_PMU_PD_SEL       (1u << 27)
#define CA7_PMU_PD_AP_CFG    0x0018u
#define CA7_PMU_PD_PUB_CFG   0x005cu
#define CA7_PMU_FORCE_SD     (1u << 25)
#define CA7_PMU_AUTO_SD_EN   (1u << 24)
#define CA7_PMU_SLEEP_CTRL   0x00ccu
#define CA7_PMU_PUB_FSLP     ((1u << 31) | (1u << 30) | (1u << 29))
#define CA7_PMU_AP_FSLP      ((1u << 23) | (1u << 16) | (1u << 10))
#define CA7_PMU_AP_DSLP_ENA  0x0208u
#define CA7_PMU_TOP_DSLP_ENA 0x0214u
#define CA7_PMU_DSLP_BIT     (1u << 0)
#define CA7_PMU_PUB_ACC_RDY  0x0250u
#define CA7_PMU_GIC_RST_EN   0x0358u

#define CA7_AON_EB0          0x0000u
#define CA7_AON_EB0_INTC     (1u << 15)
#define CA7_AON_CA7_CFG0     0x05e4u
#define CA7_AON_VINITHI_C0   (1u << 0)

#define CA7_INTC_RAW         0x0004u
#define CA7_INTC_ENABLE      0x0008u
#define CA7_INTC_DISABLE     0x000cu
#define CA7_INTC_PMIC_IRQ    (1u << 18)

/* SC2720 PMIC & EIC_DBNC registers (offsets from 0x40608000, verified against
 * upstream Linux drivers/gpio/gpio-pmic-eic-sprd.c & fplinux 0034-sc2720-pmic-eic.patch).
 * Classic-Solo's syscode.c:eic_enable() writes EIC_DBNC_IE = 0, so without arming
 * EIC1 here neither Power (EIC1) nor any button can raise AON_INTC0 BIT(18). */
#define CA7_PMIC_INT_RAW     0x00c4u
#define CA7_PMIC_INT_EN      0x00c8u
#define CA7_PMIC_INT_EIC     (1u << 4)
#define CA7_EIC_DATA         0x0280u
#define CA7_EIC_DMSK         0x0284u
#define CA7_EIC_IEV          0x0294u
#define CA7_EIC_IE           0x0298u
#define CA7_EIC_RIS          0x029cu
#define CA7_EIC_MIS          0x02a0u
#define CA7_EIC_IC           0x02a4u
#define CA7_EIC_TRIG         0x02a8u
#define CA7_EIC_CTRL1        0x02c4u /* EIC_CTRL0 (0x40) + 1*4 for EIC1 */
#define CA7_EIC_PB_BIT       (1u << 1) /* Red End/Hang-up / Power key (active-low) */
#define CA7_PMIC_MOD_EN      0x0c08u
#define CA7_PMIC_RTC_CLK_EN  0x0c10u
#define CA7_PMIC_EIC_CLK_BIT (1u << 3)
#define CA7_PMIC_ARCH_EN     0x0e40u
#define CA7_PMIC_ARCH_BIT    (1u << 0)

/* SC2720 RTC (0x40608200, PMIC_INT BIT(1) -> AON_INTC0 BIT(18)): 1-second tick
 * verified live on TA-1480 (woke=1, 750 ms PD_CA7_TOP power-down + SRAM resume). */
#define CA7_PMIC_INT_RTC     (1u << 1)
#define CA7_RTC_INT_EN       0x0230u
#define CA7_RTC_INT_RAW      0x0234u
#define CA7_RTC_INT_CLR      0x0238u
#define CA7_RTC_SEC_BIT      (1u << 0)

/* GIC-400 SPI 38 (IRQ 70 = SC2720 PMIC) so even a WFI-only fallthrough wakes. */
#ifndef CA7_GICD_BASE
#define CA7_GICD_BASE        0x12001000u
#endif
#ifndef CA7_GICC_BASE
#define CA7_GICC_BASE        0x12002000u
#endif
#define CA7_GIC_IRQ70_BIT    (1u << 6) /* IRQ 70 = word 2, bit 6 */
#define CA7_GICD_CTLR_OFF    0x0000u
#define CA7_GICD_IGROUP2_OFF 0x0088u
#define CA7_GICD_ISEN2_OFF   0x0108u
#define CA7_GICD_ICEN2_OFF   0x0188u
#define CA7_GICD_ISPEN2_OFF  0x0208u
#define CA7_GICD_ICPEN2_OFF  0x0288u
#define CA7_GICD_IPRIO70_OFF 0x0444u
#define CA7_GICD_ITARG70_OFF 0x0844u
#define CA7_GICD_ICFGR4_OFF  0x0c10u
#define CA7_GICC_CTLR_OFF    0x0000u
#define CA7_GICC_PMR_OFF     0x0004u
#define CA7_GICC_BPR_OFF     0x0008u

typedef struct {
    uint32_t old_mod, old_rtc, old_arch, old_pmic_ie;
    uint32_t old_dmsk, old_iev, old_ie, old_trig;
    int armed;
} ca7_eic1_state_t;

typedef struct {
    uint32_t r4_r12[9];
    uint32_t sp;
    uint32_t lr;
    uint32_t cpsr;
    uint32_t sctlr;
    uint32_t actlr;
    uint32_t ttbr0;
    uint32_t ttbcr;
    uint32_t dacr;
    uint32_t cpacr;
    uint32_t vbar;
    uint32_t fpexc;
    uint32_t fpscr;
    uint32_t pad;
    uint64_t d8_d15[8];
    uint32_t pad2[2];
} __attribute__((aligned(32))) ca7_ctx_t;
_Static_assert(__builtin_offsetof(ca7_ctx_t, fpexc) == 76, "fpexc offset");
_Static_assert(__builtin_offsetof(ca7_ctx_t, fpscr) == 80, "fpscr offset");
_Static_assert(__builtin_offsetof(ca7_ctx_t, d8_d15) == 88, "d8_d15 offset");
_Static_assert(sizeof(ca7_ctx_t) == 160, "ca7_ctx_t size");

typedef struct {
    int last_rc;       /* 0=ok/ready, >0=snapshot reject bit, <0=runtime err */
    uint32_t count;    /* Successful wake count */
} ca7_sleep_stat_t;

#ifndef CA7_SLEEP_HOST_TEST
static ca7_sleep_stat_t g_ca7_sleep;
static ca7_ctx_t g_ca7_ctx;
extern void clean_invalidate_dcache(void);
extern int classic_ca7_suspend_do(ca7_ctx_t *ctx, volatile uint32_t *dslp_set,
                                  volatile uint32_t *aon_raw, uint32_t pmic_bit);
extern void classic_ca7_resume_entry(void);

/* ARMv7 assembly: saves CPU/CP15 state to DDR, cleans+invalidates L1/L2,
 * triggers CA7_TOP_DSLP_ENA, and enters WFI. Resume runs with MMU OFF from
 * the 18-word SRAM trampoline (r0 = &g_ca7_ctx, 1:1 VA == PA in Classic-Solo). */
__asm__(
".pushsection .text.ca7_sleep, \"ax\", %progbits\n"
".p2align 2\n"
".arm\n"
".fpu vfpv4\n"
".global classic_ca7_suspend_do\n"
".type classic_ca7_suspend_do, %function\n"
"classic_ca7_suspend_do:\n"
"    stmia r0, {r4-r12}\n"
"    str   sp, [r0, #36]\n"
"    str   lr, [r0, #40]\n"
"    mrs   r4, CPSR\n"
"    str   r4, [r0, #44]\n"
"    mrc   p15, 0, r4, c1, c0, 0\n"   /* SCTLR */
"    str   r4, [r0, #48]\n"
"    mrc   p15, 0, r4, c1, c0, 1\n"   /* ACTLR */
"    str   r4, [r0, #52]\n"
"    mrc   p15, 0, r4, c2, c0, 0\n"   /* TTBR0 */
"    str   r4, [r0, #56]\n"
"    mrc   p15, 0, r4, c2, c0, 2\n"   /* TTBCR */
"    str   r4, [r0, #60]\n"
"    mrc   p15, 0, r4, c3, c0, 0\n"   /* DACR */
"    str   r4, [r0, #64]\n"
"    mrc   p15, 0, r4, c1, c0, 2\n"   /* CPACR */
"    str   r4, [r0, #68]\n"
"    mrc   p15, 0, r4, c12, c0, 0\n"  /* VBAR */
"    str   r4, [r0, #72]\n"
"    mov   r5, #0\n"
"    str   r5, [r0, #76]\n"           /* default saved fpexc = 0 */
"    ldr   r4, [r0, #68]\n"           /* check CP10+CP11 full access in CPACR */
"    and   r4, r4, #0x00f00000\n"
"    cmp   r4, #0x00f00000\n"
"    bne   0f\n"
"    vmrs  r4, fpexc\n"               /* save FPEXC (reset to 0 by PD_CA7_TOP!) */
"    str   r4, [r0, #76]\n"
"    tst   r4, #0x40000000\n"         /* FPEXC.EN set? */
"    beq   0f\n"
"    vmrs  r5, fpscr\n"
"    str   r5, [r0, #80]\n"
"    add   r5, r0, #88\n"
"    vstmia r5, {d8-d15}\n"           /* save callee-saved VFP/NEON state */
"0:  cpsid aif\n"
"    mov   r8, r0\n"                  /* preserve ctx across clean_invalidate_dcache */
"    mov   r9, r1\n"                  /* dslp_set (0x402b1214) */
"    mov   r10, r2\n"                 /* aon_raw  (0x40200004) */
"    mov   r11, r3\n"                 /* pmic_bit (1<<18) */
"    bl    clean_invalidate_dcache\n"
"    ldr   r4, [r10]\n"
"    tst   r4, r11\n"
"    bne   1f\n"
"    mov   r4, #1\n"
"    str   r4, [r9]\n"
"    dsb   sy\n"
"    sub   r5, r9, #0x1000\n"         /* 0x402b0214 */
"    ldr   r4, [r5]\n"
"    tst   r4, #1\n"
"    beq   1f\n"
"    dsb   sy\n"
"    isb\n"
"    wfi\n"
"    mov   r4, #1\n"                  /* fell through: clear DSLP request */
"    add   r5, r9, #0x1000\n"         /* 0x402b2214 */
"    str   r4, [r5]\n"
"    dsb   sy\n"
"1:  mov   r0, r8\n"
"    ldr   sp, [r0, #36]\n"
"    ldr   lr, [r0, #40]\n"
"    ldr   r1, [r0, #44]\n"
"    ldmia r0, {r4-r12}\n"
"    msr   CPSR_cxsf, r1\n"
"    mov   r0, #0\n"
"    bx    lr\n"

".p2align 2\n"
".global classic_ca7_resume_entry\n"
".type classic_ca7_resume_entry, %function\n"
"classic_ca7_resume_entry:\n"
"    cpsid aif\n"
"    msr   CPSR_c, #0xdf\n"           /* SYS mode, IRQ+FIQ masked */
"    ldr   r4, [r0, #52]\n"           /* ACTLR */
"    mcr   p15, 0, r4, c1, c0, 1\n"
"    ldr   r4, [r0, #68]\n"           /* CPACR */
"    mcr   p15, 0, r4, c1, c0, 2\n"
"    ldr   r4, [r0, #72]\n"           /* VBAR */
"    mcr   p15, 0, r4, c12, c0, 0\n"
"    ldr   r4, [r0, #60]\n"           /* TTBCR */
"    mcr   p15, 0, r4, c2, c0, 2\n"
"    ldr   r4, [r0, #56]\n"           /* TTBR0 */
"    mcr   p15, 0, r4, c2, c0, 0\n"
"    ldr   r4, [r0, #64]\n"           /* DACR */
"    mcr   p15, 0, r4, c3, c0, 0\n"
"    mov   r4, #0\n"
"    mcr   p15, 0, r4, c7, c5, 0\n"   /* ICIALLU */
"    mcr   p15, 0, r4, c7, c5, 6\n"   /* BPIALL */
"    mcr   p15, 0, r4, c8, c7, 0\n"   /* TLBIALL */
"    dsb   sy\n"
"    isb\n"
"    ldr   r4, [r0, #48]\n"           /* SCTLR (re-enables MMU + D/I caches) */
"    mcr   p15, 0, r4, c1, c0, 0\n"
"    isb\n"
"    ldr   r4, [r0, #68]\n"           /* restore VFPv4 if CP10+CP11 enabled */
"    and   r4, r4, #0x00f00000\n"
"    cmp   r4, #0x00f00000\n"
"    bne   2f\n"
"    ldr   r4, [r0, #76]\n"           /* saved FPEXC */
"    tst   r4, #0x40000000\n"
"    beq   2f\n"
"    mov   r5, #0x40000000\n"         /* enable VFP before FPSCR / d8-d15 */
"    vmsr  fpexc, r5\n"
"    isb\n"
"    ldr   r5, [r0, #80]\n"
"    vmsr  fpscr, r5\n"
"    add   r5, r0, #88\n"
"    vldmia r5, {d8-d15}\n"
"    vmsr  fpexc, r4\n"               /* restore exact FPEXC (EN=1) */
"    isb\n"
"2:  ldr   sp, [r0, #36]\n"
"    ldr   lr, [r0, #40]\n"
"    ldr   r1, [r0, #44]\n"
"    ldmia r0, {r4-r12}\n"
"    msr   CPSR_cxsf, r1\n"
"    mov   r0, #1\n"
"    bx    lr\n"
".popsection\n"
);
#endif

/* Verified 18-word ARMv7 SRAM trampoline from fplinux ums9117-ca7-resume.S
 * (assembled & checked via clang-21 + llvm-objdump-21). */
static const uint32_t k_ca7_trampoline[18] = {
    0xe28f0034u, /* add  r0, pc, #52        */
    0xe5901000u, /* ldr  r1, [r0]           */
    0xe300c000u, /* movw ip, #0             */
    0xe340c040u, /* movt ip, #0x40          */
    0xe5912000u, /* ldr  r2, [r1]           */
    0xe3120001u, /* tst  r2, #1             */
    0x1a000003u, /* bne  ready              */
    0xe25cc001u, /* subs ip, ip, #1         */
    0x1afffffau, /* bne  loop               */
    0xe320f003u, /* wfi                     */
    0xeafffffdu, /* b    hang               */
    0xf57ff04fu, /* dsb  sy                 */
    0xe5901004u, /* ldr  r1, [r0, #4]       */
    0xe5900008u, /* ldr  r0, [r0, #8]       */
    0xe12fff11u, /* bx   r1                 */
    CA7_PMU_BASE + CA7_PMU_PUB_ACC_RDY,
    0u,          /* resume entry addr */
    0u,          /* &g_ca7_ctx */
};

#ifndef CA7_SLEEP_HOST_TEST
static int ca7_set_bit(uint32_t base, uint32_t off, uint32_t mask, int set) {
    if (!!(CA7_REG(base, off) & mask) == !!set) return 0;
    CA7_REG(base, off + (set ? CA7_SYSCON_SET : CA7_SYSCON_CLR)) = mask;
    return !!(CA7_REG(base, off) & mask) == !!set ? 0 : -1;
}
#endif

/* Read-only precondition check matching ums9117_ca7_snapshot().
 * Returns 0 if ready, >0 diagnostic code if hardware state refuses. */
static int ca7_sleep_check(int *pub_auto, int *ap_ctrl_ca7, int *gic_rst, int *high_vec) {
    uint32_t ca7 = CA7_REG(CA7_PMU_BASE, CA7_PMU_PD_CA7_CFG);
    uint32_t ap  = CA7_REG(CA7_PMU_BASE, CA7_PMU_PD_AP_CFG);
    uint32_t pub = CA7_REG(CA7_PMU_BASE, CA7_PMU_PD_PUB_CFG);
    uint32_t slp = CA7_REG(CA7_PMU_BASE, CA7_PMU_SLEEP_CTRL);
    uint32_t apd = CA7_REG(CA7_PMU_BASE, CA7_PMU_AP_DSLP_ENA);
    uint32_t tpd = CA7_REG(CA7_PMU_BASE, CA7_PMU_TOP_DSLP_ENA);
    uint32_t rdy = CA7_REG(CA7_PMU_BASE, CA7_PMU_PUB_ACC_RDY);
    if ((ca7 | ap | pub) & CA7_PMU_FORCE_SD) return 1;
    if (ca7 & CA7_PMU_DBG_SD_EN) return 2;
    if (!(ca7 & CA7_PMU_AUTO_SD_EN)) return 3;
    if (slp & (CA7_PMU_AP_FSLP | CA7_PMU_PUB_FSLP)) return 4;
    if ((apd | tpd) & CA7_PMU_DSLP_BIT) return 5;
    if (!(rdy & 1u)) return 6;
    if (pub_auto)    *pub_auto    = !!(pub & CA7_PMU_AUTO_SD_EN);
    if (ap_ctrl_ca7) *ap_ctrl_ca7 = !!(ca7 & CA7_PMU_PD_SEL);
    if (gic_rst)     *gic_rst     = !!(CA7_REG(CA7_PMU_BASE, CA7_PMU_GIC_RST_EN) & 1u);
    if (high_vec)    *high_vec    = !!(CA7_REG(CA7_AON_APB_BASE, CA7_AON_CA7_CFG0) & CA7_AON_VINITHI_C0);
    return 0;
}

#ifndef CA7_ADI_READ
static inline int ca7_adi_read_hw(uint32_t off) {
    volatile uint32_t *req = (volatile uint32_t *)0x40600028u;
    volatile uint32_t *rep = (volatile uint32_t *)0x4060002cu;
    *req = 0x40608000u + off;
    for (unsigned spin = 0; spin < 8192u; spin++) {
        uint32_t v = *rep;
        if (!(v & 0x80000000u)) return (int)(v & 0xffffu);
    }
    return -1;
}
static inline int ca7_adi_write_hw(uint32_t off, uint32_t val) {
    volatile uint32_t *st = (volatile uint32_t *)0x40600030u;
    for (unsigned spin = 0; spin < 8192u; spin++) {
        if (!(*st & 0x800u)) {
            *(volatile uint32_t *)(0x40608000u + off) = val & 0xffffu;
            return 0;
        }
    }
    return -1;
}
#define CA7_ADI_READ(off)       ca7_adi_read_hw(off)
#define CA7_ADI_WRITE(off, val) ca7_adi_write_hw((off), (val))
#endif

static void ca7_eic1_restore(const ca7_eic1_state_t *st) {
    if (!st->armed) return;
    (void)CA7_ADI_WRITE(CA7_EIC_IE, st->old_ie & ~CA7_EIC_PB_BIT);
    (void)CA7_ADI_WRITE(CA7_EIC_TRIG, st->old_trig & ~CA7_EIC_PB_BIT);
    (void)CA7_ADI_WRITE(CA7_EIC_IC, CA7_EIC_PB_BIT);
    (void)CA7_ADI_WRITE(CA7_EIC_IEV, (st->old_iev & CA7_EIC_PB_BIT) |
                                     ((uint32_t)CA7_ADI_READ(CA7_EIC_IEV) & ~CA7_EIC_PB_BIT));
    (void)CA7_ADI_WRITE(CA7_EIC_IE, st->old_ie);
    (void)CA7_ADI_WRITE(CA7_EIC_TRIG, st->old_trig);
    if (!(st->old_dmsk & CA7_EIC_PB_BIT))
        (void)CA7_ADI_WRITE(CA7_EIC_DMSK, (uint32_t)CA7_ADI_READ(CA7_EIC_DMSK) & ~CA7_EIC_PB_BIT);
    if (!(st->old_pmic_ie & CA7_PMIC_INT_EIC))
        (void)CA7_ADI_WRITE(CA7_PMIC_INT_EN, (uint32_t)CA7_ADI_READ(CA7_PMIC_INT_EN) & ~CA7_PMIC_INT_EIC);
}

/* Arm SC2720 EIC1 (red Power / End button, active-low) to assert PMIC_INT ->
 * AON_INTC0 BIT(18). Returns 0 on success, 8/9/-6 on refusal/readback error. */
static int ca7_eic1_arm(ca7_eic1_state_t *st, uint32_t (*now_ms)(void)) {
    memset(st, 0, sizeof(*st));
    int mod = CA7_ADI_READ(CA7_PMIC_MOD_EN);
    int rtc = CA7_ADI_READ(CA7_PMIC_RTC_CLK_EN);
    int arch = CA7_ADI_READ(CA7_PMIC_ARCH_EN);
    int pmic_ie = CA7_ADI_READ(CA7_PMIC_INT_EN);
    int dmsk = CA7_ADI_READ(CA7_EIC_DMSK);
    int iev = CA7_ADI_READ(CA7_EIC_IEV);
    int ie = CA7_ADI_READ(CA7_EIC_IE);
    int trig = CA7_ADI_READ(CA7_EIC_TRIG);
    if (mod < 0 || rtc < 0 || arch < 0 || pmic_ie < 0 ||
        dmsk < 0 || iev < 0 || ie < 0 || trig < 0) return 8;

    st->old_mod = (uint32_t)mod;
    st->old_rtc = (uint32_t)rtc;
    st->old_arch = (uint32_t)arch;
    st->old_pmic_ie = (uint32_t)pmic_ie;
    st->old_dmsk = (uint32_t)dmsk;
    st->old_iev = (uint32_t)iev;
    st->old_ie = (uint32_t)ie;
    st->old_trig = (uint32_t)trig;
    st->armed = 1;

    if (CA7_ADI_WRITE(CA7_PMIC_MOD_EN, st->old_mod | CA7_PMIC_EIC_CLK_BIT) ||
        CA7_ADI_WRITE(CA7_PMIC_RTC_CLK_EN, st->old_rtc | CA7_PMIC_EIC_CLK_BIT) ||
        CA7_ADI_WRITE(CA7_PMIC_ARCH_EN, st->old_arch | CA7_PMIC_ARCH_BIT) ||
        CA7_ADI_WRITE(CA7_EIC_DMSK, st->old_dmsk | CA7_EIC_PB_BIT)) {
        ca7_eic1_restore(st);
        return -6;
    }

    int data = CA7_ADI_READ(CA7_EIC_DATA);
    if (data < 0 || !(data & (int)CA7_EIC_PB_BIT)) {
        /* EIC1 is currently pressed (low) or unreadable: refuse to arm! */
        ca7_eic1_restore(st);
        return 8;
    }

    /* Follow upstream sprd_pmic_eic_bus_sync_unlock sequence for level-low PB:
     * mask -> clear TRIG -> clear IC -> IEV=0 (active-low) -> unmask IE -> TRIG. */
    if (CA7_ADI_WRITE(CA7_EIC_IE, st->old_ie & ~CA7_EIC_PB_BIT) ||
        CA7_ADI_WRITE(CA7_EIC_TRIG, st->old_trig & ~CA7_EIC_PB_BIT) ||
        CA7_ADI_WRITE(CA7_EIC_IC, CA7_EIC_PB_BIT) ||
        CA7_ADI_WRITE(CA7_EIC_IEV, st->old_iev & ~CA7_EIC_PB_BIT) ||
        CA7_ADI_WRITE(CA7_PMIC_INT_EN, st->old_pmic_ie | CA7_PMIC_INT_EIC) ||
        CA7_ADI_WRITE(CA7_EIC_IE, st->old_ie | CA7_EIC_PB_BIT) ||
        CA7_ADI_WRITE(CA7_EIC_TRIG, st->old_trig | CA7_EIC_PB_BIT)) {
        ca7_eic1_restore(st);
        return -6;
    }

    /* Allow 32.768 kHz PMIC EIC sync (4 ms). */
    if (now_ms) {
        uint32_t t0 = now_ms();
        while ((uint32_t)(now_ms() - t0) < 4u) { }
    }

    int rb_ie = CA7_ADI_READ(CA7_EIC_IE);
    int rb_dmsk = CA7_ADI_READ(CA7_EIC_DMSK);
    int rb_pie = CA7_ADI_READ(CA7_PMIC_INT_EN);
    int rb_mis = CA7_ADI_READ(CA7_EIC_MIS);
    int rb_praw = CA7_ADI_READ(CA7_PMIC_INT_RAW);
    if (rb_ie < 0 || rb_dmsk < 0 || rb_pie < 0 || rb_mis < 0 || rb_praw < 0 ||
        !((uint32_t)rb_ie & CA7_EIC_PB_BIT) ||
        !((uint32_t)rb_dmsk & CA7_EIC_PB_BIT) ||
        !((uint32_t)rb_pie & CA7_PMIC_INT_EIC)) {
        ca7_eic1_restore(st);
        return -6;
    }
    if (((uint32_t)rb_mis & CA7_EIC_PB_BIT) || ((uint32_t)rb_praw & CA7_PMIC_INT_EIC)) {
        ca7_eic1_restore(st);
        return 9;
    }
    return 0;
}

#ifndef CA7_SLEEP_HOST_TEST
/* Non-destructive live probe: arms SC2720 EIC1 + AON_INTC0 + GIC SPI 38
 * WITHOUT entering WFI or PD_CA7_TOP, waits up to timeout_ms for a brief red
 * Power button tap, records every hardware bit along the wake chain into out,
 * and restores all registers cleanly. */
static void ca7_hex4(uint32_t v, char *o) {
    static const char h[] = "0123456789abcdef";
    o[0] = h[(v >> 12) & 15u];
    o[1] = h[(v >> 8) & 15u];
    o[2] = h[(v >> 4) & 15u];
    o[3] = h[v & 15u];
    o[4] = 0;
}

static void ca7_probe_eic1_live(uint32_t (*now_ms)(void), uint32_t timeout_ms, char out[36]) {
    int ctrl1 = CA7_ADI_READ(CA7_EIC_CTRL1);
    int gate_added = !(CA7_REG(CA7_AON_APB_BASE, CA7_AON_EB0) & CA7_AON_EB0_INTC);
    if (ca7_set_bit(CA7_AON_APB_BASE, CA7_AON_EB0, CA7_AON_EB0_INTC, 1)) {
        strcpy(out, "E1:AON_EB0 fail");
        return;
    }
    ca7_eic1_state_t eic_st;
    int erc = ca7_eic1_arm(&eic_st, now_ms);
    if (erc) {
        if (gate_added) (void)ca7_set_bit(CA7_AON_APB_BASE, CA7_AON_EB0, CA7_AON_EB0_INTC, 0);
        strcpy(out, "E1:arm=");
        char *p = out + 7;
        if (erc < 0) { *p++ = '-'; erc = -erc; }
        *p++ = (char)('0' + (erc % 10));
        *p++ = ' '; *p++ = 'C';
        ca7_hex4((uint32_t)(ctrl1 < 0 ? 0 : ctrl1), p);
        return;
    }
    int irq_added = !(CA7_REG(CA7_AON_INTC_BASE, CA7_INTC_ENABLE) & CA7_INTC_PMIC_IRQ);
    if (irq_added) CA7_REG(CA7_AON_INTC_BASE, CA7_INTC_ENABLE) = CA7_INTC_PMIC_IRQ;

    uint32_t old_igrp2 = CA7_REG(CA7_GICD_BASE, CA7_GICD_IGROUP2_OFF);
    uint32_t old_icfg4 = CA7_REG(CA7_GICD_BASE, CA7_GICD_ICFGR4_OFF);
    uint32_t old_iprio = CA7_REG(CA7_GICD_BASE, CA7_GICD_IPRIO70_OFF);
    uint32_t old_itarg = CA7_REG(CA7_GICD_BASE, CA7_GICD_ITARG70_OFF);
    uint32_t old_gdctl = CA7_REG(CA7_GICD_BASE, CA7_GICD_CTLR_OFF);
    uint32_t old_gcctl = CA7_REG(CA7_GICC_BASE, CA7_GICC_CTLR_OFF);
    uint32_t old_pmr   = CA7_REG(CA7_GICC_BASE, CA7_GICC_PMR_OFF);
    uint32_t old_bpr   = CA7_REG(CA7_GICC_BASE, CA7_GICC_BPR_OFF);
    int gic_added = !(CA7_REG(CA7_GICD_BASE, CA7_GICD_ISEN2_OFF) & CA7_GIC_IRQ70_BIT);

    CA7_REG(CA7_GICD_BASE, CA7_GICD_IGROUP2_OFF) = old_igrp2 & ~CA7_GIC_IRQ70_BIT;
    CA7_REG(CA7_GICD_BASE, CA7_GICD_ICFGR4_OFF)  = old_icfg4 & ~(3u << 12);
    CA7_REG(CA7_GICD_BASE, CA7_GICD_IPRIO70_OFF) = (old_iprio & ~(0xffu << 16)) | (0x80u << 16);
    CA7_REG(CA7_GICD_BASE, CA7_GICD_ITARG70_OFF) = (old_itarg & ~(0xffu << 16)) | (0x01u << 16);
    CA7_REG(CA7_GICD_BASE, CA7_GICD_ICPEN2_OFF)  = CA7_GIC_IRQ70_BIT;
    CA7_REG(CA7_GICD_BASE, CA7_GICD_ISEN2_OFF)   = CA7_GIC_IRQ70_BIT;
    CA7_REG(CA7_GICC_BASE, CA7_GICC_BPR_OFF)     = 0u;
    CA7_REG(CA7_GICC_BASE, CA7_GICC_PMR_OFF)     = 0xffu;
    CA7_REG(CA7_GICC_BASE, CA7_GICC_CTLR_OFF)    = (old_gcctl & ~(1u << 3)) | 3u;
    CA7_REG(CA7_GICD_BASE, CA7_GICD_CTLR_OFF)    = old_gdctl | 3u;
    __asm__ volatile("dsb sy\n\tisb" ::: "memory");

    int saw_d = 0, saw_r = 0, saw_m = 0, saw_p = 0, saw_a = 0, saw_g = 0;
    int d_base = CA7_ADI_READ(CA7_EIC_DATA);
    uint32_t eic_base = d_base < 0 ? 0u : (uint32_t)d_base;
    uint32_t eic_xor = 0u, k_hit = 0u;
    volatile uint32_t *kpd_raw = (volatile uint32_t *)0x40250008u;
    volatile uint32_t *kpd_sts = (volatile uint32_t *)0x4025002cu;
    uint32_t t0 = now_ms();
    while ((uint32_t)(now_ms() - t0) < timeout_ms) {
        int d = CA7_ADI_READ(CA7_EIC_DATA);
        int r = CA7_ADI_READ(CA7_EIC_RIS);
        int m = CA7_ADI_READ(CA7_EIC_MIS);
        int p = CA7_ADI_READ(CA7_PMIC_INT_RAW);
        uint32_t a = CA7_REG(CA7_AON_INTC_BASE, CA7_INTC_RAW);
        uint32_t g = CA7_REG(CA7_GICD_BASE, CA7_GICD_ISPEN2_OFF);
        if (d >= 0) {
            eic_xor |= ((uint32_t)d ^ eic_base);
            if (!((uint32_t)d & CA7_EIC_PB_BIT)) saw_d = 1;
        }
        if (r >= 0 && ((uint32_t)r & CA7_EIC_PB_BIT)) saw_r = 1;
        if (m >= 0 && ((uint32_t)m & CA7_EIC_PB_BIT)) saw_m = 1;
        if (p >= 0 && ((uint32_t)p & CA7_PMIC_INT_EIC)) saw_p = 1;
        if (a & CA7_INTC_PMIC_IRQ) saw_a = 1;
        if (g & CA7_GIC_IRQ70_BIT) saw_g = 1;
        if (*kpd_raw & 0xffu) k_hit = *kpd_sts & 0xffu;
        if (saw_d && saw_a && saw_g) break;
    }

    if (gic_added) CA7_REG(CA7_GICD_BASE, CA7_GICD_ICEN2_OFF) = CA7_GIC_IRQ70_BIT;
    CA7_REG(CA7_GICD_BASE, CA7_GICD_ICPEN2_OFF)  = CA7_GIC_IRQ70_BIT;
    CA7_REG(CA7_GICD_BASE, CA7_GICD_IGROUP2_OFF) = old_igrp2;
    CA7_REG(CA7_GICD_BASE, CA7_GICD_ICFGR4_OFF)  = old_icfg4;
    CA7_REG(CA7_GICD_BASE, CA7_GICD_IPRIO70_OFF) = old_iprio;
    CA7_REG(CA7_GICD_BASE, CA7_GICD_ITARG70_OFF) = old_itarg;
    CA7_REG(CA7_GICC_BASE, CA7_GICC_BPR_OFF)     = old_bpr;
    CA7_REG(CA7_GICC_BASE, CA7_GICC_PMR_OFF)     = old_pmr;
    CA7_REG(CA7_GICC_BASE, CA7_GICC_CTLR_OFF)    = old_gcctl;
    CA7_REG(CA7_GICD_BASE, CA7_GICD_CTLR_OFF)    = old_gdctl;
    if (irq_added) CA7_REG(CA7_AON_INTC_BASE, CA7_INTC_DISABLE) = CA7_INTC_PMIC_IRQ;
    ca7_eic1_restore(&eic_st);
    if (gate_added) (void)ca7_set_bit(CA7_AON_APB_BASE, CA7_AON_EB0, CA7_AON_EB0_INTC, 0);
    __asm__ volatile("dsb sy\n\tisb" ::: "memory");

    /* Format: "X0002 D1R1M1P1A1G1 K00" (22 chars, fits in 36 bytes) */
    static const char hx[] = "0123456789abcdef";
    char *o = out;
    *o++='X'; ca7_hex4(eic_xor & 0xffffu, o); o += 4; *o++=' ';
    *o++='D'; *o++=(char)('0'+saw_d);
    *o++='R'; *o++=(char)('0'+saw_r);
    *o++='M'; *o++=(char)('0'+saw_m);
    *o++='P'; *o++=(char)('0'+saw_p);
    *o++='A'; *o++=(char)('0'+saw_a);
    *o++='G'; *o++=(char)('0'+saw_g); *o++=' ';
    *o++='K'; *o++=hx[(k_hit >> 4) & 15u]; *o++=hx[k_hit & 15u]; *o = 0;
}

/* Enter PD_CA7_TOP deep sleep once; wakes on SC2720 RTC 1-second tick
 * (verified live on TA-1480: woke=1, 750 ms cluster power-down + SRAM resume)
 * OR instantly on SC2720 EIC1 (red End/Power button).
 * Returns 1 if core powered down and woke cleanly, 0 if refused/WFI-only/aborted. */
static int ca7_sleep_enter(uint32_t (*now_ms)(void)) {
    int pub_auto = 0, ap_ctrl_ca7 = 0, gic_rst = 0, high_vec = 0;
    int chk = ca7_sleep_check(&pub_auto, &ap_ctrl_ca7, &gic_rst, &high_vec);
    if (chk) { g_ca7_sleep.last_rc = chk; return 0; }

    int gate_added = !(CA7_REG(CA7_AON_APB_BASE, CA7_AON_EB0) & CA7_AON_EB0_INTC);
    if (ca7_set_bit(CA7_AON_APB_BASE, CA7_AON_EB0, CA7_AON_EB0_INTC, 1)) {
        g_ca7_sleep.last_rc = -1;
        return 0;
    }

    int old_rtc_ie = CA7_ADI_READ(CA7_RTC_INT_EN);
    if (old_rtc_ie < 0) {
        if (gate_added) (void)ca7_set_bit(CA7_AON_APB_BASE, CA7_AON_EB0, CA7_AON_EB0_INTC, 0);
        g_ca7_sleep.last_rc = -6;
        return 0;
    }

    ca7_eic1_state_t eic_st;
    int eic_rc = ca7_eic1_arm(&eic_st, now_ms);
    if (eic_rc) {
        if (gate_added) (void)ca7_set_bit(CA7_AON_APB_BASE, CA7_AON_EB0, CA7_AON_EB0_INTC, 0);
        g_ca7_sleep.last_rc = eic_rc;
        return 0;
    }

    /* Arm SC2720 RTC 1-second tick so PD_CA7_TOP always wakes automatically
     * within <=1.0 s (for lid-open / charger / timers) AND instantly on EIC1. */
    (void)CA7_ADI_WRITE(CA7_PMIC_INT_EN, eic_st.old_pmic_ie | CA7_PMIC_INT_EIC | CA7_PMIC_INT_RTC);
    (void)CA7_ADI_WRITE(CA7_RTC_INT_CLR, CA7_RTC_SEC_BIT);
    (void)CA7_ADI_WRITE(CA7_RTC_INT_EN, ((uint32_t)old_rtc_ie & ~CA7_RTC_SEC_BIT) | CA7_RTC_SEC_BIT);
    if (now_ms) {
        uint32_t tc = now_ms();
        while ((uint32_t)(now_ms() - tc) < 25u &&
               (CA7_REG(CA7_AON_INTC_BASE, CA7_INTC_RAW) & CA7_INTC_PMIC_IRQ)) {
            (void)CA7_ADI_WRITE(CA7_RTC_INT_CLR, CA7_RTC_SEC_BIT);
        }
    }

    if (CA7_REG(CA7_AON_INTC_BASE, CA7_INTC_RAW) & CA7_INTC_PMIC_IRQ) {
        (void)CA7_ADI_WRITE(CA7_RTC_INT_EN, (uint32_t)old_rtc_ie);
        (void)CA7_ADI_WRITE(CA7_RTC_INT_CLR, CA7_RTC_SEC_BIT);
        ca7_eic1_restore(&eic_st);
        if (gate_added) (void)ca7_set_bit(CA7_AON_APB_BASE, CA7_AON_EB0, CA7_AON_EB0_INTC, 0);
        g_ca7_sleep.last_rc = 7;
        return 0;
    }

    int irq_added = !(CA7_REG(CA7_AON_INTC_BASE, CA7_INTC_ENABLE) & CA7_INTC_PMIC_IRQ);
    if (irq_added) CA7_REG(CA7_AON_INTC_BASE, CA7_INTC_ENABLE) = CA7_INTC_PMIC_IRQ;
    if (!(CA7_REG(CA7_AON_INTC_BASE, CA7_INTC_ENABLE) & CA7_INTC_PMIC_IRQ)) {
        (void)CA7_ADI_WRITE(CA7_RTC_INT_EN, (uint32_t)old_rtc_ie);
        (void)CA7_ADI_WRITE(CA7_RTC_INT_CLR, CA7_RTC_SEC_BIT);
        ca7_eic1_restore(&eic_st);
        if (gate_added) (void)ca7_set_bit(CA7_AON_APB_BASE, CA7_AON_EB0, CA7_AON_EB0_INTC, 0);
        g_ca7_sleep.last_rc = -2;
        return 0;
    }

    /* Also enable GIC-400 SPI 38 (IRQ 70 = PMIC) so a WFI-only fallthrough wakes too. */
    uint32_t old_igrp2 = CA7_REG(CA7_GICD_BASE, CA7_GICD_IGROUP2_OFF);
    uint32_t old_icfg4 = CA7_REG(CA7_GICD_BASE, CA7_GICD_ICFGR4_OFF);
    uint32_t old_iprio = CA7_REG(CA7_GICD_BASE, CA7_GICD_IPRIO70_OFF);
    uint32_t old_itarg = CA7_REG(CA7_GICD_BASE, CA7_GICD_ITARG70_OFF);
    uint32_t old_gdctl = CA7_REG(CA7_GICD_BASE, CA7_GICD_CTLR_OFF);
    uint32_t old_gcctl = CA7_REG(CA7_GICC_BASE, CA7_GICC_CTLR_OFF);
    uint32_t old_pmr   = CA7_REG(CA7_GICC_BASE, CA7_GICC_PMR_OFF);
    uint32_t old_bpr   = CA7_REG(CA7_GICC_BASE, CA7_GICC_BPR_OFF);
    int gic_added = !(CA7_REG(CA7_GICD_BASE, CA7_GICD_ISEN2_OFF) & CA7_GIC_IRQ70_BIT);

    CA7_REG(CA7_GICD_BASE, CA7_GICD_IGROUP2_OFF) = old_igrp2 & ~CA7_GIC_IRQ70_BIT;
    CA7_REG(CA7_GICD_BASE, CA7_GICD_ICFGR4_OFF)  = old_icfg4 & ~(3u << 12);
    CA7_REG(CA7_GICD_BASE, CA7_GICD_IPRIO70_OFF) = (old_iprio & ~(0xffu << 16)) | (0x80u << 16);
    CA7_REG(CA7_GICD_BASE, CA7_GICD_ITARG70_OFF) = (old_itarg & ~(0xffu << 16)) | (0x01u << 16);
    CA7_REG(CA7_GICD_BASE, CA7_GICD_ICPEN2_OFF)  = CA7_GIC_IRQ70_BIT;
    CA7_REG(CA7_GICD_BASE, CA7_GICD_ISEN2_OFF)   = CA7_GIC_IRQ70_BIT;
    CA7_REG(CA7_GICC_BASE, CA7_GICC_BPR_OFF)     = 0u;
    CA7_REG(CA7_GICC_BASE, CA7_GICC_PMR_OFF)     = 0xffu;
    CA7_REG(CA7_GICC_BASE, CA7_GICC_CTLR_OFF)    = (old_gcctl & ~(1u << 3)) | 3u;
    CA7_REG(CA7_GICD_BASE, CA7_GICD_CTLR_OFF)    = old_gdctl | 3u;
    __asm__ volatile("dsb sy\n\tisb" ::: "memory");

    if (!(CA7_REG(CA7_GICD_BASE, CA7_GICD_ISEN2_OFF) & CA7_GIC_IRQ70_BIT)) {
        CA7_REG(CA7_GICD_BASE, CA7_GICD_IGROUP2_OFF) = old_igrp2;
        CA7_REG(CA7_GICD_BASE, CA7_GICD_ICFGR4_OFF)  = old_icfg4;
        CA7_REG(CA7_GICD_BASE, CA7_GICD_IPRIO70_OFF) = old_iprio;
        CA7_REG(CA7_GICD_BASE, CA7_GICD_ITARG70_OFF) = old_itarg;
        CA7_REG(CA7_GICC_BASE, CA7_GICC_BPR_OFF)     = old_bpr;
        CA7_REG(CA7_GICC_BASE, CA7_GICC_PMR_OFF)     = old_pmr;
        CA7_REG(CA7_GICC_BASE, CA7_GICC_CTLR_OFF)    = old_gcctl;
        CA7_REG(CA7_GICD_BASE, CA7_GICD_CTLR_OFF)    = old_gdctl;
        if (irq_added) CA7_REG(CA7_AON_INTC_BASE, CA7_INTC_DISABLE) = CA7_INTC_PMIC_IRQ;
        (void)CA7_ADI_WRITE(CA7_RTC_INT_EN, (uint32_t)old_rtc_ie);
        (void)CA7_ADI_WRITE(CA7_RTC_INT_CLR, CA7_RTC_SEC_BIT);
        ca7_eic1_restore(&eic_st);
        if (gate_added) (void)ca7_set_bit(CA7_AON_APB_BASE, CA7_AON_EB0, CA7_AON_EB0_INTC, 0);
        g_ca7_sleep.last_rc = -7;
        return 0;
    }

    uint32_t saved_sram[18];
    for (unsigned i = 0; i < 18u; i++) saved_sram[i] = CA7_RESUME_SRAM[i];
    for (unsigned i = 0; i < 16u; i++) CA7_RESUME_SRAM[i] = k_ca7_trampoline[i];
    CA7_RESUME_SRAM[16] = (uint32_t)(uintptr_t)classic_ca7_resume_entry;
    CA7_RESUME_SRAM[17] = (uint32_t)(uintptr_t)&g_ca7_ctx;
    __asm__ volatile("dsb sy\n\tisb" ::: "memory");

    int sram_ok = 1;
    for (unsigned i = 0; i < 16u; i++)
        if (CA7_RESUME_SRAM[i] != k_ca7_trampoline[i]) sram_ok = 0;
    if (CA7_RESUME_SRAM[16] != (uint32_t)(uintptr_t)classic_ca7_resume_entry ||
        CA7_RESUME_SRAM[17] != (uint32_t)(uintptr_t)&g_ca7_ctx) sram_ok = 0;

    int woke = 0;
    if (!sram_ok) {
        g_ca7_sleep.last_rc = -3;
    } else if (!ca7_set_bit(CA7_PMU_BASE, CA7_PMU_PD_PUB_CFG, CA7_PMU_AUTO_SD_EN, 0) &&
               !ca7_set_bit(CA7_AON_APB_BASE, CA7_AON_CA7_CFG0, CA7_AON_VINITHI_C0, 0) &&
               !ca7_set_bit(CA7_PMU_BASE, CA7_PMU_GIC_RST_EN, 1u, 1) &&
               !ca7_set_bit(CA7_PMU_BASE, CA7_PMU_PD_CA7_CFG, CA7_PMU_PD_SEL, 0)) {
        woke = classic_ca7_suspend_do(
            &g_ca7_ctx,
            (volatile uint32_t *)(CA7_PMU_BASE + CA7_PMU_TOP_DSLP_ENA + CA7_SYSCON_SET),
            (volatile uint32_t *)(CA7_AON_INTC_BASE + CA7_INTC_RAW),
            CA7_INTC_PMIC_IRQ);
        if (woke) {
            g_ca7_sleep.count++;
            g_ca7_sleep.last_rc = 0;
        } else {
            g_ca7_sleep.last_rc = -5;
        }
    } else {
        g_ca7_sleep.last_rc = -4;
    }

    (void)ca7_set_bit(CA7_PMU_BASE, CA7_PMU_TOP_DSLP_ENA, CA7_PMU_DSLP_BIT, 0);
    (void)ca7_set_bit(CA7_PMU_BASE, CA7_PMU_PD_CA7_CFG, CA7_PMU_PD_SEL, ap_ctrl_ca7);
    (void)ca7_set_bit(CA7_PMU_BASE, CA7_PMU_GIC_RST_EN, 1u, gic_rst);
    (void)ca7_set_bit(CA7_AON_APB_BASE, CA7_AON_CA7_CFG0, CA7_AON_VINITHI_C0, high_vec);
    (void)ca7_set_bit(CA7_PMU_BASE, CA7_PMU_PD_PUB_CFG, CA7_PMU_AUTO_SD_EN, pub_auto);
    for (unsigned i = 0; i < 18u; i++) CA7_RESUME_SRAM[i] = saved_sram[i];
    (void)CA7_ADI_WRITE(CA7_RTC_INT_EN, (uint32_t)old_rtc_ie);
    (void)CA7_ADI_WRITE(CA7_RTC_INT_CLR, CA7_RTC_SEC_BIT);
    if (gic_added) CA7_REG(CA7_GICD_BASE, CA7_GICD_ICEN2_OFF) = CA7_GIC_IRQ70_BIT;
    CA7_REG(CA7_GICD_BASE, CA7_GICD_ICPEN2_OFF)  = CA7_GIC_IRQ70_BIT;
    CA7_REG(CA7_GICD_BASE, CA7_GICD_IGROUP2_OFF) = old_igrp2;
    CA7_REG(CA7_GICD_BASE, CA7_GICD_ICFGR4_OFF)  = old_icfg4;
    CA7_REG(CA7_GICD_BASE, CA7_GICD_IPRIO70_OFF) = old_iprio;
    CA7_REG(CA7_GICD_BASE, CA7_GICD_ITARG70_OFF) = old_itarg;
    CA7_REG(CA7_GICC_BASE, CA7_GICC_BPR_OFF)     = old_bpr;
    CA7_REG(CA7_GICC_BASE, CA7_GICC_PMR_OFF)     = old_pmr;
    CA7_REG(CA7_GICC_BASE, CA7_GICC_CTLR_OFF)    = old_gcctl;
    CA7_REG(CA7_GICD_BASE, CA7_GICD_CTLR_OFF)    = old_gdctl;
    if (irq_added) CA7_REG(CA7_AON_INTC_BASE, CA7_INTC_DISABLE) = CA7_INTC_PMIC_IRQ;
    ca7_eic1_restore(&eic_st);
    if (!(eic_st.old_pmic_ie & CA7_PMIC_INT_RTC))
        (void)CA7_ADI_WRITE(CA7_PMIC_INT_EN, (uint32_t)CA7_ADI_READ(CA7_PMIC_INT_EN) & ~CA7_PMIC_INT_RTC);
    if (gate_added) (void)ca7_set_bit(CA7_AON_APB_BASE, CA7_AON_EB0, CA7_AON_EB0_INTC, 0);
    __asm__ volatile("dsb sy\n\tisb" ::: "memory");
    return woke;
}
#endif

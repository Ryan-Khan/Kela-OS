<!-- rk-archival-hero -->
<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="assets/readme/banner-dark.png" />
    <source media="(prefers-color-scheme: light)" srcset="assets/readme/banner-light.png" />
    <img alt="Kela-OS — RAM-Resident Dual-Display OS for Nokia 2660 Flip" src="assets/readme/banner-light.png" width="100%" />
  </picture>
</p>
<p align="center">
  <img src="https://img.shields.io/badge/Lang-Embedded%20C-254032.svg?style=flat-square" alt="Embedded C" /> <img src="https://img.shields.io/badge/Target-TA--1480%20%2F%20UMS9117-9b4b22.svg?style=flat-square" alt="Nokia 2660 Flip" /> <img src="https://img.shields.io/badge/Boot-Factory%20FW%20Safe-1b2d24.svg?style=flat-square" alt="RAM-Resident" />
</p>
<p align="center">
  <a href="https://ryan-khan.github.io/"><strong>Portfolio &amp; Live Trials</strong></a> &middot; <a href="https://github.com/Ryan-Khan"><strong>@Ryan-Khan</strong></a> &middot; <a href="https://github.com/Ryan-Khan/Kela-OS/tree/main/src/ta1480"><strong>Hardware Modules ↗</strong></a>
</p>
---

# Kela OS for Nokia 2660 Flip (TA-1480)

A custom RAM-resident keypad and dual-display interface (**Tigger ka fone**) built for the Nokia 2660 Flip (`TA-1480`, Unisoc T107 / `UMS9117`, `SC2720` PMIC). It runs purely from RAM and leaves the factory firmware untouched.

This repository includes the full UI and TA-1480 hardware source modules (`src/ta1480/`), a desktop preview, tests, and rendered galleries. The USB loader, firmware/calibration dumps, private audio files, and device backups are intentionally excluded.

![Kela OS interface gallery](images/Kela.png)

## Highlights

- **Sharp Win95 × macOS UI** across Lock, Home, Phone, Messages, Clock (`Time` / `Stopwatch` / `Focus` / `Timer`), Calculator, Settings, Hardware Info, Start menu with the **Kela OS banana**, and dual themes (Classic teal + Night/Green).
- **5-second soft Restart (`Start → Restart (5s)`):** stops audio/ringer/torch/vibe, shows a bobbing **Kela OS banana** countdown on both inner (`240×320`) and cover (`128×160`) displays (`Back`/`LSoft`/`#` cancels), then softly restarts into the full boot animation from `t=0` while preserving clock, battery, theme, and high scores (keeps RAM-resident Kela OS loaded rather than power-cycling to stock S30+).
- **Dual-display support** (`240×320` inner `GC9307` + `128×160` outer `GC9104`) with a smooth outer-cover boot animation (`[banana] KELA OS`), zero-flash flip switching (`SLPOUT` wait + current-before-enable backlight + SPI drain), and hardcoded `GPIO 45` lid polarity.
- **Games95:** Pocket Snake, Tic Tac Toe, and 2048.
- **Media & Alert (`src/media*.h`, `src/ta1480/`):**
  - MicroSD FAT16/FAT32 Music & Photos (`CMD25` fast camera saves, instant BMP decode, background playback, `#` shuffle, hold-L/R seek).
  - Built-in speaker PA driver (`GPIO 114` mode-2 pulse) with `~600 Hz` HPF + stereo-linked AGC loudness maximizer (`target=6000`, max `4.0×`) + soft-knee ceiling (`6000`) to prevent Class-D battery brownouts, plus full-scale wired AUX (`1.0×`) and Bluetooth A2DP source support (`1.0×`).
  - Custom **LEGO Spider-Man alert (`RF_APP_RINGER`)** with 7 s side-key trigger, lid open/close stop rules, and `ry@n <3` cover card (falls back to built-in chime when no custom `RINGTONE.MP3` is provided).
- **Power & Battery:**
  - Verified **`PD_CA7_TOP` deep sleep** (`src/ta1480/ca7_sleep.h`) with **VFPv4 `FPEXC`/`FPSCR`/`d8–d15` save/restore** so MP3 playback (661 VFPv4 ops in `minimp3`) survives sleep/wake cleanly, plus dual `SC2720 RTC` (`1 s`) + instant `EIC1` Power-button wake.
  - ARMv7 `WFI` idle (`src/ta1480/power_dfs.h`) with post-wake `GIC IRQ 60` re-verification, `GC9104`/`GC9307` `SLPIN` + `LCDC`/`SPI` gating, unused peripheral/`LDO_USB33` shutdown, and `SDIO` LDO sleep with clock-gate guard and retry-safe wake.
  - **Monotone-down 4-bar battery meter** with wide hysteresis dead-bands and 3-window (~30 s) drop debounce, plus a 3.5 s Win95 × macOS **Charging popup** on both displays.

## Apps & Charging Popup

![Kela OS apps gallery](images/Kela-Apps.png)

## Outer Cover Display

![Cover screen gallery](images/Kela-Covers.png)

## Soft Restart & Kela OS Banana

![Restart countdown and Start menu](images/Kela-Restart.png)

## Outer Cover Boot Animation

![Cover boot animation strip](images/Kela-Cover-Boot.png)

## Try the Desktop Preview

On Linux, install GCC, Python 3, Tk, and Pillow. From the repository root run:

```sh
python3 preview.py
```

| Key | Action |
|---|---|
| Arrows | Move |
| Enter | Select |
| F1 | Menu / Delete |
| Escape | Back |
| F2 | Phone |
| `*` | Switch theme |

To regenerate all five galleries (`Preview.png`, `Apps.png`, `Cover.png`, `CoverBoot.png`, `Restart.png`) and run the navigation and restart checks:

```sh
python3 test.py
```

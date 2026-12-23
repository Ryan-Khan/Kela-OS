from preview import *

# 1. Main inner UI gallery (Classic Win95xmacOS + Night/Green themes)
out = Image.new('RGB', (720, 640))
for mode in range(2):
    ui.boot(18, 42, 0, 22, 12, 2026, 2)
    ui.set_battery(3, 1, 0, 0, 0)
    if mode:
        ui.key(9)
    def save(i, t):
        out.paste(render(t)[0], (240 * i, 320 * mode))
    save(0, 0)
    ui.key(5); ui.key(4)
    save(1, 360)
    for k in '5550123':
        ui.key(11 + int(k))
    assert ui.number() == b'5550123'
    save(2, 750)
    ui.key(6); assert ui.number() == b'555012'
    for k in range(15):
        ui.key(11)
    assert len(ui.number()) == 16
    ui.key(7)
    for i in range(10):
        ui.key(11 + i); assert ui.number() == str(i).encode(); ui.key(7)
out.save('Preview.png')

# 2. Navigation sanity checks across both palettes & Home grid shortcuts
for mode in range(2):
    ui.boot(18, 42, 0, 22, 12, 2026, 2)
    if mode:
        ui.key(9)
    ui.key(5)
    assert ui.current() == -1
    # Verify all 12 home shortcuts open an app and return with Back
    for i in range(12):
        assert ui.current() == -1 - i
        ui.key(5)
        app = ui.current()
        assert app >= 0, f"slot {i} did not open app"
        render(500 * i + 200)
        ui.key(7)
        if ui.current() == app:
            ui.key(7)
        assert ui.current() == -1 - i, f"slot {i} back failed: got {ui.current()}"
        ui.key(4)
        render(500 * i + 400)
print("Both palettes, 12 Home shortcuts, Back, and dialer entry passed")

# 3. Outer cover display gallery (4 panels x 2x scale = 1024x320)
covers = Image.new('RGB', (128 * 4, 160))
# Classic Home
ui.boot(18, 42, 0, 22, 12, 2026, 2)
ui.set_battery(3, 1, 0, 0, 0)
covers.paste(render_cover(400), (0, 0))
# Night / Green Home with 4-bar charging popup
ui.boot(18, 42, 0, 22, 12, 2026, 2)
ui.set_theme(1)
ui.set_battery(3, 1, 1, 1, 4)
covers.paste(render_cover(450), (128, 0))
# Classic Home with Charging popup
ui.boot(18, 42, 0, 22, 12, 2026, 2)
ui.set_battery(4, 1, 1, 1, 2)
covers.paste(render_cover(450), (256, 0))
# Spidey Alert cover (ry@n <3)
ui.boot(18, 42, 0, 22, 12, 2026, 2)
ui.set_battery(3, 1, 1, 0, 4)
ui.set_ringer(1, 200)
covers.paste(render_cover(440), (384, 0))
covers.resize((128 * 4 * 2, 320), 0).save('Cover.png')

# 4. Outer cover boot animation strip (5 frames x 2x = 1280x320)
boot_strip = Image.new('RGB', (128 * 5, 160))
ui.boot(18, 42, 0, 22, 12, 2026, 2)
ui.set_battery(3, 1, 0, 0, 0)
ui.begin_boot_anim(0)
for idx, t in enumerate([350, 820, 1280, 1560, 1900]):
    boot_strip.paste(render_cover(t), (128 * idx, 0))
boot_strip.resize((128 * 5 * 2, 320), 0).save('CoverBoot.png')

# 5. Inner Apps gallery (4x2 grid = 960x640)
apps = Image.new('RGB', (960, 640))
# Row 0: Clock, Calculator, Hardware Info (PD_CA7_TOP telemetry), Lock + Charging popup
ui.boot(18, 42, 0, 22, 12, 2026, 2)
ui.set_battery(3, 1, 0, 0, 0)
ui.set_clock_mode(0)
apps.paste(render(500)[0], (0, 0))
ui.set_app(4)  # RF_APP_CALC
ui.key(11 + 7); ui.key(11 + 2)
apps.paste(render(600)[0], (240, 0))
ui.set_app(7)  # RF_APP_SYSINFO
ui.set_pwr_line(b"W1 C0 S1 U1 DS:R/17")
apps.paste(render(700)[0], (480, 0))
ui.boot(18, 42, 0, 22, 12, 2026, 2)
ui.set_battery(4, 1, 1, 1, 2)  # Charging popup (4/4 bars)
apps.paste(render(450)[0], (720, 0))
# Row 1: Games Hub, Pocket Snake, 2048, Ringer (Spidey alert)
ui.boot(18, 42, 0, 22, 12, 2026, 2)
ui.set_battery(3, 1, 0, 0, 0)
ui.set_app(2)  # RF_APP_GAMES
apps.paste(render(400)[0], (0, 320))
ui.set_app(8)  # RF_APP_SNAKE
apps.paste(render(400)[0], (240, 320))
ui.set_app(10)  # RF_APP_2048
apps.paste(render(400)[0], (480, 320))
ui.boot(18, 42, 0, 22, 12, 2026, 2)
ui.set_battery(3, 1, 1, 0, 4)
ui.set_app(20)  # RF_APP_RINGER
ui.set_ringer(1, 200)
apps.paste(render(440)[0], (720, 320))
apps.save('Apps.png')

# 6. Start menu, 5-second soft Restart & Kela OS banana gallery (4 panels = 976x320)
restart_img = Image.new('RGB', (240 * 3 + 256, 320), (10, 14, 24))
ui.boot(18, 42, 0, 22, 12, 2026, 2)
ui.set_battery(3, 1, 0, 0, 0)
render(100)
ui.key(5)  # Lock -> Home
ui.key(6)  # Open Start menu
assert ui.start_open() == 1
for _ in range(6):
    ui.key(2)
assert ui.start_idx() == 6
restart_img.paste(render(400)[0], (0, 0))
# Trigger Restart -> cancel with Back
ui.key(5)
assert ui.is_restarting() == 1
ui.key(7)
assert ui.is_restarting() == 0
# Trigger Restart again and capture Classic 5s, Green 3s, Cover 3s, then verify 5s auto-boot
ui.begin_restart(1000)
restart_img.paste(render(1100)[0], (240, 0))
ui.set_theme(1)
restart_img.paste(render(3300)[0], (480, 0))
ui.set_theme(0)
restart_img.paste(render_cover(3300).resize((256, 320), 0), (720, 0))
assert ui.is_restarting() == 1
render(6000)
assert ui.is_restarting() == 0 and ui.is_booting() == 1
restart_img.save('Restart.png')

print('All galleries rendered: Preview.png, Cover.png, CoverBoot.png, Apps.png, Restart.png')

import ctypes as c, hashlib, pathlib, subprocess as sp, tempfile, time
from PIL import Image

base = pathlib.Path(__file__).resolve().parent
_SRCS = ('host.c', 'src/ryanos_flip_ui.c', 'src/services.c', 'deps/picojpeg/picojpeg.c')
_FLAGS = ('gcc', '-O2', '-shared', '-fPIC')

def _build_or_load_ui():
    h = hashlib.sha256()
    for fl in _FLAGS:
        h.update(fl.encode() + b'\0')
    for pat in (*_SRCS, 'src/*.h', 'deps/picojpeg/*.h'):
        for f in sorted(base.glob(pat)):
            h.update(str(f.relative_to(base)).encode() + b'\0')
            h.update(f.read_bytes() + b'\0')
    cache_dir = pathlib.Path(tempfile.gettempdir()) / 'kela-os-ui-cache'
    cache_dir.mkdir(exist_ok=True)
    lib = cache_dir / f'ui-{h.hexdigest()[:16]}.so'
    if not lib.exists():
        with tempfile.NamedTemporaryFile(dir=cache_dir, suffix='.so', delete=False) as tf:
            tmp_lib = pathlib.Path(tf.name)
        try:
            sp.run([*_FLAGS, *_SRCS, '-o', str(tmp_lib)], cwd=base, check=True)
            tmp_lib.replace(lib)
        except Exception:
            tmp_lib.unlink(missing_ok=True)
            raise
    return c.CDLL(str(lib))

ui = _build_or_load_ui()

ui.number.restype = c.c_char_p
buf = c.create_string_buffer(240 * 320 * 3)
cbuf = c.create_string_buffer(128 * 160 * 3)

def render(ms):
    done = ui.frame(ms, buf)
    return Image.frombytes('RGB', (240, 320), buf.raw), done

def render_cover(ms):
    ui.coverframe(ms, cbuf)
    return Image.frombytes('RGB', (128, 160), cbuf.raw)

if __name__ == '__main__':
    import tkinter as tk
    t = time.localtime()
    ui.boot(t.tm_hour, t.tm_min, t.tm_sec, t.tm_mday, t.tm_mon, t.tm_year, (t.tm_wday + 1) % 7)
    root = tk.Tk()
    root.title('Tigger ka fone — Kela OS')
    screen = tk.Label(root)
    screen.pack()
    keys = dict(Up=1, Down=2, Left=3, Right=4, Return=5, F1=6, Escape=7, F2=8, asterisk=9, numbersign=10)
    keys.update({str(i): 11 + i for i in range(10)})
    root.bind('<Key>', lambda e: ui.key(keys[e.keysym]) if e.keysym in keys else None)
    tk.Label(root, text='Enter  OK    F1  Menu    Esc  Back    F2  Phone    *  Theme').pack()
    start = time.monotonic()
    def update():
        im, done = render(int((time.monotonic() - start) * 1000))
        if done:
            return root.destroy()
        screen.im = tk.PhotoImage(data=b"P6 240 320 255\n" + im.tobytes(), format="PPM").zoom(2)
        screen.config(image=screen.im)
        root.after(16, update)
    update()
    root.mainloop()

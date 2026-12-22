# Kela OS for Nokia TA-1480

A keypad interface built for my Nokia flip phone. The experimental phone build runs from RAM and leaves the factory firmware in place. This repository includes the interface source, a desktop preview and tests. The USB loader and device backups are excluded.

![Kela OS interface gallery](images/Kela.png)

## Try the preview

On Linux, install GCC, Python 3, Tk and Pillow. From the project directory run

```sh
python3 preview.py
```

| Key | Action |
|---|---|
| Arrows | Move |
| Enter | Select |
| F1 | Menu |
| Escape | Back |
| F2 | Phone |

## Cover display

![Cover screen gallery](images/Kela-Covers.png)

Both galleries are rendered from the interface on the desktop. To regenerate them and check navigation, run `python3 test.py`. The generated files are `Preview.png` and `Cover.png`.

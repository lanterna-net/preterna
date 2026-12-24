"""Draws Preterna's pictures (the Farol logo) with Microsoft Edge and writes what the app embeds:
data/farol.rgba, data/llama.rgba and data/nucleo.rgba (raw RGBA: the lantern, its flame and the
flame's heart), and icon.jpg (menu icon).

Windows only. From the repo root:  python -I tools/assets.py
"""
import pathlib
import subprocess
import tempfile

from PIL import Image

EDGE = r"C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe"

LINES = """<circle cx="32" cy="7.5" r="4.5" fill="none" stroke="{0}" stroke-width="3"/>
<path d="M24 17 L40 17 L37 12 L27 12 Z" fill="{0}"/>
<rect x="17" y="17" width="30" height="33" rx="8" fill="{1}" stroke="{0}" stroke-width="3"/>
<rect x="19" y="50" width="26" height="6" rx="3" fill="{0}"/>"""
FLAME = """<path d="M32 24 C36.5 29.5 40 33 40 38.5 C40 43.2 36.4 46 32 46 C27.6 46 24 43.2 24 38.5 C24 34 27.5 30 32 24 Z" fill="{}"/>"""
CORE = """<path d="M32 33 C34.2 35.6 35.6 37.4 35.6 39.8 C35.6 42 34 43.4 32 43.4 C30 43.4 28.4 42 28.4 39.8 C28.4 37.6 29.9 35.6 32 33 Z" fill="{}"/>"""
LIT = LINES.format("#FFB547", "#1B2140") + FLAME.format("#FFB547") + CORE.format("#FFE7B0")
GLOW = ('<defs><radialGradient id="g"><stop offset="0" stop-color="#FFB547" stop-opacity="{}"/>'
        '<stop offset="1" stop-color="#FFB547" stop-opacity="0"/></radialGradient></defs>')

PICTURES = {  # name: (side in pixels, SVG viewBox, SVG body)
    # White, one by one: the app colours them and moves the flame.
    "farol": (320, "0 0 64 64", LINES.format("#FFF", "none")),
    "llama": (320, "0 0 64 64", FLAME.format("#FFF")),
    "nucleo": (320, "0 0 64 64", CORE.format("#FFF")),
    "icon": (256, "0 0 256 256",
             GLOW.format(0.35) + '<rect width="256" height="256" fill="#0E1222"/>'
             '<circle cx="128" cy="140" r="110" fill="url(#g)"/>'
             '<g transform="translate(38 45) scale(2.8)">' + LIT + "</g>"),
}


def render(side, view_box, body, tmp):
    page, shot = tmp / "p.html", tmp / "p.png"
    page.write_text('<!doctype html><body style="margin:0"><svg xmlns="http://www.w3.org/2000/svg"'
                    f' width="{side}" height="{side}" viewBox="{view_box}">{body}</svg>',
                    encoding="utf-8")
    subprocess.run([EDGE, "--headless", "--disable-gpu", "--hide-scrollbars", "--no-first-run",
                    f"--user-data-dir={tmp / 'edge'}", "--force-device-scale-factor=1",
                    "--default-background-color=00000000", "--window-size=400,400",
                    f"--screenshot={shot}", page.as_uri()],
                   check=True, capture_output=True, timeout=120)
    return Image.open(shot).convert("RGBA").crop((0, 0, side, side))


def main():
    repo = pathlib.Path(__file__).resolve().parent.parent
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as t:
        for name, (side, view_box, body) in PICTURES.items():
            img = render(side, view_box, body, pathlib.Path(t))
            if name == "icon":
                img.convert("RGB").save(repo / "icon.jpg", quality=95)
            else:
                (repo / "data" / f"{name}.rgba").write_bytes(img.tobytes())
            print(name, img.size)


main()

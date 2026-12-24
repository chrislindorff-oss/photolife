#!/usr/bin/env python3
# Renders the app icon (packaging/linux/photolife.svg) to the PNGs the app
# embeds (resources/icons/) and Linux installs, and to the Windows .ico.
# Run it after changing the SVG, and commit what it writes.
#
#   packaging/render-icons.py
#
# Uses librsvg (through GdkPixbuf), which draws the SVG's gradient properly;
# ImageMagick's own SVG renderer draws it black. The .ico is then packed
# from those PNGs with ImageMagick's convert.
import pathlib
import subprocess

import gi

gi.require_version('GdkPixbuf', '2.0')
from gi.repository import GdkPixbuf  # noqa: E402

ROOT = pathlib.Path(__file__).resolve().parent.parent
SVG = ROOT / 'packaging' / 'linux' / 'photolife.svg'
OUT = ROOT / 'resources' / 'icons'
SIZES = (16, 24, 32, 48, 64, 128, 256, 512)
ICO_SIZES = (256, 64, 48, 32, 16)

OUT.mkdir(parents=True, exist_ok=True)
for size in SIZES:
    pixbuf = GdkPixbuf.Pixbuf.new_from_file_at_size(str(SVG), size, size)
    pixbuf.savev(str(OUT / f'photolife-{size}.png'), 'png', [], [])
    print(f'wrote resources/icons/photolife-{size}.png')

ico = ROOT / 'packaging' / 'windows' / 'photolife.ico'
subprocess.run(['convert', *[str(OUT / f'photolife-{s}.png') for s in ICO_SIZES], str(ico)], check=True)
print('wrote packaging/windows/photolife.ico')

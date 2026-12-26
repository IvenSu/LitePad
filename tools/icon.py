# Copyright (C) 2026 IvenSu
# SPDX-License-Identifier: GPL-3.0-only
"""Generate the native, multi-resolution LitePad application resource."""
from pathlib import Path
from PIL import Image, ImageDraw
import io, struct
def render(n):
    """Flat notebook glyph, drawn from solid vector primitives at each target size."""
    samples = 8
    size = n * samples
    page = Image.new("RGBA", (size, size))
    draw = ImageDraw.Draw(page)
    blue, paper, clear = "#087ADB", "#FFFFFF", (0, 0, 0, 0)

    def rect(x, y, right, bottom, radius, fill):
        # Coordinates use a 64-unit grid. Pixel-align the horizontal writing strokes.
        scale = size / 64
        bounds = (round(x * scale), round(y * scale),
                  round(right * scale) - 1, round(bottom * scale) - 1)
        draw.rounded_rectangle(bounds, round(radius * scale), fill=fill)

    rect(6, 3, 58, 61, 8, blue)
    # Three negative-space binding slots, visible even at taskbar size.
    half = 2.5 if n <= 20 else 2
    for x in (18, 32, 46):
        rect(x - half, -3, x + half, 11, half, clear)
    thickness = max(1, round(n * 4 / 64))
    for top, end in ((20, 48), (31, 48), (42, 36)):
        y = round(top * n / 64) * 64 / n
        h = thickness * 64 / n
        rect(16, y, end, y + h, h / 2, paper)
    return page.resize((n, n), Image.Resampling.BOX)

sizes=(16,20,24,28,32,36,40,44,48,56,64,128,256)
data=bytearray()
header=bytearray(struct.pack("<HHH",0,1,len(sizes)))
for size in sizes:
    icon=render(size)
    if size<=64:
        # Native DIBs keep the shell's PNG decoder off the small-icon startup path.
        pixels=icon.transpose(Image.Transpose.FLIP_TOP_BOTTOM).tobytes("raw","BGRA")
        raw=struct.pack("<IiiHHIIiiII",40,size,size*2,1,32,0,len(pixels),0,0,0,0)
        raw+=pixels+bytes(((size+31)//32)*4*size)
    else:
        buf=io.BytesIO()
        icon.save(buf,"PNG",optimize=True)
        raw=buf.getvalue()
    header.extend(struct.pack("<BBBBHHII",size%256,size%256,0,0,1,32,len(raw),6+16*len(sizes)+len(data)))
    data.extend(raw)

(Path(__file__).resolve().parents[1]/"res"/"LitePad.ico").write_bytes(header+data)

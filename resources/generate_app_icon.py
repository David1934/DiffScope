# DiffScope 应用图标生成脚本（本机无 Qt/SVG 光栅化工具链时使用）。
# 按 resources/icons/app.svg 的设计用 Pillow 程序化绘制，
# 输出包含 16/24/32/48/64/128/256 多尺寸的 resources/icons/app.ico。
# 用法：python resources/generate_app_icon.py
# SPDX-License-Identifier: GPL-2.0-or-later

import os

from PIL import Image, ImageDraw

# 与 app.svg 完全一致的 256x256 设计坐标。
BLUE = (0x2A, 0x76, 0xD2, 255)
BLUE_DARK = (0x0B, 0x5C, 0xAB)
BLUE_LIGHT = (0x2A, 0x76, 0xD2)
ORANGE = (0xFF, 0xB7, 0x4D, 255)
WHITE_PANEL = (255, 255, 255, int(0.92 * 255))
WHITE = (255, 255, 255, 255)

BLUE_BARS = [
    (54, 76, 54, 8),
    (54, 94, 42, 8),
    (54, 112, 54, 8),
    (54, 148, 38, 8),
    (148, 76, 54, 8),
    (148, 112, 54, 8),
    (148, 130, 44, 8),
    (148, 148, 54, 8),
]
ORANGE_BARS = [
    (54, 130, 54, 8),
    (148, 94, 42, 8),
]
PANELS = [
    (42, 58, 78, 140),
    (136, 58, 78, 140),
]
SIZES = (16, 24, 32, 48, 64, 128, 256)
SUPER_SAMPLE = 4


def diagonal_gradient(size):
    """生成从左上 BLUE_LIGHT 到右下 BLUE_DARK 的对角渐变。"""
    grad = Image.new("RGB", (256, 256))
    draw = ImageDraw.Draw(grad)
    for y in range(256):
        for x in range(256):
            t = (x + y) / (2 * 255)
            draw.point(
                (x, y),
                tuple(
                    int(BLUE_LIGHT[i] + (BLUE_DARK[i] - BLUE_LIGHT[i]) * t)
                    for i in range(3)
                ),
            )
    return grad.resize((size, size), Image.BICUBIC)


def render(size):
    canvas = size * SUPER_SAMPLE
    scale = canvas / 256.0

    def sc(value):
        return int(round(value * scale))

    def box(x, y, w, h):
        return [sc(x), sc(y), sc(x + w), sc(y + h)]

    # 蓝色圆角底：先做渐变再按圆角蒙版裁剪。
    img = Image.new("RGBA", (canvas, canvas), (0, 0, 0, 0))
    mask = Image.new("L", (canvas, canvas), 0)
    ImageDraw.Draw(mask).rounded_rectangle(
        box(8, 8, 240, 240), radius=sc(40), fill=255
    )
    img.paste(diagonal_gradient(canvas), (0, 0), mask)

    # 两个白色半透明面板。
    overlay = Image.new("RGBA", (canvas, canvas), (0, 0, 0, 0))
    panel_draw = ImageDraw.Draw(overlay)
    for x, y, w, h in PANELS:
        panel_draw.rounded_rectangle(box(x, y, w, h), radius=sc(8),
                                     fill=WHITE_PANEL)
    img = Image.alpha_composite(img, overlay)

    draw = ImageDraw.Draw(img)
    for x, y, w, h in BLUE_BARS:
        draw.rounded_rectangle(box(x, y, w, h), radius=sc(4), fill=BLUE)
    for x, y, w, h in ORANGE_BARS:
        draw.rounded_rectangle(box(x, y, w, h), radius=sc(4), fill=ORANGE)

    # 面板中间的白色短横线（圆头线帽）。
    width = max(1, sc(8))
    draw.line([sc(120), sc(128), sc(136), sc(128)], fill=WHITE, width=width)
    radius = width / 2.0
    for cx in (sc(120), sc(136)):
        cy = sc(128)
        draw.ellipse([cx - radius, cy - radius, cx + radius, cy + radius],
                     fill=WHITE)

    return img.resize((size, size), Image.LANCZOS)


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    ico_path = os.path.join(here, "icons", "app.ico")
    images = {size: render(size) for size in SIZES}
    base = images[SIZES[-1]]
    base.save(
        ico_path,
        format="ICO",
        sizes=[(size, size) for size in SIZES],
        append_images=[images[size] for size in SIZES[:-1]],
    )
    print("wrote", ico_path)


if __name__ == "__main__":
    main()

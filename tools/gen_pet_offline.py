#!/usr/bin/env python3
import os
from PIL import Image, ImageDraw

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SIZE = 64
BG = (255, 245, 250)


def rgb565(r, g, b):
    return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)


def draw_cat(bright=1.0):
    img = Image.new("RGBA", (SIZE, SIZE), (*BG, 255))
    d = ImageDraw.Draw(img)
    cx, cy = SIZE // 2, SIZE // 2 + 2

    def c(r, g, b, a=255):
        return (
            min(255, int(r * bright + 4)),
            min(255, int(g * bright + 4)),
            min(255, int(b * bright + 4)),
            a,
        )

    body, ear, eye = c(255, 182, 210), c(255, 150, 195), c(60, 40, 55)
    cheek = c(255, 120, 150, 120)
    d.ellipse((cx - 20, cy - 13, cx + 20, cy + 22), fill=body)
    d.polygon([(cx - 16, cy - 10), (cx - 10, cy - 24), (cx - 3, cy - 12)], fill=ear)
    d.polygon([(cx + 3, cy - 12), (cx + 10, cy - 24), (cx + 16, cy - 10)], fill=ear)
    d.ellipse((cx - 12, cy - 2, cx - 5, cy + 7), fill=(255, 255, 255, 255))
    d.ellipse((cx + 5, cy - 2, cx + 12, cy + 7), fill=(255, 255, 255, 255))
    d.ellipse((cx - 10, cy + 1, cx - 6, cy + 5), fill=eye)
    d.ellipse((cx + 6, cy + 1, cx + 10, cy + 5), fill=eye)
    d.ellipse((cx - 15, cy + 7, cx - 9, cy + 11), fill=cheek)
    d.ellipse((cx + 9, cy + 7, cx + 15, cy + 11), fill=cheek)
    d.arc((cx - 5, cy + 8, cx + 5, cy + 15), 200, 340, fill=eye, width=1)
    return img.convert("RGB")


def write_c(out_path, symbol, attr, rgb):
    w, h = rgb.size
    px = []
    for y in range(h):
        for x in range(w):
            r, g, b = rgb.getpixel((x, y))
            v = rgb565(r, g, b)
            px.extend((v & 0xFF, v >> 8))
    with open(out_path, "w", encoding="utf-8") as f:
        f.write('#include "lvgl.h"\n\n')
        f.write("#ifndef LV_ATTRIBUTE_MEM_ALIGN\n#define LV_ATTRIBUTE_MEM_ALIGN\n#endif\n")
        f.write(f"#ifndef LV_ATTRIBUTE_IMAGE_{attr}\n#define LV_ATTRIBUTE_IMAGE_{attr}\n#endif\n\n")
        f.write(f"const LV_ATTRIBUTE_MEM_ALIGN LV_ATTRIBUTE_LARGE_CONST "
                f"LV_ATTRIBUTE_IMAGE_{attr} uint8_t {symbol}_map[] = {{\n")
        for i in range(0, len(px), 16):
            f.write("  " + ", ".join(f"0x{b:02x}" for b in px[i:i + 16]) + ",\n")
        f.write("};\n\n")
        f.write(f"const lv_image_dsc_t {symbol} = {{\n")
        f.write("  .header.cf = LV_COLOR_FORMAT_RGB565,\n")
        f.write("  .header.magic = LV_IMAGE_HEADER_MAGIC,\n")
        f.write(f"  .header.w = {w},\n")
        f.write(f"  .header.h = {h},\n")
        f.write(f"  .data_size = {w * h * 2},\n")
        f.write(f"  .data = {symbol}_map,\n")
        f.write("};\n")


if __name__ == "__main__":
    write_c(os.path.join(ROOT, "pet_momo.c"), "pet_momo", "PET_MOMO", draw_cat(1.0))
    write_c(os.path.join(ROOT, "pet_momo_happy.c"), "pet_momo_happy", "PET_MOMO_HAPPY", draw_cat(1.12))
    print("done")

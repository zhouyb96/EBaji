#!/usr/bin/env python3
"""Download cute pet image and emit LVGL RGB565 C arrays for this BSP."""
import os
import sys
import urllib.request

try:
    from PIL import Image
except ImportError:
    import subprocess
    subprocess.check_call([sys.executable, "-m", "pip", "install", "Pillow", "-q"])
    from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
# Cute catched PNG thumbnails (Wikimedia Commons, CC0 / public domain)
URLS = [
    "https://upload.wikimedia.org/wikipedia/commons/thumb/f/fb/Pixel_art_portrait_of_a_cat.png/240px-Pixel_art_portrait_of_a_cat.png",
    "https://upload.wikimedia.org/wikipedia/commons/thumb/4/4d/Cat_November_2010-1a.jpg/330px-Cat_November_2010-1a.jpg",
]
SIZE = 260
BG = (255, 245, 250)
USER_AGENT = "Mozilla/5.0 (compatible; LVGLPetAsset/1.0)"


def rgb565(r, g, b):
    return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)


def compose_square(img):
    img = img.convert("RGBA")
    img.thumbnail((SIZE, SIZE), Image.Resampling.LANCZOS)
    canvas = Image.new("RGBA", (SIZE, SIZE), (*BG, 255))
    x = (SIZE - img.width) // 2
    y = (SIZE - img.height) // 2
    if img.mode == "RGBA":
        canvas.paste(img, (x, y), img)
    else:
        canvas.paste(img, (x, y))
    return canvas.convert("RGB")


def write_c_array(out_path, symbol, attr, rgb):
    w, h = rgb.size
    pixels = []
    for y in range(h):
        for x in range(w):
            r, g, b = rgb.getpixel((x, y))
            v = rgb565(r, g, b)
            pixels.append(v & 0xFF)
            pixels.append(v >> 8)

    with open(out_path, "w", encoding="utf-8") as f:
        f.write('#include "lvgl.h"\n\n')
        f.write("#ifndef LV_ATTRIBUTE_MEM_ALIGN\n#define LV_ATTRIBUTE_MEM_ALIGN\n#endif\n")
        f.write(f"#ifndef LV_ATTRIBUTE_IMAGE_{attr}\n#define LV_ATTRIBUTE_IMAGE_{attr}\n#endif\n\n")
        f.write(f"const LV_ATTRIBUTE_MEM_ALIGN LV_ATTRIBUTE_LARGE_CONST "
                f"LV_ATTRIBUTE_IMAGE_{attr} uint8_t {symbol}_map[] = {{\n")
        for i in range(0, len(pixels), 16):
            chunk = pixels[i : i + 16]
            f.write("  " + ", ".join(f"0x{b:02x}" for b in chunk) + ",\n")
        f.write("};\n\n")
        f.write(f"const lv_image_dsc_t {symbol} = {{\n")
        f.write("  .header.cf = LV_COLOR_FORMAT_RGB565,\n")
        f.write("  .header.magic = LV_IMAGE_HEADER_MAGIC,\n")
        f.write(f"  .header.w = {w},\n")
        f.write(f"  .header.h = {h},\n")
        f.write(f"  .data_size = {w * h * 2},\n")
        f.write(f"  .data = {symbol}_map,\n")
        f.write("};\n")
    return w, h


def download(url, dst):
    req = urllib.request.Request(url, headers={"User-Agent": USER_AGENT})
    with urllib.request.urlopen(req, timeout=30) as resp, open(dst, "wb") as out:
        out.write(resp.read())


def fetch_source(dst):
    last_err = None
    for url in URLS:
        try:
            print(f"Downloading {url} ...")
            download(url, dst)
            with Image.open(dst) as im:
                im.load()
            return url
        except Exception as err:
            last_err = err
            print(f"  failed: {err}")
    raise RuntimeError(f"All download URLs failed: {last_err}")


def draw_fallback_cat():
    """Offline kawaii cat if download fails."""
    from PIL import ImageDraw

    img = Image.new("RGBA", (SIZE, SIZE), (*BG, 255))
    d = ImageDraw.Draw(img)
    cx, cy = SIZE // 2, SIZE // 2 + 8
    body = (255, 182, 210, 255)
    ear = (255, 150, 195, 255)
    eye = (60, 40, 55, 255)
    cheek = (255, 120, 150, 120)

    d.ellipse((cx - 78, cy - 52, cx + 78, cy + 88), fill=body)
    d.polygon([(cx - 62, cy - 40), (cx - 38, cy - 95), (cx - 12, cy - 48)], fill=ear)
    d.polygon([(cx + 12, cy - 48), (cx + 38, cy - 95), (cx + 62, cy - 40)], fill=ear)
    d.ellipse((cx - 48, cy - 8, cx - 18, cy + 28), fill=(255, 255, 255, 255))
    d.ellipse((cx + 18, cy - 8, cx + 48, cy + 28), fill=(255, 255, 255, 255))
    d.ellipse((cx - 38, cy + 4, cx - 24, cy + 20), fill=eye)
    d.ellipse((cx + 24, cy + 4, cx + 38, cy + 20), fill=eye)
    d.ellipse((cx - 58, cy + 28, cx - 34, cy + 44), fill=cheek)
    d.ellipse((cx + 34, cy + 28, cx + 58, cy + 44), fill=cheek)
    d.arc((cx - 18, cy + 32, cx + 18, cy + 58), 200, 340, fill=eye, width=3)
    return img.convert("RGB")


def load_base_image():
    src_path = os.path.join(ROOT, "_pet_src.bin")
    try:
        fetch_source(src_path)
        base = compose_square(Image.open(src_path))
        os.remove(src_path)
        print("Using downloaded pet image.")
        return base
    except Exception as err:
        print(f"Download failed ({err}), using built-in cute cat.")
        return draw_fallback_cat()


def main():
    base = load_base_image()
    happy = Image.eval(base, lambda p: min(255, int(p * 1.08 + 6)))

    w, h = write_c_array(os.path.join(ROOT, "pet_momo.c"), "pet_momo", "PET_MOMO", base)
    write_c_array(os.path.join(ROOT, "pet_momo_happy.c"), "pet_momo_happy", "PET_MOMO_HAPPY", happy)
    if os.path.exists(os.path.join(ROOT, "_pet_src.png")):
        os.remove(os.path.join(ROOT, "_pet_src.png"))
    print(f"Wrote pet_momo.c and pet_momo_happy.c ({w}x{h}, {w * h * 2} bytes each)")


if __name__ == "__main__":
    main()

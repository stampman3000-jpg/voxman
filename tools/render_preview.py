#!/usr/bin/env python3
"""Render live 1280x628 visual previews of Vocoder (2 pages) & Carrier Send (1 page)."""
import json
import os
from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
VOC_SKIN  = os.path.join(ROOT, "plugins", "vocoder", "skins")
SEND_SKIN = os.path.join(ROOT, "plugins", "carrier_send", "skins")
MANIFEST  = os.path.join(ROOT, "tools", "ui_manifest.json")
OUT_DIR   = os.path.join(ROOT, "docs", "previews")
os.makedirs(OUT_DIR, exist_ok=True)


def get_frame(skin_dir, strip_name, num_frames, frame_idx):
    im = Image.open(os.path.join(skin_dir, strip_name)).convert("RGBA")
    fh = im.height // num_frames
    idx = max(0, min(num_frames - 1, frame_idx))
    return im.crop((0, idx * fh, im.width, (idx + 1) * fh))


def draw_label(canvas, lb, text_str):
    dr = ImageDraw.Draw(canvas)
    sz = max(11, int(round(lb["size"] * 0.72)))
    try:
        font = ImageFont.truetype("/System/Library/Fonts/HelveticaNeue.ttc", sz, index=1)
    except Exception:
        font = ImageFont.load_default()
    c = lb["color"]
    col = (int(c[2:4], 16), int(c[4:6], 16), int(c[6:8], 16), 255)
    bb = dr.textbbox((0, 0), text_str, font=font)
    tw, th = bb[2] - bb[0], bb[3] - bb[1]
    tx = lb["x"] + (lb["w"] - tw) // 2
    ty = lb["y"] + (lb["h"] - th) // 2
    dr.text((tx, ty), text_str, font=font, fill=col)


def main():
    with open(MANIFEST, "r", encoding="utf-8") as fh:
        m = json.load(fh)

    voc_norm = {
        "source": 0.0, "bus": 0.0, "mod_drive": 0.5, "mod_comp": 0.65,
        "bands": 2/3, "formant": 0.5, "focus": 0.58, "tilt": 0.62,
        "attack": 0.07, "release": 0.08, "sibilance": 0.58, "mod_gate": 0.15,
        "stereo": 0.42, "ensemble": 0.35, "wet": 1.0, "output": 0.5,
        "car_mode": 0.25, "car_root": 0.0, "car_oct": 0.5,
        "car_detune": 0.40, "car_bright": 0.78, "car_level": 0.82,
        "car_drive": 0.35, "enhance": 0.50, "car_hp": 0.05, "car_lp": 0.84,
    }
    demo_bars = [2, 5, 7, 4, 2, 3, 6, 7, 5, 4, 6, 3]  # Classic vocal "EE" formant double-peak!

    # Vocoder Page 1
    p1 = Image.open(os.path.join(VOC_SKIN, "bg_vocoder.png")).convert("RGBA")
    for idx, mt in enumerate(m["vocoder"]["page1"]["meters"]):
        fr = get_frame(VOC_SKIN, mt["strip"], mt["frames"], demo_bars[idx])
        p1.alpha_composite(fr, (int(mt["cx"] - mt["w"]/2), int(mt["cy"] - mt["h"]/2)))
    for k in m["vocoder"]["page1"]["controls"]:
        v = voc_norm.get(k["id"], 0.5)
        fr = get_frame(VOC_SKIN, k["strip"], k["frames"], int(round(v * (k["frames"] - 1))))
        if fr.size != (k["w"], k["h"]):
            fr = fr.resize((k["w"], k["h"]), Image.LANCZOS)
        p1.alpha_composite(fr, (int(k["cx"] - k["w"]/2), int(k["cy"] - k["h"]/2)))
    for l in m["vocoder"]["page1"]["leds"]:
        fidx = 2 if l["id"] == "led_link" else 2
        fr = get_frame(VOC_SKIN, l["strip"], l["frames"], fidx)
        p1.alpha_composite(fr, (int(l["cx"] - l["w"]/2), int(l["cy"] - l["h"]/2)))
    draw_label(p1, m["vocoder"]["page1"]["labels"][0], "Classic Talk | 16 BAND")
    draw_label(p1, m["vocoder"]["page1"]["labels"][1], "BUS 1 LOCK • 5.8ms")
    p1.convert("RGB").save(os.path.join(OUT_DIR, "vocoder_page1.png"))

    # Vocoder Page 2
    p2 = Image.open(os.path.join(VOC_SKIN, "bg_carrier.png")).convert("RGBA")
    for k in m["vocoder"]["page2"]["controls"]:
        v = voc_norm.get(k["id"], 0.5)
        fr = get_frame(VOC_SKIN, k["strip"], k["frames"], int(round(v * (k["frames"] - 1))))
        if fr.size != (k["w"], k["h"]):
            fr = fr.resize((k["w"], k["h"]), Image.LANCZOS)
        p2.alpha_composite(fr, (int(k["cx"] - k["w"]/2), int(k["cy"] - k["h"]/2)))
    draw_label(p2, m["vocoder"]["page2"]["labels"][0], "Classic Talk | 16 BAND")
    draw_label(p2, m["vocoder"]["page2"]["labels"][1], "BUS 1 LOCK • 5.8ms")
    p2.convert("RGB").save(os.path.join(OUT_DIR, "vocoder_page2.png"))

    # Carrier Send Page 1
    s1 = Image.open(os.path.join(SEND_SKIN, "bg_send.png")).convert("RGBA")
    send_norm = {"send_bus": 0.0, "send_mon": 1.0, "send_gain": 0.4, "send_tilt": 0.35, "send_drive": 0.25}
    for k in m["carrier_send"]["page1"]["controls"]:
        v = send_norm.get(k["id"], 0.5)
        fr = get_frame(SEND_SKIN, k["strip"], k["frames"], int(round(v * (k["frames"] - 1))))
        if fr.size != (k["w"], k["h"]):
            fr = fr.resize((k["w"], k["h"]), Image.LANCZOS)
        s1.alpha_composite(fr, (int(k["cx"] - k["w"]/2), int(k["cy"] - k["h"]/2)))
    for l in m["carrier_send"]["page1"]["leds"]:
        fidx = 5 if l["id"] == "meter_tx" else 2
        fr = get_frame(SEND_SKIN, l["strip"], l["frames"], fidx)
        s1.alpha_composite(fr, (int(l["cx"] - l["w"]/2), int(l["cy"] - l["h"]/2)))
    draw_label(s1, m["carrier_send"]["page1"]["labels"][0], "SENDING BUS 1 • MUTE")
    s1.convert("RGB").save(os.path.join(OUT_DIR, "carrier_send.png"))

    print(f"Rendered previews to {OUT_DIR}/")


if __name__ == "__main__":
    main()

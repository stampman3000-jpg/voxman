#!/usr/bin/env python3
"""Procedural 4x-supersampled 1979 Roland VP-330 vintage hardware UI generator for MPC Vocoder & Carrier Send.

Aesthetic:
  - Oiled walnut wood end-cheeks with subtle bevel shadow
  - Warm matte charcoal-espresso enamel faceplate with fine powder-coat texture
  - Signature 1979 Roland colour-coded section banners (teal, burnt orange, ochre, warm cream)
  - Classic Roland fluted knobs with brushed silver aluminum top caps
  - Authentic VP-330 vertical faders with recessed calibrated tracks & striped caps
  - Vintage 2-position Roland rocker switch (Carrier Send Thru/Mute)
  - Recessed smoked-glass 12-band glowing LED Formant Spectrum Analyzer
"""
import json
import math
import os
import random
from PIL import Image, ImageDraw, ImageFilter, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
VOC_SKIN  = os.path.join(ROOT, "plugins", "vocoder", "skins")
SEND_SKIN = os.path.join(ROOT, "plugins", "carrier_send", "skins")
MANIFEST  = os.path.join(ROOT, "tools", "ui_manifest.json")

W, H = 1280, 628
SS = 2  # 2x supersampling for 1280x628 panels (4x for knobs/faders/LEDs)

# Authentic 1979 Roland VP-330 Colour Palette
CREAM       = (238, 231, 214, 255)
CREAM_DIM   = (176, 169, 154, 255)
DARK_INK    = (24, 22, 20, 255)
RULE_LINE   = (146, 139, 126, 255)
ROL_ORANGE  = (214, 102, 42, 255)
ROL_OCHRE   = (208, 156, 52, 255)
ROL_TEAL    = (56, 136, 148, 255)
ROL_CREAM_B = (218, 210, 192, 255)
ROL_RED     = (216, 68, 52, 255)
EMERALD     = (64, 208, 138, 255)


def load_font(px, bold=True):
    candidates = (
        ["/System/Library/Fonts/HelveticaNeue.ttc", "/System/Library/Fonts/Supplemental/Arial Bold.ttf"]
        if bold else
        ["/System/Library/Fonts/HelveticaNeue.ttc", "/System/Library/Fonts/Supplemental/Arial.ttf"]
    )
    for p in candidates:
        if os.path.exists(p):
            try:
                return ImageFont.truetype(p, int(px), index=1 if (p.endswith(".ttc") and bold) else 0)
            except Exception:
                try:
                    return ImageFont.truetype(p, int(px))
                except Exception:
                    pass
    return ImageFont.load_default()


def draw_text(img, text, x, y, size_px, fill=CREAM, align="center", bold=True, track=0.05):
    font = load_font(size_px * SS, bold=bold)
    tmp = Image.new("RGBA", (1, 1), (0, 0, 0, 0))
    tdr = ImageDraw.Draw(tmp)
    chars = list(text)
    widths = []
    for ch in chars:
        bb = tdr.textbbox((0, 0), ch, font=font)
        widths.append(bb[2] - bb[0])
    pad_tr = int(round(size_px * SS * track))
    total_w = sum(widths) + pad_tr * max(0, len(chars) - 1)
    if align == "center":
        cx = x - total_w / 2.0
    elif align == "right":
        cx = x - total_w
    else:
        cx = x
    cy = y - (size_px * SS) * 0.56
    dr = ImageDraw.Draw(img)
    for ch, cw in zip(chars, widths):
        dr.text((cx, cy), ch, font=font, fill=fill)
        cx += cw + pad_tr


def make_vp330_chassis(seed=79):
    """1979 Roland VP-330 warm matte charcoal-espresso metal chassis + oiled walnut wood end-cheeks."""
    w, h = W * SS, H * SS
    rng = random.Random(seed)
    base = Image.new("RGBA", (w, h), (34, 32, 30, 255))
    dr = ImageDraw.Draw(base)

    # Subtle warm matte studio enamel gradient
    for y in range(h):
        t = y / float(h)
        d = int(round(7.0 * (1.0 - abs(t - 0.30) * 1.45)))
        dr.line([(0, y), (w, y)], fill=(33 + d, 31 + d, 29 + d, 255))

    # Fine vintage powder-coat enamel micro-grain
    grain = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    gdr = ImageDraw.Draw(grain)
    for y in range(0, h, 3):
        v = rng.randint(-4, 4)
        if v > 0:
            gdr.line([(0, y), (w, y)], fill=(255, 248, 235, v * 2))
        elif v < 0:
            gdr.line([(0, y), (w, y)], fill=(0, 0, 0, (-v) * 3))
    base.alpha_composite(grain)

    # Top & bottom dark extruded aluminum chassis trim rails
    dr = ImageDraw.Draw(base)
    dr.rectangle([0, 0, w, 8 * SS], fill=(18, 17, 16, 255))
    dr.line([(0, 8 * SS), (w, 8 * SS)], fill=(78, 74, 68, 255), width=2 * SS)
    dr.rectangle([0, h - 8 * SS, w, h], fill=(16, 15, 14, 255))
    dr.line([(0, h - 8 * SS), (w, h - 8 * SS)], fill=(68, 64, 58, 255), width=2 * SS)

    # Left & Right Oiled Walnut Wood End-Cheeks (24px each)
    cheek_w = 24 * SS
    for side in (0, 1):
        x0 = 0 if side == 0 else w - cheek_w
        for dx in range(cheek_w):
            # Rounded wood cheek highlight + natural walnut grain streaks
            u = dx / float(cheek_w)
            curve = math.sin(u * math.pi)
            wave = math.sin((dx * 0.45) + side * 2.1) * 7.0 + rng.randint(-3, 3)
            r = int(max(25, min(140, 68 + 38 * curve + wave)))
            g = int(max(15, min(95,  39 + 22 * curve + wave * 0.6)))
            b = int(max(10, min(60,  22 + 12 * curve + wave * 0.35)))
            dr.line([(x0 + dx, 0), (x0 + dx, h)], fill=(r, g, b, 255))
        # Dark recessed shadow lip where wood cheek meets metal panel
        edge_x = cheek_w if side == 0 else (w - cheek_w - 4 * SS)
        dr.rectangle([edge_x, 0, edge_x + 4 * SS, h], fill=(12, 11, 10, 220))
        # Vintage brass-tinted wood screws
        sx = (12 if side == 0 else W - 12) * SS
        for sy in (42 * SS, (H - 42) * SS):
            sr = 5 * SS
            dr.ellipse([sx - sr, sy - sr, sx + sr, sy + sr],
                       fill=(46, 40, 34, 255), outline=(96, 84, 70, 255), width=2)
            dr.line([(sx - sr + 3, sy), (sx + sr - 3, sy)], fill=(18, 16, 14, 255), width=2)

    return base


def draw_recessed_window(img, x, y, w, h, radius=6, bg=(14, 13, 12, 255), rim=(108, 102, 92, 255)):
    dr = ImageDraw.Draw(img)
    x0, y0, x1, y1 = x * SS, y * SS, (x + w) * SS, (y + h) * SS
    r = radius * SS
    dr.rounded_rectangle([x0, y0, x1, y1], radius=r, fill=bg, outline=rim, width=2 * SS)
    dr.rounded_rectangle([x0 + 2 * SS, y0 + 2 * SS, x1 - 2 * SS, y1 - 2 * SS],
                         radius=max(2, r - 2 * SS), outline=(6, 6, 6, 255), width=1 * SS)


def draw_vp_section(img, x, y, w, h, title, banner_col, dark_text=False):
    """Authentic 1979 Roland VP-330 coloured banner section box with warm cream hairline border."""
    dr = ImageDraw.Draw(img)
    x0, y0, x1, y1 = x * SS, y * SS, (x + w) * SS, (y + h) * SS
    bh = 30 * SS

    # Subtle darker enamel recess inside module
    dr.rounded_rectangle([x0, y0, x1, y1], radius=5 * SS,
                         fill=(26, 24, 22, 195), outline=RULE_LINE, width=int(1.6 * SS))
    # Solid colour 1979 Roland section header bar!
    dr.rounded_rectangle([x0 + 2 * SS, y0 + 2 * SS, x1 - 2 * SS, y0 + bh], radius=4 * SS, fill=banner_col)
    dr.rectangle([x0 + 2 * SS, y0 + bh - 6 * SS, x1 - 2 * SS, y0 + bh], fill=banner_col)
    # Crisp bottom hairline under banner
    dr.line([(x0 + 2 * SS, y0 + bh), (x1 - 2 * SS, y0 + bh)], fill=(14, 13, 12, 255), width=2 * SS)

    txt_col = DARK_INK if dark_text else CREAM
    draw_text(img, title, (x + w / 2.0) * SS, (y + 16) * SS, 14, fill=txt_col, bold=True, track=0.11)


def draw_knob_scale(img, dr, cx, cy, r_knob, label, kind="pot", ticks=None,
                    start_deg=-135, end_deg=135, accent=CREAM, label_y_offset=None):
    cx_s, cy_s = cx * SS, cy * SS
    r_in = (r_knob + 5) * SS
    r_out = (r_knob + 11) * SS
    r_lbl = (r_knob + (26 if kind == "choice" else 22)) * SS

    if ticks is not None:
        for t, txt in ticks:
            deg = start_deg + (end_deg - start_deg) * t
            rad = math.radians(deg)
            dx, dy = math.sin(rad), -math.cos(rad)
            dr.line([(cx_s + dx * r_in, cy_s + dy * r_in),
                     (cx_s + dx * r_out, cy_s + dy * r_out)],
                    fill=accent if kind == "choice" else CREAM, width=max(2, int(1.9 * SS)))
            if txt:
                draw_text(img, txt, cx_s + dx * r_lbl, cy_s + dy * r_lbl,
                          10.5, fill=CREAM if kind == "choice" else CREAM_DIM, bold=True, track=0.02)
    else:
        for i in range(11):
            t = i / 10.0
            deg = start_deg + (end_deg - start_deg) * t
            rad = math.radians(deg)
            dx, dy = math.sin(rad), -math.cos(rad)
            major = (i in (0, 5, 10))
            ro = r_out + (3 * SS if major else 0)
            col = ROL_ORANGE if (kind == "bipolar" and i == 5) else (CREAM if major else CREAM_DIM)
            dr.line([(cx_s + dx * r_in, cy_s + dy * r_in),
                     (cx_s + dx * ro, cy_s + dy * ro)],
                    fill=col, width=max(2, int((2.0 if major else 1.2) * SS)))
        lbls = [(0.0, "-"), (0.5, "0"), (1.0, "+")] if kind == "bipolar" else [(0.0, "0"), (0.5, "5"), (1.0, "10")]
        for t, txt in lbls:
            deg = start_deg + (end_deg - start_deg) * t
            rad = math.radians(deg)
            draw_text(img, txt, cx_s + math.sin(rad) * r_lbl, cy_s - math.cos(rad) * r_lbl, 10, fill=CREAM_DIM)

    ly_off = label_y_offset if label_y_offset is not None else (r_knob + 26)
    draw_text(img, label, cx_s, (cy + ly_off) * SS, 12, fill=CREAM, bold=True, track=0.06)


def draw_fader_scale(img, dr, cx, cy, fw, fh, label, top_lbl="10", bot_lbl="0",
                     bipolar=False, accent=CREAM):
    """Draw authentic 1979 Roland VP-330 horizontal calibration ticks beside a vertical fader slot."""
    cx_s, cy_s = cx * SS, cy * SS
    travel_top = (cy - fh * 0.36) * SS
    travel_bot = (cy + fh * 0.36) * SS
    x_in_l  = (cx - fw * 0.44) * SS
    x_out_l = (cx - fw * 0.64) * SS
    x_in_r  = (cx + fw * 0.44) * SS
    x_out_r = (cx + fw * 0.64) * SS

    for i in range(11):
        t = i / 10.0
        yy = travel_bot - t * (travel_bot - travel_top)
        major = (i in (0, 5, 10))
        ext = 4 * SS if major else 0
        col = accent if (major and ((bipolar and i == 5) or (not bipolar and i == 10))) else (CREAM if major else CREAM_DIM)
        w_ln = max(2, int((2.0 if major else 1.2) * SS))
        dr.line([(x_out_l - ext, yy), (x_in_l, yy)], fill=col, width=w_ln)
        dr.line([(x_in_r, yy), (x_out_r + ext, yy)], fill=col, width=w_ln)

    # Top & bottom end legends (e.g. DIRECT / VOCODER, - / +, 0 / 10)
    if top_lbl:
        draw_text(img, top_lbl, cx_s, (cy - fh * 0.5 - 12) * SS, 10, fill=accent if accent != CREAM else CREAM_DIM, bold=True, track=0.04)
    if bot_lbl:
        draw_text(img, bot_lbl, cx_s, (cy + fh * 0.5 + 10) * SS, 10, fill=CREAM_DIM, bold=True, track=0.04)

    # Main parameter silkscreen label beneath fader
    draw_text(img, label, cx_s, (cy + fh * 0.5 + 29) * SS, 12, fill=CREAM, bold=True, track=0.06)


def draw_vp330_badge(img, dr, x, y, title, subtitle):
    """Iconic 1979 Roland brushed-aluminum & black enamel model nameplate."""
    # Thin orange/cream retro pin-stripes above & below logo
    x0, y0 = x * SS, y * SS
    dr.line([(x0, y0 - 2 * SS), ((x + 286) * SS, y0 - 2 * SS)], fill=ROL_ORANGE, width=3 * SS)
    draw_text(img, title, (x + 2) * SS, (y + 18) * SS, 25, fill=CREAM, align="left", bold=True, track=0.09)
    draw_text(img, subtitle, (x + 2) * SS, (y + 41) * SS, 10.5, fill=ROL_OCHRE, align="left", bold=True, track=0.09)


# =============================================================================
# 1. VOCODER PAGE 1 — 1979 ROLAND VP-330 VOCODER PLUS FACEPLATE
# =============================================================================
def build_vocoder_page1():
    img = make_vp330_chassis(seed=791)
    dr = ImageDraw.Draw(img)

    # Top Header Strip
    draw_vp330_badge(img, dr, 42, 20, "Voxman", "VOCODER PLUS • 20-BAND 4-POLE")
    draw_recessed_window(img, 42, 74, 240, 36, radius=4)
    draw_text(img, "MOD", 310 * SS, 80 * SS, 10, fill=CREAM_DIM, bold=True)

    # Center: Live 12-Band Vintage Formant Spectrum Analyzer (smoked glass + warm chrome bezel)
    draw_recessed_window(img, 344, 18, 548, 102, radius=6, bg=(12, 11, 10, 255), rim=(134, 126, 112, 255))
    freq_lbls = ["85", "130", "200", "310", "480", "740", "1.1k", "1.7k", "2.6k", "4.0k", "6.0k", "9.2k"]
    meters = []
    for c in range(12):
        mx = 376 + c * 44
        my = 57
        meters.append({
            "param": 26 + c, "id": f"meter_{c:02d}",
            "cx": mx, "cy": my, "w": 30, "h": 64,
            "strip": "meter_bar_8.png", "frames": 8,
        })
        draw_text(img, freq_lbls[c], mx * SS, 104 * SS, 9.5, fill=CREAM_DIM, bold=True, track=0.0)

    # Right Header: Carrier Link Display
    draw_text(img, "CARRIER LINK", 914 * SS, 34 * SS, 13, fill=ROL_OCHRE, align="left", bold=True, track=0.10)
    draw_recessed_window(img, 912, 54, 326, 56, radius=5)

    # 4 Iconic Colour-Banded 1979 Roland VP-330 Panel Modules
    draw_vp_section(img, 40,  134, 266, 474, "SOURCE / INPUT",  ROL_TEAL)
    draw_vp_section(img, 318, 134, 408, 474, "VOCODER FORMANT", ROL_ORANGE)
    draw_vp_section(img, 738, 134, 256, 474, "CLARITY / SPACE", ROL_OCHRE, dark_text=True)
    draw_vp_section(img, 1006, 134, 234, 474, "BALANCE / OUT",  ROL_CREAM_B, dark_text=True)

    # Subtle vintage signal-flow arrows between top module headers
    for ax in (312, 732, 1000):
        dr.polygon([(ax * SS - 3 * SS, 144 * SS), (ax * SS + 4 * SS, 149 * SS), (ax * SS - 3 * SS, 154 * SS)], fill=CREAM_DIM)

    y_knob = 258
    y_fdr  = 478

    def choice_ticks(labels):
        n = len(labels)
        return [(i / float(max(1, n - 1)), l) for i, l in enumerate(labels)]

    # Knobs (top row — classic Roland silver-capped fluted rotary knobs!)
    knobs_spec = [
        (2,  "source",   104, y_knob, 66, "knob_rol_4way.png", 4,  "SOURCE",    "choice", choice_ticks(["AUTO","EXT","INT","BOTH"]), -65, 65, ROL_TEAL),
        (3,  "bus",      242, y_knob, 66, "knob_rol_4way.png", 4,  "SEND BUS",  "choice", choice_ticks(["1","2","3","4"]),           -65, 65, ROL_TEAL),

        (4,  "bands",    388, y_knob, 66, "knob_rol_4way.png", 4,  "BANDS",     "choice", choice_ticks(["8","12","16","20"]),        -65, 65, ROL_ORANGE),
        (5,  "formant",  522, y_knob, 66, "knob_rol_pot.png",  65, "FORMANT",   "bipolar",
         [(0.0, "-12"), (0.5, "0"), (1.0, "+12")], -135, 135, ROL_ORANGE),
        (6,  "focus",    656, y_knob, 66, "knob_rol_pot.png",  65, "FOCUS / Q", "pot", None, -135, 135, CREAM),

        (13, "mod_gate", 804, y_knob, 66, "knob_rol_pot.png",  65, "MOD GATE",  "pot", None, -135, 135, CREAM),
        (14, "stereo",   928, y_knob, 66, "knob_rol_pot.png",  65, "STEREO",    "pot", None, -135, 135, CREAM),

        (0,  "output",   1123, y_knob, 72, "knob_rol_big_pot.png", 65, "OUTPUT LEVEL", "bipolar",
         [(0.0, "-12"), (0.5, "0"), (1.0, "+12")], -135, 135, ROL_CREAM_B),
    ]

    # Vertical VP-330 Faders (bottom row — authentic sliding Roland caps!)
    faders_spec = [
        (11, "mod_drive", 104, y_fdr, 44, 136, "fader_vp_std.png",    65, "MOD DRIVE", "+24", "-12", False, CREAM),
        (12, "mod_comp",  242, y_fdr, 44, 136, "fader_vp_std.png",    65, "AUTO LVL",  "10",  "0",   False, CREAM),

        (7,  "tilt",      388, y_fdr, 44, 136, "fader_vp_std.png",    65, "TILT",      "+",   "-",   True,  ROL_ORANGE),
        (8,  "attack",    522, y_fdr, 44, 136, "fader_vp_std.png",    65, "ATTACK",    "80",  "1ms", False, CREAM),
        (9,  "release",   656, y_fdr, 44, 136, "fader_vp_std.png",    65, "RELEASE",   "800", "15",  False, CREAM),

        (10, "sibilance", 804, y_fdr, 44, 136, "fader_vp_orange.png", 65, "SIBILANCE", "10",  "0",   False, ROL_OCHRE),
        (15, "ensemble",  928, y_fdr, 44, 136, "fader_vp_teal.png",   65, "ENSEMBLE",  "ON",  "OFF", False, ROL_TEAL),

        (1,  "wet",       1123, y_fdr, 54, 144, "fader_vp_master.png", 65, "BALANCE", "VOCODER", "DIRECT", False, ROL_ORANGE),
    ]

    controls = []
    for pidx, kid, cx, cy, sz, strip, frames, lbl, kind, ticks, a0, a1, acc in knobs_spec:
        draw_knob_scale(img, dr, cx, cy, sz * 0.44, lbl, kind=kind, ticks=ticks, start_deg=a0, end_deg=a1, accent=acc, label_y_offset=62)
        controls.append({
            "param": pidx, "id": kid, "cx": cx, "cy": cy, "w": sz, "h": sz,
            "strip": strip, "frames": frames, "bipolar": (kind == "bipolar"), "is_fader": False,
        })

    for pidx, kid, cx, cy, fw, fh, strip, frames, lbl, tlbl, blbl, bip, acc in faders_spec:
        draw_fader_scale(img, dr, cx, cy, fw, fh, lbl, top_lbl=tlbl, bot_lbl=blbl, bipolar=bip, accent=acc)
        controls.append({
            "param": pidx, "id": kid, "cx": cx, "cy": cy, "w": fw, "h": fh,
            "strip": strip, "frames": frames, "bipolar": bip, "is_fader": True,
        })

    leds = [
        {"param": 39, "id": "led_mod",  "cx": 310, "cy": 100, "w": 22, "h": 22, "strip": "led_mod_4.png",  "frames": 4},
        {"param": 38, "id": "led_link", "cx": 1222, "cy": 34, "w": 22, "h": 22, "strip": "led_link_4.png", "frames": 4},
    ]

    labels = [
        {"param": 41, "id": "stat_info", "x": 46,  "y": 76, "w": 232, "h": 32, "size": 17, "color": "ffeee7d6"},
        {"param": 40, "id": "stat_link", "x": 918, "y": 58, "w": 314, "h": 48, "size": 21, "color": "ff42d48c"},
    ]

    out = img.resize((W, H), Image.LANCZOS).convert("RGB")
    return out, {"controls": controls, "meters": meters, "leds": leds, "labels": labels}


# =============================================================================
# 2. VOCODER PAGE 2 — 1979 VP-330 STRINGS / HUMAN VOICE CARRIER SECTION
# =============================================================================
def build_vocoder_page2():
    img = make_vp330_chassis(seed=792)
    dr = ImageDraw.Draw(img)

    draw_vp330_badge(img, dr, 42, 20, "HUMAN VOICE / STRINGS", "INTERNAL ANALOG CARRIER & TONE CONDITIONING")
    draw_recessed_window(img, 644, 24, 260, 48, radius=5)
    draw_recessed_window(img, 916, 24, 322, 48, radius=5)

    draw_vp_section(img, 40,  100, 728, 506, "INTERNAL CARRIER GENERATOR", ROL_TEAL)
    draw_vp_section(img, 784, 100, 456, 506, "CARRIER SHAPER & CLARITY",   ROL_ORANGE)

    y_knob = 248
    y_fdr  = 472

    def choice_ticks(labels):
        n = len(labels)
        return [(i / float(max(1, n - 1)), l) for i, l in enumerate(labels)]

    knobs_spec = [
        (16, "car_mode",  166, y_knob, 78, "knob_rol_5way_big.png",  5,  "CARRIER MODE", "choice",
         choice_ticks(["SAW", "VP", "MAJ7", "MIN9", "ROBO"]), -95, 95, ROL_TEAL),
        (17, "car_root",  404, y_knob, 78, "knob_rol_12way_big.png", 12, "ROOT NOTE",    "choice",
         [(0/11, "C"), (2/11, "D"), (4/11, "E"), (5/11, "F"), (7/11, "G"), (9/11, "A"), (11/11, "B")], -140, 140, ROL_TEAL),
        (18, "car_oct",   642, y_knob, 78, "knob_rol_5way_big.png",  5,  "OCTAVE",       "choice",
         choice_ticks(["-2", "-1", "0", "+1", "+2"]), -95, 95, ROL_TEAL),

        (24, "car_hp",    900,  y_knob, 78, "knob_rol_big_pot.png", 65, "CAR LO CUT", "pot",
         [(0.0, "40"), (0.5, "420"), (1.0, "800")], -135, 135, CREAM),
        (25, "car_lp",    1124, y_knob, 78, "knob_rol_big_pot.png", 65, "CAR HI CUT", "pot",
         [(0.0, "1.5k"), (0.5, "7.8k"), (1.0, "14k")], -135, 135, CREAM),
    ]

    faders_spec = [
        (19, "car_detune", 166, y_fdr, 44, 136, "fader_vp_std.png",    65, "DETUNE",     "10", "0", False, CREAM),
        (20, "car_bright", 404, y_fdr, 44, 136, "fader_vp_std.png",    65, "BRIGHTNESS", "10", "0", False, CREAM),
        (21, "car_level",  642, y_fdr, 44, 136, "fader_vp_teal.png",   65, "INT LEVEL",  "10", "0", False, ROL_TEAL),

        (22, "car_drive",  900,  y_fdr, 44, 136, "fader_vp_orange.png", 65, "CAR DRIVE", "10", "0", False, ROL_ORANGE),
        (23, "enhance",    1124, y_fdr, 44, 136, "fader_vp_orange.png", 65, "VOCAL AIR", "10", "0", False, ROL_OCHRE),
    ]

    controls = []
    for pidx, kid, cx, cy, sz, strip, frames, lbl, kind, ticks, a0, a1, acc in knobs_spec:
        draw_knob_scale(img, dr, cx, cy, sz * 0.44, lbl, kind=kind, ticks=ticks, start_deg=a0, end_deg=a1, accent=acc, label_y_offset=68)
        controls.append({
            "param": pidx, "id": kid, "cx": cx, "cy": cy, "w": sz, "h": sz,
            "strip": strip, "frames": frames, "bipolar": False, "is_fader": False,
        })

    for pidx, kid, cx, cy, fw, fh, strip, frames, lbl, tlbl, blbl, bip, acc in faders_spec:
        draw_fader_scale(img, dr, cx, cy, fw, fh, lbl, top_lbl=tlbl, bot_lbl=blbl, bipolar=bip, accent=acc)
        controls.append({
            "param": pidx, "id": kid, "cx": cx, "cy": cy, "w": fw, "h": fh,
            "strip": strip, "frames": frames, "bipolar": bip, "is_fader": True,
        })

    labels = [
        {"param": 41, "id": "stat_info_p2", "x": 650, "y": 28, "w": 248, "h": 40, "size": 17, "color": "ffeee7d6"},
        {"param": 40, "id": "stat_link_p2", "x": 922, "y": 28, "w": 310, "h": 40, "size": 19, "color": "ff42d48c"},
    ]

    out = img.resize((W, H), Image.LANCZOS).convert("RGB")
    return out, {"controls": controls, "meters": [], "leds": [], "labels": labels}


# =============================================================================
# 3. CARRIER SEND — 1979 ROLAND SIDECHAIN TRANSMITTER UNIT
# =============================================================================
def build_carrier_send_page():
    img = make_vp330_chassis(seed=793)
    dr = ImageDraw.Draw(img)

    draw_vp330_badge(img, dr, 46, 22, "Voxboy", "EXTERNAL CARRIER BUS TRANSMITTER")

    draw_recessed_window(img, 622, 26, 420, 72, radius=6)
    draw_text(img, "TX", 1084 * SS, 38 * SS, 11, fill=CREAM_DIM, bold=True)
    draw_recessed_window(img, 1124, 20, 108, 86, radius=6, bg=(12, 11, 10, 255))
    draw_text(img, "SIG", 1178 * SS, 94 * SS, 10, fill=CREAM_DIM, bold=True)

    draw_vp_section(img, 42,  126, 460, 412, "BUS & OUTPUT ROUTING", ROL_TEAL)
    draw_vp_section(img, 518, 126, 720, 412, "CARRIER PRE-CONDITIONING", ROL_ORANGE)

    def choice_ticks(labels):
        n = len(labels)
        return [(i / float(max(1, n - 1)), l) for i, l in enumerate(labels)]

    cy_main = 344
    controls = []

    # Bus selector knob
    draw_knob_scale(img, dr, 166, cy_main, 92 * 0.44, "SEND BUS", kind="choice",
                    ticks=choice_ticks(["BUS 1", "BUS 2", "BUS 3", "BUS 4"]),
                    start_deg=-75, end_deg=75, accent=ROL_TEAL, label_y_offset=78)
    controls.append({
        "param": 1, "id": "send_bus", "cx": 166, "cy": cy_main, "w": 92, "h": 92,
        "strip": "knob_rol_4way_xl.png", "frames": 4, "bipolar": False, "is_fader": False,
    })

    # Vintage Roland Orange/Cream 2-position Rocker Switch for Track Out (THRU / MUTE)
    draw_text(img, "MUTE (SEND ONLY)", 382 * SS, (cy_main - 66) * SS, 11, fill=ROL_ORANGE, bold=True, track=0.05)
    draw_text(img, "THRU (NORMAL)",    382 * SS, (cy_main + 66) * SS, 11, fill=CREAM_DIM, bold=True, track=0.05)
    draw_text(img, "TRACK OUT",        382 * SS, (cy_main + 88) * SS, 12.5, fill=CREAM, bold=True, track=0.06)
    controls.append({
        "param": 2, "id": "send_mon", "cx": 382, "cy": cy_main, "w": 66, "h": 96,
        "strip": "rocker_vp_2way.png", "frames": 2, "bipolar": False, "is_fader": True,
    })

    # Three tall VP-330 vertical faders for Gain, Brighten, Harmonics
    faders = [
        (0, "send_gain",  646,  cy_main, 54, 164, "fader_vp_master.png", 65, "SEND GAIN",  "+18dB", "-12dB", False, ROL_OCHRE),
        (3, "send_tilt",  878,  cy_main, 54, 164, "fader_vp_teal.png",   65, "BRIGHTEN",   "10",    "0",     False, ROL_TEAL),
        (4, "send_drive", 1110, cy_main, 54, 164, "fader_vp_orange.png", 65, "HARMONICS",  "10",    "0",     False, ROL_ORANGE),
    ]
    for pidx, kid, cx, cy, fw, fh, strip, frames, lbl, tlbl, blbl, bip, acc in faders:
        draw_fader_scale(img, dr, cx, cy, fw, fh, lbl, top_lbl=tlbl, bot_lbl=blbl, bipolar=bip, accent=acc)
        controls.append({
            "param": pidx, "id": kid, "cx": cx, "cy": cy, "w": fw, "h": fh,
            "strip": strip, "frames": frames, "bipolar": bip, "is_fader": True,
        })

    # Vintage bottom signal-path legend
    draw_recessed_window(img, 42, 554, 1196, 48, radius=5, bg=(18, 17, 16, 220), rim=(84, 78, 70, 255))
    draw_text(img, "1. INSERT ON SYNTH / PAD TRACK    •    2. MATCH BUS 1–4 ON Voxman    •    3. FLIP ROCKER TO MUTE FOR SEND-ONLY",
              640 * SS, 578 * SS, 12.5, fill=CREAM_DIM, bold=True, track=0.06)

    leds = [
        {"param": 6, "id": "led_tx",   "cx": 1084, "cy": 68, "w": 26, "h": 26, "strip": "led_tx_3.png",    "frames": 3},
        {"param": 5, "id": "meter_tx", "cx": 1178, "cy": 56, "w": 36, "h": 64, "strip": "meter_bar_8.png", "frames": 8},
    ]
    labels = [
        {"param": 7, "id": "send_stat", "x": 632, "y": 34, "w": 400, "h": 56, "size": 23, "color": "ff42d48c"},
    ]

    out = img.resize((W, H), Image.LANCZOS).convert("RGB")
    return out, {"controls": controls, "leds": leds, "labels": labels}


# =============================================================================
# 4. 4X-SUPERSAMPLED 1979 ROLAND KNOBS, VP-330 FADERS, ROCKER SWITCH & LEDS
# =============================================================================
def render_roland_knob_frame(size, deg, selector=False):
    """Authentic 1979 Roland fluted dark charcoal skirt + brushed silver aluminum top cap + crisp pointer."""
    s = size * 4
    im = Image.new("RGBA", (s, s), (0, 0, 0, 0))
    dr = ImageDraw.Draw(im)
    cx = cy = s / 2.0
    r_skirt = s * 0.44
    r_body  = s * 0.34
    r_cap   = s * 0.24

    # Soft studio shadow
    sh = Image.new("RGBA", (s, s), (0, 0, 0, 0))
    sdr = ImageDraw.Draw(sh)
    sdr.ellipse([cx - r_skirt + s*0.025, cy - r_skirt + s*0.045,
                 cx + r_skirt + s*0.025, cy + r_skirt + s*0.045], fill=(0, 0, 0, 165))
    sh = sh.filter(ImageFilter.GaussianBlur(radius=s * 0.032))
    im.alpha_composite(sh)

    # Dark charcoal outer skirt
    dr.ellipse([cx - r_skirt, cy - r_skirt, cx + r_skirt, cy + r_skirt],
               fill=(22, 21, 20, 255), outline=(58, 55, 50, 255), width=max(2, s // 60))

    # Authentic 1979 Roland 12-ribbed skirt flutes
    rad = math.radians(deg)
    ribs = 12
    for i in range(ribs):
        a = rad + (2.0 * math.pi * i) / ribs
        lx = cx + math.sin(a) * (r_skirt * 0.88)
        ly = cy - math.cos(a) * (r_skirt * 0.88)
        lr = r_skirt * 0.115
        shade = 34 + int(18 * (-math.sin(a) * 0.55 + math.cos(a) * 0.82))
        dr.ellipse([lx - lr, ly - lr, lx + lr, ly + lr], fill=(shade, shade - 1, shade - 2, 255))

    # Tapered black body
    dr.ellipse([cx - r_body, cy - r_body, cx + r_body, cy + r_body],
               fill=(28, 27, 25, 255), outline=(66, 62, 56, 255), width=max(2, s // 72))

    # Brushed silver-aluminum Roland top cap (iconic late-70s SH/VP/Juno detail!)
    cap_base = (164, 160, 152, 255) if not selector else (186, 178, 162, 255)
    dr.ellipse([cx - r_cap, cy - r_cap, cx + r_cap, cy + r_cap],
               fill=cap_base, outline=(218, 214, 204, 255), width=max(2, s // 72))
    # Radial brushed metallic highlight rings
    dr.ellipse([cx - r_cap * 0.72, cy - r_cap * 0.72, cx + r_cap * 0.72, cy + r_cap * 0.72],
               outline=(132, 128, 120, 160), width=max(2, s // 96))
    dr.arc([cx - r_cap + 3, cy - r_cap + 3, cx + r_cap - 3, cy + r_cap - 3],
           200, 335, fill=(242, 238, 228, 210), width=max(3, s // 60))

    # Crisp dark-on-silver + cream-on-skirt Roland position line
    dx, dy = math.sin(rad), -math.cos(rad)
    pw = max(6, int(s * 0.048))
    # Outer white/cream pointer notch on black skirt
    p_mid = (cx + dx * (r_cap * 0.96), cy + dy * (r_cap * 0.96))
    p_out = (cx + dx * (r_skirt * 0.94), cy + dy * (r_skirt * 0.94))
    dr.line([p_mid, p_out], fill=(244, 238, 224, 255), width=pw)
    # Dark etched pointer line on brushed silver cap
    p_in = (cx + dx * (r_cap * 0.16), cy + dy * (r_cap * 0.16))
    dr.line([p_in, p_mid], fill=(26, 24, 22, 255), width=max(5, int(s * 0.036)))

    return im.resize((size, size), Image.LANCZOS)


def make_knob_strip(size, frames, a0, a1, selector=False):
    strip = Image.new("RGBA", (size, size * frames), (0, 0, 0, 0))
    for i in range(frames):
        t = i / float(max(1, frames - 1))
        deg = a0 + (a1 - a0) * t
        fr = render_roland_knob_frame(size, deg, selector=selector)
        strip.paste(fr, (0, i * size))
    assert strip.height <= 16384
    return strip


def make_vp_fader_strip(fw, fh, frames=65, stripe_col=(238, 231, 214, 255)):
    """Authentic 1979 Roland VP-330 vertical slider filmstrip (frame 0 = bottom, frame N-1 = top)."""
    strip = Image.new("RGBA", (fw, fh * frames), (0, 0, 0, 0))
    sw, sh = fw * 4, fh * 4
    slot_w = max(8, int(sw * 0.14))
    slot_top = int(sh * 0.08)
    slot_bot = int(sh * 0.92)
    cap_w = int(sw * 0.80)
    cap_h = int(sh * 0.21)
    y_min_c = int(sh * 0.14)
    y_max_c = int(sh * 0.86)

    for i in range(frames):
        t = i / float(max(1, frames - 1))  # 0 = bottom, 1 = top
        cy = y_max_c - t * (y_max_c - y_min_c)

        im = Image.new("RGBA", (sw, sh), (0, 0, 0, 0))
        dr = ImageDraw.Draw(im)

        # Recessed dark vertical fader track with subtle metal groove edge
        sx0 = (sw - slot_w) // 2
        sx1 = sx0 + slot_w
        dr.rounded_rectangle([sx0 - 4, slot_top - 4, sx1 + 4, slot_bot + 4],
                             radius=6, fill=(44, 41, 38, 255))
        dr.rounded_rectangle([sx0, slot_top, sx1, slot_bot],
                             radius=4, fill=(8, 8, 8, 255))

        # Cast shadow underneath fader cap
        cx0 = (sw - cap_w) // 2
        cx1 = cx0 + cap_w
        cy0 = int(cy - cap_h / 2)
        cy1 = cy0 + cap_h
        sh_im = Image.new("RGBA", (sw, sh), (0, 0, 0, 0))
        sdr = ImageDraw.Draw(sh_im)
        sdr.rounded_rectangle([cx0 + 4, cy0 + 8, cx1 + 4, cy1 + 10], radius=10, fill=(0, 0, 0, 170))
        sh_im = sh_im.filter(ImageFilter.GaussianBlur(radius=8))
        im.alpha_composite(sh_im)
        dr = ImageDraw.Draw(im)

        # 3D sculpted Roland VP-330 saddle fader cap (beveled top & bottom faces + center stripe!)
        dr.rounded_rectangle([cx0, cy0, cx1, cy1], radius=9,
                             fill=(34, 32, 30, 255), outline=(88, 84, 78, 255), width=3)
        # Top bright chamfer bevel
        dr.rounded_rectangle([cx0 + 4, cy0 + 4, cx1 - 4, cy0 + int(cap_h * 0.34)],
                             radius=5, fill=(56, 53, 49, 255))
        # Bottom shadowed chamfer bevel
        dr.rounded_rectangle([cx0 + 4, cy1 - int(cap_h * 0.34), cx1 - 4, cy1 - 4],
                             radius=5, fill=(20, 19, 18, 255))
        # Recessed center saddle band
        mid_y0 = int(cy - cap_h * 0.18)
        mid_y1 = int(cy + cap_h * 0.18)
        dr.rectangle([cx0 + 4, mid_y0, cx1 - 4, mid_y1], fill=(24, 23, 21, 255))
        # Iconic bold center position stripe!
        st_h = max(6, int(cap_h * 0.14))
        dr.rectangle([cx0 + 6, int(cy - st_h / 2), cx1 - 6, int(cy + st_h / 2)], fill=stripe_col)

        strip.paste(im.resize((fw, fh), Image.LANCZOS), (0, i * fh))

    assert strip.height <= 16384, f"Fader strip too tall: {strip.height}"
    return strip


def make_rocker_switch_strip(w=66, h=96):
    """2-frame 1979 Roland VP-330 illuminated/coloured rocker switch (0=down/THRU cream, 1=up/MUTE orange)."""
    strip = Image.new("RGBA", (w, h * 2), (0, 0, 0, 0))
    sw, sh = w * 4, h * 4
    for state in (0, 1):
        im = Image.new("RGBA", (sw, sh), (0, 0, 0, 0))
        dr = ImageDraw.Draw(im)
        # Recessed black bezel housing
        pad = 14
        dr.rounded_rectangle([pad, pad, sw - pad, sh - pad], radius=14,
                             fill=(14, 13, 12, 255), outline=(92, 86, 78, 255), width=4)
        # Inner paddle
        p2 = pad + 14
        mid = sh // 2
        if state == 0:
            # Pressed DOWN (THRU = vintage cream/ivory)
            dr.rounded_rectangle([p2, p2, sw - p2, sh - p2], radius=10, fill=(214, 206, 188, 255))
            dr.rectangle([p2 + 4, p2 + 4, sw - p2 - 4, mid], fill=(166, 158, 142, 255))
            dr.rectangle([p2 + 4, mid, sw - p2 - 4, sh - p2 - 4], fill=(238, 230, 212, 255))
            dr.line([(p2 + 8, mid), (sw - p2 - 8, mid)], fill=(90, 84, 74, 255), width=4)
        else:
            # Pressed UP (MUTE / SEND ONLY = iconic Roland burnt orange!)
            dr.rounded_rectangle([p2, p2, sw - p2, sh - p2], radius=10, fill=(224, 110, 44, 255))
            dr.rectangle([p2 + 4, p2 + 4, sw - p2 - 4, mid], fill=(244, 134, 62, 255))
            dr.rectangle([p2 + 4, mid, sw - p2 - 4, sh - p2 - 4], fill=(164, 72, 26, 255))
            dr.line([(p2 + 8, mid), (sw - p2 - 8, mid)], fill=(96, 40, 14, 255), width=4)
        strip.paste(im.resize((w, h), Image.LANCZOS), (0, state * h))
    return strip


def make_meter_bar_strip(w=30, h=64, frames=8):
    """8-frame vertical 7-segment vintage 1979 LED spectrum bar (warm green -> amber -> vintage red)."""
    strip = Image.new("RGBA", (w, h * frames), (0, 0, 0, 0))
    sw, sh = w * 4, h * 4
    seg_colors = [
        (60, 206, 126),
        (68, 214, 130),
        (82, 220, 134),
        (234, 184, 58),
        (238, 152, 48),
        (232, 92, 50),
        (236, 62, 50),
    ]
    for f in range(frames):
        im = Image.new("RGBA", (sw, sh), (0, 0, 0, 0))
        glow = Image.new("RGBA", (sw, sh), (0, 0, 0, 0))
        dr = ImageDraw.Draw(im)
        gdr = ImageDraw.Draw(glow)

        pad_x = int(sw * 0.12)
        seg_h = int(sh * 0.095)
        gap_y = int(sh * 0.042)
        top_margin = int(sh * 0.05)

        for seg in range(7):
            row_from_top = 6 - seg
            y0 = top_margin + row_from_top * (seg_h + gap_y)
            y1 = y0 + seg_h
            lit = (seg < f)
            r, g, b = seg_colors[seg]
            if lit:
                gdr.rounded_rectangle([pad_x - 4, y0 - 4, sw - pad_x + 4, y1 + 4], radius=6, fill=(r, g, b, 155))
                dr.rounded_rectangle([pad_x, y0, sw - pad_x, y1], radius=5, fill=(r, g, b, 255))
                dr.rounded_rectangle([pad_x + 4, y0 + 2, sw - pad_x - 4, y0 + seg_h // 2],
                                     radius=3, fill=(min(255, r + 60), min(255, g + 60), min(255, b + 60), 185))
            else:
                dr.rounded_rectangle([pad_x, y0, sw - pad_x, y1],
                                     radius=5, fill=(r // 7 + 16, g // 7 + 15, b // 7 + 14, 255))

        glow = glow.filter(ImageFilter.GaussianBlur(radius=6))
        comp = Image.new("RGBA", (sw, sh), (0, 0, 0, 0))
        comp.alpha_composite(glow)
        comp.alpha_composite(im)
        strip.paste(comp.resize((w, h), Image.LANCZOS), (0, f * h))
    return strip


def make_led_strip(size, palette):
    frames = len(palette)
    strip = Image.new("RGBA", (size, size * frames), (0, 0, 0, 0))
    s = size * 4
    for i, (r, g, b, lit) in enumerate(palette):
        im = Image.new("RGBA", (s, s), (0, 0, 0, 0))
        cx = cy = s / 2.0
        rb = s * 0.43
        rl = s * 0.30
        if lit:
            gl = Image.new("RGBA", (s, s), (0, 0, 0, 0))
            gdr = ImageDraw.Draw(gl)
            gdr.ellipse([cx - rb * 1.12, cy - rb * 1.12, cx + rb * 1.12, cy + rb * 1.12], fill=(r, g, b, 175))
            gl = gl.filter(ImageFilter.GaussianBlur(radius=s * 0.10))
            im.alpha_composite(gl)
        dr = ImageDraw.Draw(im)
        # Vintage chrome bezel ring
        dr.ellipse([cx - rb, cy - rb, cx + rb, cy + rb],
                   fill=(144, 138, 128, 255), outline=(210, 204, 192, 255), width=max(2, s // 32))
        dr.ellipse([cx - rl * 1.14, cy - rl * 1.14, cx + rl * 1.14, cy + rl * 1.14], fill=(22, 20, 18, 255))
        dr.ellipse([cx - rl, cy - rl, cx + rl, cy + rl], fill=(r, g, b, 255))
        if lit:
            hr = rl * 0.35
            dr.ellipse([cx - rl * 0.40 - hr, cy - rl * 0.40 - hr,
                        cx - rl * 0.40 + hr, cy - rl * 0.40 + hr], fill=(255, 252, 240, 215))
        strip.paste(im.resize((size, size), Image.LANCZOS), (0, i * size))
    return strip


def main():
    os.makedirs(VOC_SKIN, exist_ok=True)
    os.makedirs(SEND_SKIN, exist_ok=True)

    # Clear old PNGs so validate.py only sees clean active assets
    for d in (VOC_SKIN, SEND_SKIN):
        for f in os.listdir(d):
            if f.endswith(".png"):
                os.remove(os.path.join(d, f))

    print("Rendering VP-330 Vocoder Page 1 (VOCODER PLUS + 12-band analyzer)...")
    bg_v1, m_v1 = build_vocoder_page1()
    bg_v1.save(os.path.join(VOC_SKIN, "bg_vocoder.png"))

    print("Rendering VP-330 Vocoder Page 2 (HUMAN VOICE / STRINGS CARRIER)...")
    bg_v2, m_v2 = build_vocoder_page2()
    bg_v2.save(os.path.join(VOC_SKIN, "bg_carrier.png"))

    print("Rendering VP-330 Carrier Send Page 1 (SIDECHAIN TRANSMITTER)...")
    bg_s1, m_s1 = build_carrier_send_page()
    bg_s1.save(os.path.join(SEND_SKIN, "bg_send.png"))

    print("Rendering 1979 Roland knobs, VP-330 vertical faders, rocker switch & LEDs...")
    voc_strips = {
        "knob_rol_pot.png":        make_knob_strip(66, 65, -135, 135),
        "knob_rol_4way.png":       make_knob_strip(66, 4,  -65,  65,  selector=True),
        "knob_rol_big_pot.png":    make_knob_strip(72, 65, -135, 135),
        "knob_rol_5way_big.png":   make_knob_strip(78, 5,  -95,  95,  selector=True),
        "knob_rol_12way_big.png":  make_knob_strip(78, 12, -140, 140, selector=True),
        "fader_vp_std.png":        make_vp_fader_strip(44, 136, 65, stripe_col=CREAM),
        "fader_vp_orange.png":     make_vp_fader_strip(44, 136, 65, stripe_col=(244, 132, 58, 255)),
        "fader_vp_teal.png":       make_vp_fader_strip(44, 136, 65, stripe_col=(92, 206, 218, 255)),
        "fader_vp_master.png":     make_vp_fader_strip(54, 144, 65, stripe_col=(244, 132, 58, 255)),
        "meter_bar_8.png":         make_meter_bar_strip(30, 64, 8),
        "led_mod_4.png":           make_led_strip(22, [(52, 24, 22, False), (74, 202, 128, True), (238, 178, 56, True), (238, 66, 52, True)]),
        "led_link_4.png":          make_led_strip(22, [(78, 28, 24, False), (238, 172, 56, True), (62, 218, 138, True), (82, 206, 232, True)]),
    }
    # Page 2 uses 48x142 faders + 78px big pot — render exact sizes for crisp 1:1 display!
    voc_strips["knob_rol_big_pot.png"] = make_knob_strip(78, 65, -135, 135)
    for name, im in voc_strips.items():
        im.save(os.path.join(VOC_SKIN, name))

    send_strips = {
        "knob_rol_4way_xl.png": make_knob_strip(92, 4, -75, 75, selector=True),
        "rocker_vp_2way.png":   make_rocker_switch_strip(66, 96),
        "fader_vp_master.png":  make_vp_fader_strip(54, 164, 65, stripe_col=(240, 186, 68, 255)),
        "fader_vp_teal.png":    make_vp_fader_strip(54, 164, 65, stripe_col=(92, 206, 218, 255)),
        "fader_vp_orange.png":  make_vp_fader_strip(54, 164, 65, stripe_col=(244, 132, 58, 255)),
        "meter_bar_8.png":      make_meter_bar_strip(36, 64, 8),
        "led_tx_3.png":         make_led_strip(26, [(48, 44, 40, False), (62, 218, 138, True), (238, 152, 52, True)]),
    }
    for name, im in send_strips.items():
        im.save(os.path.join(SEND_SKIN, name))

    manifest = {
        "vocoder": {"page1": m_v1, "page2": m_v2},
        "carrier_send": {"page1": m_s1},
    }
    with open(MANIFEST, "w", encoding="utf-8") as fh:
        json.dump(manifest, fh, indent=2)
    print(f"Done! Wrote 1979 VP-330 vintage skins and {MANIFEST}")


if __name__ == "__main__":
    main()

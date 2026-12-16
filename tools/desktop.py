#!/usr/bin/env python3
"""Build Voxman and Voxboy MPC desktop popout layouts (GUI-Popout.json) and sized art.

Both plugins are insert effects, so they ship GUI-Popout.json only (effects have no Program Edit panel).
"""

import os
from pathlib import Path
import sys

sys.path.insert(0, str(Path(os.environ["MPC_SDK"]) / "tools"))
from gui_builder import Layout
import presets as sdk

ROOT = Path(__file__).resolve().parents[1]
VOC_PROJECT = ROOT / "plugins/vocoder"
SEND_PROJECT = ROOT / "plugins/carrier_send"

# 1979 Roland VP-330 warm charcoal-espresso palette with high-contrast ochre/orange accent
ACCENT = "ffe09840"
TEXT = "ffeee7d6"
DIM = "ffb8b0a0"
BG = "ff1d1b1a"
PANEL = "ff272422"
RULE = "ff5c544b"
LINK_GREEN = "ff42d48c"
KIT = {"theme": "amber", "accent": ACCENT}

CELL = 224
INSET = 16
GUTTER = 16

VOC_PAGES = {
    "Voxman": (
        ("SOURCE / INPUT", (2, 3, 11, 12)),
        ("VOCODER FORMANT", (4, 5, 6, 7)),
        ("ENVELOPE / SPACE", (8, 9, 13, 14)),
        ("CLARITY / OUTPUT", (10, 15, 0, 1)),
    ),
    "CARRIER": (
        ("CARRIER PITCH", (16, 17, 18)),
        ("CARRIER TONE", (19, 20, 21)),
        ("CARRIER FILTER", (24, 25)),
        ("SHAPER & AIR", (22, 23)),
    ),
}
VOC_BIPOLAR = {0, 5, 7, 11}

SEND_SECTIONS = (
    ("BUS & OUTPUT ROUTING", (1, 2)),
    ("CARRIER PRE-CONDITIONING", (0, 3, 4)),
)
SEND_BIPOLAR = {0}


def make_layout(project, registry):
    layout = Layout(
        str(project / "build/params.json"),
        accent=ACCENT,
        text=TEXT,
        dim=DIM,
        background=BG,
        panel=PANEL,
        rule=RULE,
        kit=KIT,
    )
    for dump, param in zip(layout.params, registry["params"], strict=True):
        dump.update({key: param[key] for key in ("kind", "choices", "min", "max")})
    return layout


def section(layout, title, params, x, y, width, height, bipolar_set):
    content = layout.text(title, INSET, 6, width - 2 * INSET, 44, layout.TEXT, layout.heading, "SemiBold")
    content += layout.rect(INSET, 48, width - 2 * INSET, 2, layout.rule_colour)
    inner_w = width - 2 * INSET
    step = inner_w // max(1, len(params))
    cell_w = min(CELL - 8, step - 8)
    for col, param in enumerate(params):
        left = INSET + col * step + (step - cell_w) // 2
        pinfo = layout.params[param]
        if pinfo.get("kind") == "bool":
            content += layout.toggle_cell(param, left, 60, w=cell_w)
        elif pinfo.get("choices"):
            content += layout.combo_cell(param, left, 60, w=cell_w)
        else:
            kind = "knob_bi" if param in bipolar_set else "knob_uni"
            content += layout.knob_cell(param, left, 60, kind, w=cell_w)
    return layout.group(content, x, y, width, height, name=title, colour=layout.panel_colour)


def build_voxman():
    registry = sdk.describe(str(VOC_PROJECT), sdk.load_manifest(VOC_PROJECT))
    layout = make_layout(VOC_PROJECT, registry)

    margin = 24
    col_w = 4 * CELL + 2 * INSET  # 928
    width = 2 * margin + 2 * col_w + GUTTER  # 1920 -> 960 px on screen
    row_h = 296
    row_step = 312
    height = 100 + 2 * row_h + 16 + margin  # 732 -> 366 px on screen

    root = layout.text("VOXMAN", margin, 14, 240, 64, layout.TITLE, layout.accent, "Bold")
    root += layout.tabs("page", list(VOC_PAGES), 284, 18, w=220)
    # Live Carrier Link status readout in header right
    root += layout.rect(width - margin - 520, 18, 520, 56, "ff121110")
    root += layout.value(40, width - margin - 512, 24, 504, 44, size=layout.TEXT, colour=LINK_GREEN)
    root += layout.rect(margin, 86, width - 2 * margin, 3, layout.rule_colour)

    for index, (page, sections) in enumerate(VOC_PAGES.items()):
        content = []
        for cell_idx, (title, params) in enumerate(sections):
            row, col = divmod(cell_idx, 2)
            x = col * (col_w + GUTTER)
            y = row * row_step
            content += section(layout, title, params, x, y, col_w, row_h, VOC_BIPOLAR)
        root += layout.group(
            content,
            margin,
            100,
            width - 2 * margin,
            height - 100 - margin,
            when=layout.on_tab("page", index),
            name=f"page_{page}",
        )

    layout.save(str(VOC_PROJECT / "skins/GUI-Popout.json"), "Voxman", root, width, height, scale=0.5)


def build_voxboy():
    registry = sdk.describe(str(SEND_PROJECT), sdk.load_manifest(SEND_PROJECT))
    layout = make_layout(SEND_PROJECT, registry)

    margin = 24
    left_w = 2 * CELL + 2 * INSET   # 480
    right_w = 3 * CELL + 2 * INSET  # 704
    width = 2 * margin + left_w + right_w + GUTTER  # 1248 -> 624 px on screen
    row_h = 296
    height = 100 + row_h + margin  # 420 -> 210 px on screen

    root = layout.text("VOXBOY", margin, 14, 240, 64, layout.TITLE, layout.accent, "Bold")
    root += layout.rect(width - margin - 520, 18, 520, 56, "ff121110")
    root += layout.value(7, width - margin - 512, 24, 504, 44, size=layout.TEXT, colour=LINK_GREEN)
    root += layout.rect(margin, 86, width - 2 * margin, 3, layout.rule_colour)

    content = section(layout, SEND_SECTIONS[0][0], SEND_SECTIONS[0][1], 0, 0, left_w, row_h, SEND_BIPOLAR)
    content += section(layout, SEND_SECTIONS[1][0], SEND_SECTIONS[1][1], left_w + GUTTER, 0, right_w, row_h, SEND_BIPOLAR)
    root += layout.group(content, margin, 100, width - 2 * margin, row_h, name="voxboy_content")

    layout.save(str(SEND_PROJECT / "skins/GUI-Popout.json"), "Voxboy", root, width, height, scale=0.5)


if __name__ == "__main__":
    build_voxman()
    build_voxboy()

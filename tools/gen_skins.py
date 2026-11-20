#!/usr/bin/env python3
"""Generate valid Akai MPC TUI.json and Q-Links.json for MPC Vocoder and Carrier Send."""
import json
import os

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MANIFEST  = os.path.join(ROOT, "tools", "ui_manifest.json")
VOC_SKIN  = os.path.join(ROOT, "plugins", "vocoder", "skins")
SEND_SKIN = os.path.join(ROOT, "plugins", "carrier_send", "skins")


class DupObj:
    def __init__(self, pairs):
        self.pairs = pairs


def dump_mpc_json(obj, indent=0):
    sp = "  " * indent
    sp2 = "  " * (indent + 1)
    if isinstance(obj, DupObj):
        items = [f'{sp2}{json.dumps(k)}: {dump_mpc_json(v, indent + 1)}' for k, v in obj.pairs]
        return "{\n" + ",\n".join(items) + f"\n{sp}}}"
    if isinstance(obj, dict):
        if not obj:
            return "{}"
        items = [f'{sp2}{json.dumps(k)}: {dump_mpc_json(v, indent + 1)}' for k, v in obj.items()]
        return "{\n" + ",\n".join(items) + f"\n{sp}}}"
    if isinstance(obj, list):
        if not obj:
            return "[]"
        if all(not isinstance(x, (dict, list, DupObj)) for x in obj):
            return "[" + ", ".join(json.dumps(x) for x in obj) + "]"
        items = [f"{sp2}{dump_mpc_json(x, indent + 1)}" for x in obj]
        return "[\n" + ",\n".join(items) + f"\n{sp}]"
    return json.dumps(obj)


def empty_bg():
    return {
        "version": 1,
        "focussed":   {"version": 1, "colour": "0", "image": ""},
        "unfocussed": {"version": 1, "colour": "0", "image": ""},
    }


def make_bounds(x, y, w, h, focus="No", invalid="Show", when="Always"):
    return {
        "version": 1,
        "acceptsHWFocus": focus,
        "showWhenDataModelInvalid": invalid,
        "whenVisible": when,
        "boundsType": "Absolute",
        "bounds": f"{int(round(x))} {int(round(y))} {int(round(w))} {int(round(h))}",
    }


def make_entry(name, comp_type, data, bounds, remap=None):
    return {
        "version": 2,
        "componentData": {"version": 1, "name": name, "type": comp_type, "data": data},
        "handle remapping": {"version": 1, "map": remap if remap is not None else []},
        "bounds": bounds,
    }


def make_knob_overlay_def(bipolar=False):
    overlay_data = DupObj([
        ("version", 2),
        ("version", 1),
        ("actions", [
            {"version": 1, "onAction": "Focus Lost", "handler": "Focus Lost", "handleName": "Focus Lost", "additionalData": ""}
        ]),
        ("overlayType", "Knob With Header"),
        ("scaleType", "Linear"),
        ("polarityType", "Bipolar" if bipolar else "Unipolar"),
        ("showMinusSign", True),
        ("handleName", "Data"),
    ])
    return {
        "version": 2,
        "actions": [],
        "backgroundData": empty_bg(),
        "ignoreMousePresses": True,
        "disableCoarseDataWheel": False,
        "componentsData": [
            make_entry("overlay", "KnobOverlay", overlay_data,
                       make_bounds(0, 0, 1280, 800, focus="Yes", invalid="Show"))
        ],
    }


def make_knob_component_def(strip, frames, w, h, bipolar=False):
    overlay_name = "knob overlay bipolar" if bipolar else "knob overlay"
    return {
        "version": 2,
        "actions": [
            {"version": 1, "onAction": "Mouse Down",    "handler": "Q-Link",       "handleName": "Data", "additionalData": ""},
            {"version": 1, "onAction": "Double Click",  "handler": "Show Overlay", "handleName": "Data", "additionalData": overlay_name},
            {"version": 1, "onAction": "Enter Pressed", "handler": "Show Overlay", "handleName": "Data", "additionalData": overlay_name},
        ],
        "backgroundData": empty_bg(),
        "ignoreMousePresses": False,
        "disableCoarseDataWheel": False,
        "componentsData": [
            make_entry(
                "focus", "Focus",
                {"version": 1, "backgroundColour": "14d6662a", "outlineColour": "ffd6662a",
                 "backgroundInset": 1.0, "outlineThickness": 1.5},
                make_bounds(0, 0, w, h, focus="No", invalid="Show", when="WhenFocussed"),
            ),
            make_entry(
                "knob", "Knob",
                {"version": 3, "knobType": "FilmStrip", "filmStrip": strip,
                 "numFrames": frames, "invert": False, "dragOrientation": "Vertical",
                 "handleName": "Data"},
                make_bounds(0, 0, w, h, focus="No", invalid="Show"),
            ),
        ],
    }


def make_qlink_dict(cols_top_to_bottom):
    slots = [
        [13, 9, 5, 1],
        [14, 10, 6, 2],
        [15, 11, 7, 3],
        [16, 12, 8, 4],
    ]
    out = {}
    for col_idx, params in enumerate(cols_top_to_bottom):
        for row_idx, pidx in enumerate(params):
            out[f"Q-Link {slots[col_idx][row_idx]}"] = pidx
    return {f"Q-Link {i}": out.get(f"Q-Link {i}", -1) for i in range(1, 17)}


def build_plugin_tui(tabs_spec, repl_rows):
    local_defs = [
        {"key": "knob overlay",         "value": make_knob_overlay_def(bipolar=False)},
        {"key": "knob overlay bipolar", "value": make_knob_overlay_def(bipolar=True)},
    ]
    seen = {}

    def ctrl_type(k):
        key = (k["strip"], k["frames"], k["w"], k["h"], bool(k.get("bipolar", False)))
        if key not in seen:
            tn = f"c_{os.path.splitext(k['strip'])[0]}_{k['w']}x{k['h']}_{'bi' if key[4] else 'uni'}"
            seen[key] = tn
            local_defs.append({
                "key": tn,
                "value": make_knob_component_def(k["strip"], k["frames"], k["w"], k["h"], bipolar=key[4]),
            })
        return seen[key]

    tabs = []
    for tab_name, fn_key_idx, fn_sub_idx, bg_file, spec in tabs_spec:
        comps = [
            make_entry("bg", "Image",
                       {"version": 2, "imageType": "Regular", "colour": "0", "image": bg_file},
                       make_bounds(0, 0, 1280, 628, focus="No", invalid="Show"))
        ]
        for m in spec.get("meters", []):
            comps.append(make_entry(
                m["id"], "Image",
                {"version": 2, "imageType": "FilmStrip", "colour": "0",
                 "image": m["strip"], "numFrames": m["frames"],
                 "handleName": f"Parameter {m['param']}"},
                make_bounds(m["cx"] - m["w"] / 2, m["cy"] - m["h"] / 2, m["w"], m["h"], focus="No", invalid="Show"),
            ))
        for l in spec.get("leds", []):
            comps.append(make_entry(
                l["id"], "Image",
                {"version": 2, "imageType": "FilmStrip", "colour": "0",
                 "image": l["strip"], "numFrames": l["frames"],
                 "handleName": f"Parameter {l['param']}"},
                make_bounds(l["cx"] - l["w"] / 2, l["cy"] - l["h"] / 2, l["w"], l["h"], focus="No", invalid="Show"),
            ))
        for lb in spec.get("labels", []):
            comps.append(make_entry(
                lb["id"], "Label",
                {
                    "version": 1,
                    "textStyle": {
                        "version": 1,
                        "font": {"version": 1, "name": "Titillium Web", "style": "SemiBold", "height": float(lb["size"])},
                        "colour": lb["color"],
                        "justification": "horizontallyCentred verticallyCentred",
                        "case": "Original",
                    },
                    "type": "Value",
                    "handleName": f"Parameter {lb['param']}",
                },
                make_bounds(lb["x"], lb["y"], lb["w"], lb["h"], focus="No", invalid="Show"),
            ))
        for k in spec.get("controls", []):
            cw, ch = k["w"], k["h"]
            comps.append(make_entry(
                k["id"], ctrl_type(k),
                {"version": 1, "handleName": "Data"},
                make_bounds(k["cx"] - cw / 2, k["cy"] - ch / 2, cw, ch, focus="Yes", invalid="Hide"),
                remap=[{"key": "Data", "value": f"Parameter {k['param']}"}],
            ))

        tabs.append({
            "version": 1,
            "tabName": tab_name,
            "fnKeyIndex": fn_key_idx,
            "fnKeySubIndex": fn_sub_idx,
            "componentDefinition": {
                "version": 2,
                "actions": [],
                "backgroundData": {"version": 1, "focussed": {"version": 1, "colour": "ff171a20", "image": ""}, "unfocussed": {"version": 1, "colour": "ff171a20", "image": ""}},
                "ignoreMousePresses": False,
                "disableCoarseDataWheel": False,
                "componentsData": comps,
            },
            "qlinkBoundsData": [],
        })

    return {
        "pageData": {
            "version": 1,
            "componentDefinitions": {
                "version": 2,
                "importFiles": [],
                "localComponentDefinitions": local_defs,
            },
            "replacementStrings": [{"key": f"Parameter {p}", "value": v} for p, v in repl_rows],
            "info": {"version": 1, "type": "CompleteDescription"},
            "tabs": tabs,
        }
    }


def main():
    with open(MANIFEST, "r", encoding="utf-8") as fh:
        m = json.load(fh)

    # ── 1. Vocoder TUI.json + Q-Links.json ──
    voc_repl = [
        (2,  ["Auto", "External", "Internal", "Both"]),
        (3,  ["Bus 1", "Bus 2", "Bus 3", "Bus 4"]),
        (4,  ["8", "12", "16", "20"]),
        (16, ["Saw Stack", "VP Strings", "Chord Maj", "Chord Min", "Robot"]),
        (17, ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"]),
        (18, ["-2", "-1", "0", "+1", "+2"]),
    ]
    voc_tui = build_plugin_tui([
        ("Voxman",  0, 0, "bg_vocoder.png", m["vocoder"]["page1"]),
        ("VOC CAR", 0, 1, "bg_vocoder.png", m["vocoder"]["page1"]),
        ("CARRIER", 1, 0, "bg_carrier.png", m["vocoder"]["page2"]),
    ], voc_repl)

    voc_qlinks = {
        "version": 4,
        "info": {"version": 1, "type": "CompleteDescription"},
        "Screen Mode Q-Links": {
            "version": 4,
            "map": [
                {
                    "Tab": 1, "SubTab": 1, "Bank Direction": "Column",
                    "Q-Links": make_qlink_dict([
                        [2, 3, 11, 12],   # Source, Bus, Mod Drive, Auto Level
                        [4, 5, 6, 7],     # Bands, Formant, Focus/Q, Tilt
                        [8, 9, 10, 13],   # Attack, Release, Sibilance, Mod Gate
                        [14, 15, 1, 0],   # Stereo, Ensemble, Wet/Dry, Output
                    ]),
                },
                {
                    "Tab": 1, "SubTab": 2, "Bank Direction": "Column",
                    "Q-Links": make_qlink_dict([
                        [16, 17, 18, 19], # Mode, Root, Octave, Detune
                        [20, 21, 22, 23], # Brightness, Int Level, Car Drive, Vocal Air
                        [24, 25, 5, 10],  # Lo Cut, Hi Cut, Formant, Sibilance
                        [14, 15, 1, 0],   # Stereo, Ensemble, Wet/Dry, Output
                    ]),
                },
                {
                    "Tab": 2, "SubTab": 1, "Bank Direction": "Column",
                    "Q-Links": make_qlink_dict([
                        [16, 17, 18, 19], # Mode, Root, Octave, Detune
                        [20, 21, 22, 23], # Brightness, Int Level, Car Drive, Vocal Air
                        [24, 25, 5, 10],  # Lo Cut, Hi Cut, Formant, Sibilance
                        [14, 15, 1, 0],   # Stereo, Ensemble, Wet/Dry, Output
                    ]),
                },
            ],
        },
        "Program Mode Q-Links": {
            "Q-Link 1": 1,   # Wet/Dry
            "Q-Link 2": 5,   # Formant
            "Q-Link 3": 6,   # Focus/Q
            "Q-Link 4": 10,  # Sibilance
            "Q-Link 5": 15,  # Ensemble
            "Q-Link 6": 7,   # Tilt
            "Q-Link 7": 8,   # Attack
            "Q-Link 8": 9,   # Release
            "Q-Link 9": 2,   # Source
            "Q-Link 10": 3,  # Send Bus
            "Q-Link 11": 4,  # Bands
            "Q-Link 12": 11, # Mod Drive
            "Q-Link 13": 16, # Int Carrier Mode
            "Q-Link 14": 17, # Root Note
            "Q-Link 15": 14, # Stereo
            "Q-Link 16": 0,  # Output
        },
    }

    with open(os.path.join(VOC_SKIN, "TUI.json"), "w", encoding="utf-8") as fh:
        fh.write(dump_mpc_json(voc_tui) + "\n")
    with open(os.path.join(VOC_SKIN, "Q-Links.json"), "w", encoding="utf-8") as fh:
        fh.write(dump_mpc_json(voc_qlinks) + "\n")

    # ── 2. Carrier Send TUI.json + Q-Links.json ──
    send_repl = [
        (1, ["Bus 1", "Bus 2", "Bus 3", "Bus 4"]),
        (2, ["Thru", "Mute"]),
    ]
    send_tui = build_plugin_tui([
        ("Voxboy", 0, 0, "bg_send.png", m["carrier_send"]["page1"]),
    ], send_repl)

    send_qlinks = {
        "version": 4,
        "info": {"version": 1, "type": "CompleteDescription"},
        "Screen Mode Q-Links": {
            "version": 4,
            "map": [
                {
                    "Tab": 1, "SubTab": 1, "Bank Direction": "Column",
                    "Q-Links": make_qlink_dict([
                        [1, 2, 0, 3],     # Send Bus, Track Out (Thru/Mute), Send Gain, Brighten
                        [4, -1, -1, -1],  # Harmonics
                        [-1, -1, -1, -1],
                        [-1, -1, -1, -1],
                    ]),
                }
            ],
        },
        "Program Mode Q-Links": {
            "Q-Link 1": 1,
            "Q-Link 2": 2,
            "Q-Link 3": 0,
            "Q-Link 4": 3,
            "Q-Link 5": 4,
            **{f"Q-Link {i}": -1 for i in range(6, 17)},
        },
    }

    with open(os.path.join(SEND_SKIN, "TUI.json"), "w", encoding="utf-8") as fh:
        fh.write(dump_mpc_json(send_tui) + "\n")
    with open(os.path.join(SEND_SKIN, "Q-Links.json"), "w", encoding="utf-8") as fh:
        fh.write(dump_mpc_json(send_qlinks) + "\n")

    print("Wrote TUI.json and Q-Links.json for Vocoder & Carrier Send.")


if __name__ == "__main__":
    main()

import json, os, struct, sys
from tkinter import filedialog, Tk

SECTOR = 0x800
SPRITE_DATA_TYPE = 0x2
BASE_CLUT = 0x18

def export_arc_sprites(arc_path, out_dir):
    blob = open(arc_path, "rb").read()
    count, _ = struct.unpack_from("<II", blob, 0)
    off = SECTOR
    sprite_data = None
    for i in range(count):
        tid, sz = struct.unpack_from("<II", blob, 8 + i * 8)
        if tid == SPRITE_DATA_TYPE:
            sprite_data = blob[off : off + sz]
            break
        off += ((sz + SECTOR - 1) // SECTOR) * SECTOR

    if not sprite_data:
        print("No Type 0x2 sprite data found in", arc_path)
        return

    bank_ptrs = list(struct.unpack_from("<14I", sprite_data, 0))
    valid_ptrs = sorted(set(p for p in bank_ptrs if 56 <= p < len(sprite_data)))
    frames, quads = [], []

    for b_idx, b_start in enumerate(bank_ptrs):
        if b_start < 56 or b_start >= len(sprite_data):
            continue
        next_s = [p for p in valid_ptrs if p > b_start]
        b_end = next_s[0] if next_s else len(sprite_data)
        first_q_rel = b_end - b_start
        pos, raw_frames = b_start, []
        while pos + 4 <= b_start + first_q_rel:
            q_off, q_cnt, f_flags = struct.unpack_from("<HBB", sprite_data, pos)
            if q_cnt == 0 or b_start + q_off + q_cnt * 8 > b_end:
                break
            first_q_rel = min(first_q_rel, q_off)
            raw_frames.append((q_off, q_cnt, f_flags))
            pos += 4

        for f_idx, (q_off, q_cnt, f_flags) in enumerate(raw_frames):
            first_q = len(quads)
            q_pos = b_start + q_off
            for _ in range(q_cnt):
                u, v, w, h, ox, oy = struct.unpack_from("<BBBBbb", sprite_data, q_pos)
                attr = struct.unpack_from("<H", sprite_data, q_pos + 6)[0]
                quads.append({
                    "u": u, "v": v, "w": w, "h": h, "off_x": ox, "off_y": oy,
                    "clut": attr & 0x0F, "atlas": (attr >> 4) & 0x03,
                    "flip_x": (attr >> 6) & 1, "flip_y": (attr >> 7) & 1
                })
                q_pos += 8
            frames.append({"bank": b_idx, "frame": f_idx, "first_quad": first_q, "count": len(quads) - first_q, "flags": f_flags})

    stem = os.path.splitext(os.path.basename(arc_path))[0].lower()
    json_path = os.path.join(out_dir, f"{stem}_sprites.json")
    h_path = os.path.join(out_dir, f"{stem}_sprites.h")
    json.dump({"base_clut": BASE_CLUT, "frames": frames, "quads": quads}, open(json_path, "w"), indent=2)

    with open(h_path, "w") as f:
        f.write(f"#pragma once\n#include <stdint.h>\n#define {stem.upper()}_BASE_CLUT 0x{BASE_CLUT:02X}\n\n")
        f.write("typedef struct { uint8_t u, v, w, h; int8_t off_x, off_y; uint8_t clut, atlas, flip_x, flip_y; } mmx4_quad_t;\n")
        f.write("typedef struct { uint8_t bank, frame; uint16_t first_quad, count; uint8_t flags; } mmx4_frame_t;\n\n")
        f.write(f"static const mmx4_quad_t {stem}_quads[{len(quads)}] = {{\n")
        for q in quads:
            f.write(f"  {{{q['u']},{q['v']},{q['w']},{q['h']},{q['off_x']},{q['off_y']},{q['clut']},{q['atlas']},{q['flip_x']},{q['flip_y']}}},\n")
        f.write(f"}};\n\nstatic const mmx4_frame_t {stem}_frames[{len(frames)}] = {{\n")
        for fr in frames:
            f.write(f"  {{{fr['bank']},{fr['frame']},{fr['first_quad']},{fr['count']},{fr['flags']}}},\n")
        f.write("};\n")
    print(f"Exported {len(frames)} frames & {len(quads)} quads -> {h_path}")

root = Tk(); root.withdraw()
arc = filedialog.askopenfilename(title="Select ARC file", filetypes=[("ARC", "*.ARC *.arc")])
if arc:
    out = filedialog.askdirectory(title="Select your n64_exported_sprites folder")
    if out:
        export_n64_assets(arc, out)

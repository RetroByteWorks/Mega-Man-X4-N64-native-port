import os, struct
from tkinter import filedialog, messagebox, Tk

SECTOR = 0x800
root = Tk(); root.withdraw()
arc = filedialog.askopenfilename(title="Select PL00_U.ARC", filetypes=[("ARC", "*.ARC *.arc")])
if arc:
    out = filedialog.askdirectory(title="Select n64_exported_sprites folder")
    if out:
        blob = open(arc, "rb").read()
        count, _ = struct.unpack_from("<II", blob, 0)
        off = SECTOR
        clut_data = b""
        for i in range(count):
            tid, sz = struct.unpack_from("<II", blob, 8 + i * 8)
            if tid in (0x11, 0x9, 0x5) and len(blob[off:off+sz]) >= 512:
                clut_data = blob[off:off+sz]
                break
            off += ((sz + SECTOR - 1) // SECTOR) * SECTOR

        n64_words = bytearray()
        for row in range(len(clut_data) // 32):
            for col in range(16):
                w = struct.unpack_from("<H", clut_data, row * 32 + col * 2)[0]
                if col == 0 or w == 0:
                    n64_words.extend(b"\x00\x00")
                else:
                    r, g, b = w & 0x1F, (w >> 5) & 0x1F, (w >> 10) & 0x1F
                    n64_words.extend(struct.pack(">H", (r << 11) | (g << 6) | (b << 1) | 1))

        dest = os.path.join(out, f"{os.path.splitext(os.path.basename(arc))[0].lower()}_clut.bin")
        open(dest, "wb").write(n64_words)
        messagebox.showinfo("Done", f"Saved {len(n64_words)} bytes -> {dest}")

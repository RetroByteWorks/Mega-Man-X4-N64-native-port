#!/usr/bin/env python3
"""X4 ARC Explorer + 4bpp texture/palette previewer.

Read-only ARC inspection. Preview support is intentionally limited to the
observed 256x256, low-nibble-first 4bpp texture and 16-color BGR555 palettes.
"""
from __future__ import annotations

import os
import struct
import tkinter as tk
from tkinter import ttk, filedialog, messagebox
from dataclasses import dataclass
import zlib

SECTOR = 0x800
TEXTURE_TYPE = 0x10007
PALETTE_TYPE = 0x9
IMAGE_W = 256
IMAGE_H = 256
PALETTE_BYTES = 32
PALETTE_COLORS = 16


@dataclass
class ArcEntry:
    index: int
    type_id: int
    size: int
    offset: int
    data: bytes


class ArcFormatError(Exception):
    pass


def parse_arc(path: str) -> list[ArcEntry]:
    with open(path, "rb") as f:
        blob = f.read()
    if len(blob) < SECTOR:
        raise ArcFormatError(f"File is smaller than the ARC header sector ({SECTOR} bytes).")
    count, declared_size = struct.unpack_from("<II", blob, 0)
    if declared_size != len(blob):
        raise ArcFormatError(
            f"Header size says {declared_size:,} bytes, but file is {len(blob):,} bytes. "
            "This reader currently supports little-endian ARC files."
        )
    if count < 1 or count > 4096:
        raise ArcFormatError(f"Unreasonable entry count: {count}.")
    if 8 + count * 8 > SECTOR:
        raise ArcFormatError("Entry table extends beyond the first 0x800-byte header sector.")
    entries = []
    offset = SECTOR
    for i in range(count):
        type_id, size = struct.unpack_from("<II", blob, 8 + i * 8)
        end = offset + size
        if end > len(blob):
            raise ArcFormatError(
                f"Entry {i} (type 0x{type_id:X}) runs past end of file "
                f"(offset 0x{offset:X}, size {size:,})."
            )
        entries.append(ArcEntry(i, type_id, size, offset, blob[offset:end]))
        offset += ((size + SECTOR - 1) // SECTOR) * SECTOR
    return entries


def ps1_bgr555_to_rgb(word: int) -> tuple[int, int, int]:
    # PS1 16-bit color: RRRRRGGGGGBBBBB in bit significance order,
    # with the low five bits holding red in the common little-endian CLUT form.
    r = word & 0x1F
    g = (word >> 5) & 0x1F
    b = (word >> 10) & 0x1F
    return (r * 255 // 31, g * 255 // 31, b * 255 // 31)


def decode_palette_table(data: bytes) -> list[list[tuple[int, int, int]]]:
    if len(data) % PALETTE_BYTES:
        raise ValueError(
            f"Palette entry size ({len(data):,}) is not divisible by 32 bytes."
        )
    palettes = []
    for start in range(0, len(data), PALETTE_BYTES):
        palette = []
        for i in range(PALETTE_COLORS):
            word = struct.unpack_from("<H", data, start + i * 2)[0]
            palette.append(ps1_bgr555_to_rgb(word & 0x7FFF))
        palettes.append(palette)
    return palettes


def decode_4bpp(data: bytes) -> list[int]:
    expected = IMAGE_W * IMAGE_H // 2
    if len(data) != expected:
        raise ValueError(
            f"Expected {expected:,} bytes for a {IMAGE_W}x{IMAGE_H} 4bpp image; "
            f"selected entry has {len(data):,} bytes."
        )
    pixels = []
    for value in data:
        pixels.append(value & 0x0F)
        pixels.append((value >> 4) & 0x0F)
    return pixels


def make_ppm(pixels: list[int], palette: list[tuple[int, int, int]]) -> bytes:
    rgb = bytearray()
    for index in pixels:
        rgb.extend(palette[index])
    return f"P6\n{IMAGE_W} {IMAGE_H}\n255\n".encode("ascii") + bytes(rgb)


def write_png(path: str, pixels: list[int], palette: list[tuple[int, int, int]]) -> None:
    raw = bytearray()
    for y in range(IMAGE_H):
        raw.append(0)  # PNG filter: None
        row_start = y * IMAGE_W
        for index in pixels[row_start:row_start + IMAGE_W]:
            raw.extend(palette[index])

    def chunk(kind: bytes, payload: bytes) -> bytes:
        body = kind + payload
        return struct.pack(">I", len(payload)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)

    png = (
        b"\x89PNG\r\n\x1a\n"
        + chunk(b"IHDR", struct.pack(">IIBBBBB", IMAGE_W, IMAGE_H, 8, 2, 0, 0, 0))
        + chunk(b"IDAT", zlib.compress(bytes(raw), 9))
        + chunk(b"IEND", b"")
    )
    with open(path, "wb") as f:
        f.write(png)


class App(tk.Tk):
    def __init__(self):
        super().__init__()
        self.title("X4 ARC Explorer")
        self.geometry("1000x700")
        self.minsize(760, 520)
        self.arc_path: str | None = None
        self.entries: list[ArcEntry] = []
        self.texture_entry: ArcEntry | None = None
        self.palette_entry: ArcEntry | None = None
        self.pixels: list[int] | None = None
        self.palettes: list[list[tuple[int, int, int]]] = []
        self.preview_image = None
        self._build()

    def _build(self):
        top = ttk.Frame(self, padding=10)
        top.pack(fill="x")
        ttk.Button(top, text="Open ARC...", command=self.open_arc).pack(side="left")
        ttk.Button(top, text="Export Selected...", command=self.export_selected).pack(side="left", padx=(8, 0))
        ttk.Button(top, text="Export All...", command=self.export_all).pack(side="left", padx=(8, 0))
        self.file_label = ttk.Label(top, text="No archive loaded")
        self.file_label.pack(side="left", padx=14)

        body = ttk.Panedwindow(self, orient="horizontal")
        body.pack(fill="both", expand=True, padx=10, pady=(0, 8))

        left = ttk.Frame(body)
        right = ttk.Frame(body, padding=(10, 0, 0, 0))
        body.add(left, weight=3)
        body.add(right, weight=2)

        cols = ("index", "type_hex", "type_dec", "size", "offset")
        self.tree = ttk.Treeview(left, columns=cols, show="headings", selectmode="extended", height=16)
        headings = [
            ("index", "Entry"), ("type_hex", "Type (hex)"),
            ("type_dec", "Type (decimal)"), ("size", "Size (bytes)"),
            ("offset", "Data offset")
        ]
        widths = [55, 100, 105, 115, 100]
        for (col, label), width in zip(headings, widths):
            self.tree.heading(col, text=label)
            self.tree.column(col, width=width, anchor="center")
        self.tree.pack(fill="both", expand=True)
        self.tree.bind("<<TreeviewSelect>>", self.selection_changed)

        ttk.Label(right, text="Texture / palette preview", font=("", 11, "bold")).pack(anchor="w")
        controls = ttk.Frame(right)
        controls.pack(fill="x", pady=(8, 4))
        ttk.Label(controls, text="Palette:").pack(side="left")
        self.palette_choice = tk.StringVar(value="0")
        self.palette_box = ttk.Combobox(
            controls, textvariable=self.palette_choice, state="readonly",
            width=8, values=["0"]
        )
        self.palette_box.pack(side="left", padx=6)
        self.palette_box.bind("<<ComboboxSelected>>", self.update_preview)
        ttk.Button(controls, text="Export PNG...", command=self.export_png).pack(side="right")

        self.preview = tk.Label(right, text="Open an ARC containing entries\n0x10007 and 0x9",
                                background="#242424", foreground="white",
                                width=34, height=24, compound="center")
        self.preview.pack(fill="both", expand=True, pady=(4, 6))
        self.preview_info = ttk.Label(right, text="Expected: 256x256 4bpp texture + 77 palettes")
        self.preview_info.pack(anchor="w")

        self.status = ttk.Label(self, text="Open a Mega Man X4 .ARC file to inspect its entries.", padding=(10, 4))
        self.status.pack(fill="x")

    def open_arc(self):
        path = filedialog.askopenfilename(
            title="Open ARC archive",
            filetypes=[("ARC files", "*.ARC *.arc"), ("All files", "*.*")]
        )
        if not path:
            return
        try:
            entries = parse_arc(path)
        except Exception as exc:
            messagebox.showerror("Could not read ARC", str(exc))
            return
        self.arc_path, self.entries = path, entries
        self.file_label.config(text=os.path.basename(path))
        for item in self.tree.get_children():
            self.tree.delete(item)
        for e in entries:
            self.tree.insert(
                "", "end", iid=str(e.index),
                values=(e.index, f"0x{e.type_id:X}", e.type_id, f"{e.size:,}", f"0x{e.offset:X}")
            )
        self.load_preview_candidates()
        self.status.config(
            text=f"Loaded {len(entries)} entries • {os.path.getsize(path):,} bytes • Original archive is read-only."
        )

    def load_preview_candidates(self):
        self.texture_entry = next((e for e in self.entries if e.type_id == TEXTURE_TYPE and e.size == 32768), None)
        self.palette_entry = next((e for e in self.entries if e.type_id == PALETTE_TYPE), None)
        self.pixels = None
        self.palettes = []
        if not self.texture_entry or not self.palette_entry:
            self.preview.configure(image="", text="Could not auto-detect both entries:\n0x10007 texture and 0x9 palette")
            self.preview.image = None
            self.preview_info.config(text="Required entries not found in this archive.")
            return
        try:
            self.pixels = decode_4bpp(self.texture_entry.data)
            self.palettes = decode_palette_table(self.palette_entry.data)
        except Exception as exc:
            self.preview.configure(image="", text=f"Preview unavailable:\n{exc}")
            self.preview.image = None
            self.preview_info.config(text="Entry data was found, but did not match the expected layout.")
            return
        values = [str(i) for i in range(len(self.palettes))]
        self.palette_box.configure(values=values)
        self.palette_choice.set("0")
        self.update_preview()
        self.preview_info.config(
            text=f"Texture entry {self.texture_entry.index} • {IMAGE_W}x{IMAGE_H} 4bpp • "
                 f"{len(self.palettes)} palettes ({len(self.palettes) * 16} colors)"
        )

    def update_preview(self, _event=None):
        if self.pixels is None or not self.palettes:
            return
        index = int(self.palette_choice.get() or "0")
        ppm = make_ppm(self.pixels, self.palettes[index])
        try:
            image = tk.PhotoImage(data=ppm, format="PPM")
            # Scale up by 2 for easier inspection.
            image = image.zoom(2, 2)
            self.preview.configure(image=image, text="")
            self.preview.image = image
            self.preview_image = image
            self.status.config(text=f"Previewing palette {index} • source texture entry 0x{self.texture_entry.type_id:X}")
        except tk.TclError as exc:
            self.preview.configure(image="", text=f"Could not render preview:\n{exc}")
            self.preview.image = None

    def selection_changed(self, _event=None):
        selected = self.tree.selection()
        if selected:
            e = self.entries[int(selected[0])]
            self.status.config(
                text=f"Entry {e.index} • Type 0x{e.type_id:X} ({e.type_id}) • "
                     f"{e.size:,} bytes • Offset 0x{e.offset:X}"
            )

    def export_selected(self):
        if not self.arc_path or not self.tree.selection():
            messagebox.showinfo("Select an entry", "Open an ARC and select one or more entries first.")
            return
        folder = filedialog.askdirectory(title="Choose export folder")
        if not folder:
            return
        selected = self.tree.selection()
        for iid in selected:
            e = self.entries[int(iid)]
            name = f"entry_{e.index:02d}_type_{e.type_id:08X}.bin"
            with open(os.path.join(folder, name), "wb") as f:
                f.write(e.data)
        self.status.config(text=f"Exported {len(selected)} selected entr(y/ies) to {folder}")

    def export_all(self):
        if not self.arc_path:
            messagebox.showinfo("No archive", "Open an ARC file first.")
            return
        folder = filedialog.askdirectory(title="Choose export folder")
        if not folder:
            return
        for e in self.entries:
            name = f"entry_{e.index:02d}_type_{e.type_id:08X}.bin"
            with open(os.path.join(folder, name), "wb") as f:
                f.write(e.data)
        self.status.config(text=f"Exported all {len(self.entries)} entries to {folder}")

    def export_png(self):
        if self.pixels is None or not self.palettes:
            messagebox.showinfo("No preview", "Open an ARC with the expected texture and palette entries first.")
            return
        index = int(self.palette_choice.get() or "0")
        path = filedialog.asksaveasfilename(
            title="Export indexed texture as PNG",
            defaultextension=".png",
            initialfile=f"PL00_texture_palette_{index:02d}.png",
            filetypes=[("PNG image", "*.png")]
        )
        if not path:
            return
        try:
            write_png(path, self.pixels, self.palettes[index])
        except Exception as exc:
            messagebox.showerror("PNG export failed", str(exc))
            return
        self.status.config(text=f"Exported PNG using palette {index}: {path}")
        messagebox.showinfo("PNG exported", f"Saved image:\n{path}")


if __name__ == "__main__":
    App().mainloop()

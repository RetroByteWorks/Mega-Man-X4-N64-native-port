#!/usr/bin/env python3
"""X4 Level Debugger.

The application is a read-only archive inspector with an explicitly
experimental tilemap diagnostic.  It does not claim to reconstruct a level,
assign original palette banks, or alter the source ARC.

The parser and small decoding helpers below are independent copies of the
corresponding, read-only functionality in ``x4_arc_explorer_clut_scanner``.
The original module has a main guard, so importing it would not launch its
GUI, but keeping these pieces local makes this application standalone and
keeps future tilemap work isolated from the existing Explorer.
"""
from __future__ import annotations

import base64
import os
import struct
import sys
import threading
import traceback
from dataclasses import dataclass
from pathlib import Path
from typing import Any


SECTOR = 0x800
PALETTE_BYTES = 32
PALETTE_COLORS = 16

# Known resource hints observed in X4 stage archives.  These are deliberately
# not treated as universal format proofs.
TYPE_STAGE_GRAPHICS = 0x10000
TYPE_ADDITIONAL_GRAPHICS = 0x10102
TYPE_CHUNK_OFFSETS = 0xC
TYPE_TILEMAP = 0x0
TYPE_TILE_DESCRIPTORS = 0x1
TYPE_AUX_LOOKUP = 0xB
TYPE_PALETTES = 0xD


class ArcFormatError(Exception):
    """Raised when an ARC cannot be safely read by this inspector."""


@dataclass(frozen=True)
class ArcEntry:
    index: int
    type_id: int
    size: int
    offset: int
    data: bytes


@dataclass(frozen=True)
class ResourceDetection:
    category: str
    confidence: str
    explanation: str

    @property
    def display(self) -> str:
        return f"{self.category} ({self.confidence})"


@dataclass(frozen=True)
class TilemapCell:
    """One logical map cell with all uncertain fields retained verbatim."""

    map_index: int
    row: int
    column: int
    entry5_value: int
    logical_id: int
    entry5_flags: int
    descriptor_value: int | None
    source_reference: int | None
    entry7_low_field: int | None
    logical_id_valid: bool
    source_reference_valid: bool


@dataclass
class TilemapReconstruction:
    """Experimental Entry 5 -> Entry 7 -> Entry 0 relationship model."""

    width: int
    height: int
    cells: list[TilemapCell]
    graphics_entry_index: int
    tile_bytes: int
    source_tile_capacity: int
    invalid_logical_cells: list[TilemapCell]
    invalid_source_cells: list[TilemapCell]

    @property
    def cell_count(self) -> int:
        return len(self.cells)

    @property
    def image_width(self) -> int:
        return self.width * 8

    @property
    def image_height(self) -> int:
        return self.height * 8

    def cell_at(self, row: int, column: int) -> TilemapCell | None:
        if row < 0 or column < 0 or column >= self.width:
            return None
        index = row * self.width + column
        if index >= len(self.cells):
            return None
        return self.cells[index]

    def diagnostic_pixels(self, graphics_data: bytes) -> bytearray:
        """Render source tiles as neutral 4bpp indices, without palette mapping.

        Invalid references are rendered as a grayscale checkerboard so they
        cannot be mistaken for silently clamped tiles.  No Entry 5 flags or
        Entry 7 low-field bits are interpreted here.
        """
        pixels = bytearray(self.image_width * self.image_height)
        for cell in self.cells:
            left = cell.column * 8
            top = cell.row * 8
            if cell.source_reference_valid and cell.source_reference is not None:
                start = cell.source_reference * self.tile_bytes
                tile = graphics_data[start:start + self.tile_bytes]
                try:
                    tile_pixels = decode_low_nibble_4bpp(tile, 8, 8, 4)
                except ValueError:
                    tile_pixels = []
            else:
                tile_pixels = []

            for tile_y in range(8):
                destination = (top + tile_y) * self.image_width + left
                if len(tile_pixels) == 64:
                    pixels[destination:destination + 8] = bytes(
                        tile_pixels[tile_y * 8:(tile_y + 1) * 8]
                    )
                else:
                    # Diagnostic-only invalid marker; this is not a clamp.
                    pixels[destination:destination + 8] = bytes(
                        15 if (tile_x + tile_y) % 2 else 1 for tile_x in range(8)
                    )
        return pixels


def parse_arc(path: str | os.PathLike[str]) -> list[ArcEntry]:
    """Read an ARC without modifying it or retaining a writable file handle."""
    with open(path, "rb") as stream:
        blob = stream.read()

    if len(blob) < SECTOR:
        raise ArcFormatError(
            f"File is smaller than the ARC header sector ({SECTOR} bytes)."
        )

    count, declared_size = struct.unpack_from("<II", blob, 0)
    if declared_size != len(blob):
        raise ArcFormatError(
            f"Header size says {declared_size:,} bytes, but file is "
            f"{len(blob):,} bytes."
        )
    if count < 1 or count > 4096:
        raise ArcFormatError(f"Unreasonable entry count: {count}.")
    if 8 + count * 8 > SECTOR:
        raise ArcFormatError("Entry table extends beyond the first 0x800-byte sector.")

    entries: list[ArcEntry] = []
    offset = SECTOR
    for index in range(count):
        type_id, size = struct.unpack_from("<II", blob, 8 + index * 8)
        end = offset + size
        if end > len(blob):
            raise ArcFormatError(
                f"Entry {index} (type 0x{type_id:X}) runs past the end of the file "
                f"(offset 0x{offset:X}, size {size:,})."
            )
        entries.append(ArcEntry(index, type_id, size, offset, blob[offset:end]))
        offset += ((size + SECTOR - 1) // SECTOR) * SECTOR
    return entries


def ps1_bgr555_to_rgb(word: int) -> tuple[int, int, int]:
    """Decode the little-endian PS1 BGR555/CLUT word convention in the Explorer."""
    red = word & 0x1F
    green = (word >> 5) & 0x1F
    blue = (word >> 10) & 0x1F
    return red * 255 // 31, green * 255 // 31, blue * 255 // 31


def decode_palette_table(data: bytes) -> list[list[tuple[int, int, int]]]:
    """Decode complete 16-color, 32-byte PS1 palette banks."""
    if len(data) % PALETTE_BYTES:
        raise ValueError("Palette payload is not a whole number of 32-byte banks.")
    result: list[list[tuple[int, int, int]]] = []
    for start in range(0, len(data), PALETTE_BYTES):
        bank = []
        for color_index in range(PALETTE_COLORS):
            word = struct.unpack_from("<H", data, start + color_index * 2)[0]
            bank.append(ps1_bgr555_to_rgb(word & 0x7FFF))
        result.append(bank)
    return result


def decode_low_nibble_4bpp(
    data: bytes, width: int, height: int, row_stride: int
) -> list[int]:
    """Decode the tested low-nibble-first packed 4bpp byte order.

    ``row_stride`` is in source bytes.  For the observed 0x10000 resource,
    256 source bytes produce 512 decoded pixels per row.  This helper does
    not infer a tilemap or a palette assignment.
    """
    if width != row_stride * 2:
        raise ValueError("This packed 4bpp helper expects width == row_stride * 2.")
    required = row_stride * height
    if len(data) < required:
        raise ValueError(f"Need {required:,} bytes, found {len(data):,}.")
    pixels: list[int] = []
    for row in range(height):
        row_data = data[row * row_stride:(row + 1) * row_stride]
        for value in row_data:
            pixels.extend((value & 0x0F, (value >> 4) & 0x0F))
    return pixels


def _find_entry(entries: list[ArcEntry], type_id: int) -> ArcEntry | None:
    return next((entry for entry in entries if entry.type_id == type_id), None)


def reconstruct_tilemap(
    entries: list[ArcEntry], width: int = 256
) -> TilemapReconstruction:
    """Build the experimental Entry 5 -> Entry 7 -> Entry 0 mapping.

    The width is configurable because 256 columns is an inferred layout, not
    a confirmed file-format field.  This function deliberately raises for
    malformed input and records invalid references instead of clamping them.
    """
    if width <= 0:
        raise ValueError("Tilemap width must be positive.")

    map_entry = _find_entry(entries, TYPE_TILEMAP)
    descriptor_entry = _find_entry(entries, TYPE_TILE_DESCRIPTORS)
    graphics_entry = _find_entry(entries, TYPE_ADDITIONAL_GRAPHICS)
    if map_entry is None:
        raise ValueError("No type 0x0 logical tilemap candidate is present.")
    if descriptor_entry is None:
        raise ValueError("No type 0x1 logical tile descriptor entry is present.")
    if graphics_entry is None:
        raise ValueError("No type 0x10102 source graphics entry is present.")
    if len(map_entry.data) % 2:
        raise ValueError("The type 0x0 tilemap candidate is not uint16-aligned.")
    if len(descriptor_entry.data) % 4:
        raise ValueError("The type 0x1 descriptor entry is not uint32-aligned.")
    if len(graphics_entry.data) % 32:
        raise ValueError(
            "The type 0x10102 graphics payload is not an integral number of 8x8 4bpp tiles."
        )

    map_values = [value[0] for value in struct.iter_unpack("<H", map_entry.data)]
    descriptors = [value[0] for value in struct.iter_unpack("<I", descriptor_entry.data)]
    source_tile_capacity = len(graphics_entry.data) // 32
    height = (len(map_values) + width - 1) // width
    cells: list[TilemapCell] = []
    invalid_logical_cells: list[TilemapCell] = []
    invalid_source_cells: list[TilemapCell] = []

    for map_index, entry5_value in enumerate(map_values):
        row, column = divmod(map_index, width)
        logical_id = entry5_value & 0x1FFF
        entry5_flags = entry5_value & 0xE000
        logical_valid = logical_id < len(descriptors)
        descriptor_value: int | None = descriptors[logical_id] if logical_valid else None
        source_reference = descriptor_value >> 16 if descriptor_value is not None else None
        low_field = descriptor_value & 0xFFFF if descriptor_value is not None else None
        source_valid = source_reference is not None and source_reference < source_tile_capacity
        cell = TilemapCell(
            map_index=map_index,
            row=row,
            column=column,
            entry5_value=entry5_value,
            logical_id=logical_id,
            entry5_flags=entry5_flags,
            descriptor_value=descriptor_value,
            source_reference=source_reference,
            entry7_low_field=low_field,
            logical_id_valid=logical_valid,
            source_reference_valid=source_valid,
        )
        cells.append(cell)
        if not logical_valid:
            invalid_logical_cells.append(cell)
        elif not source_valid:
            invalid_source_cells.append(cell)

    return TilemapReconstruction(
        width=width,
        height=height,
        cells=cells,
        graphics_entry_index=graphics_entry.index,
        tile_bytes=32,
        source_tile_capacity=source_tile_capacity,
        invalid_logical_cells=invalid_logical_cells,
        invalid_source_cells=invalid_source_cells,
    )


def make_ppm(
    pixels: list[int],
    palette: list[tuple[int, int, int]],
    width: int,
    height: int,
) -> bytes:
    """Build a small in-memory PPM for Tk's PhotoImage preview."""
    rgb = bytearray()
    for index in pixels:
        rgb.extend(palette[index % len(palette)])
    return f"P6\n{width} {height}\n255\n".encode("ascii") + bytes(rgb)


def pillow_status() -> str:
    """Return an informative Pillow/ImageTk availability summary.

    Pillow is not required for the Tk-native PPM path, but including its
    status in a render diagnostic makes environment problems distinguishable
    from Tk image-format problems.
    """
    try:
        import PIL
    except Exception as exc:  # pragma: no cover - depends on the host
        return f"Pillow unavailable ({type(exc).__name__}: {exc})"

    try:
        from PIL import ImageTk  # noqa: F401
    except Exception as exc:  # pragma: no cover - depends on the host
        return (
            f"Pillow {getattr(PIL, '__version__', 'unknown')} installed, "
            f"but ImageTk unavailable ({type(exc).__name__}: {exc})"
        )
    return f"Pillow {getattr(PIL, '__version__', 'unknown')} and ImageTk available"


def _u32_values(data: bytes) -> list[int]:
    return [value[0] for value in struct.iter_unpack("<I", data[: len(data) // 4 * 4])]


def _is_monotonic_offset_table(data: bytes, target_size: int | None = None) -> bool:
    values = _u32_values(data)
    if not values or len(values) * 4 != len(data):
        return False
    if any(value % 4 for value in values):
        return False
    if any(a > b for a, b in zip(values, values[1:])):
        return False
    return target_size is None or all(value <= target_size for value in values)


def detect_resource(entry: ArcEntry, entries: list[ArcEntry]) -> ResourceDetection:
    """Classify one entry using type and size, with cautious structural hints."""
    type_id = entry.type_id
    size = entry.size

    if type_id == TYPE_STAGE_GRAPHICS:
        if size > 0 and size % 0x100 == 0:
            rows = size // 0x100
            return ResourceDetection(
                "Packed 4bpp stage graphics",
                "Medium",
                f"type 0x10000 and a 256-byte row-stride-compatible payload "
                f"({rows} inferred rows); dimensions and tile use are not metadata-proven",
            )
        return ResourceDetection(
            "Stage graphics hint", "Low",
            "type 0x10000 is a graphics hint, but the size does not fit the observed row-stride pattern",
        )

    if type_id == TYPE_ADDITIONAL_GRAPHICS:
        return ResourceDetection(
            "Additional graphics resource", "Medium",
            "type 0x10102 matches the observed chunked graphics resource; internal roles are not decoded here",
        )

    if type_id == TYPE_CHUNK_OFFSETS:
        target = next((candidate.size for candidate in entries if candidate.type_id == TYPE_ADDITIONAL_GRAPHICS), None)
        if _is_monotonic_offset_table(entry.data, target):
            return ResourceDetection(
                "Possible graphics chunk-offset table", "Medium",
                "32-bit values are aligned and monotonic, consistent with offsets; chunk semantics remain unconfirmed",
            )
        return ResourceDetection(
            "Chunk-table candidate", "Low",
            "type 0xC is a known table hint, but this payload does not prove an offset table",
        )

    if type_id == TYPE_TILEMAP:
        if size and size % 2 == 0:
            return ResourceDetection(
                "Logical tilemap candidate", "Medium",
                "type 0x0 contains 16-bit-aligned data; tile dimensions and high-bit attributes remain hypotheses",
            )
        return ResourceDetection(
            "Tilemap hint", "Low",
            "type 0x0 is a tilemap hint, but the payload is not 16-bit aligned",
        )

    if type_id == TYPE_TILE_DESCRIPTORS:
        if size and size % 4 == 0:
            return ResourceDetection(
                "Logical tile descriptor table", "Medium",
                "type 0x1 contains 32-bit-aligned records; source references and low-field meaning are unresolved",
            )
        return ResourceDetection(
            "Tile descriptor hint", "Low",
            "type 0x1 is a descriptor hint, but the payload is not 32-bit aligned",
        )

    if type_id == TYPE_AUX_LOOKUP:
        values = _u32_values(entry.data)
        if len(values) == 64 and values == list(range(64)):
            return ResourceDetection(
                "64-entry auxiliary lookup table", "High",
                "type 0xB and exactly 64 sequential 32-bit values (0..63); lookup purpose is not established",
            )
        return ResourceDetection(
            "Auxiliary lookup candidate", "Medium",
            "type 0xB is a known auxiliary-table hint; exact record meaning is unresolved",
        )

    if type_id == TYPE_PALETTES:
        if size > 0 and size % PALETTE_BYTES == 0:
            return ResourceDetection(
                "PS1 palette-bank resource", "High",
                f"type 0xD and {size // PALETTE_BYTES} complete 32-byte BGR555 palette banks",
            )
        return ResourceDetection(
            "Palette resource hint", "Low",
            "type 0xD is a palette hint, but the payload is not a whole number of 32-byte banks",
        )

    return ResourceDetection("Unknown resource", "Low", "no recognized type-and-size pattern matched")


def detect_entries(entries: list[ArcEntry]) -> list[ResourceDetection]:
    return [detect_resource(entry, entries) for entry in entries]


def _load_tkinter() -> tuple[Any, Any, Any, Any]:
    """Load Tk only when the desktop application is actually requested."""
    try:
        import tkinter as tk
        from tkinter import filedialog, messagebox, ttk
    except ImportError as exc:  # pragma: no cover - platform dependent
        raise RuntimeError("Tkinter is required to run X4 Level Debugger.") from exc
    return tk, ttk, filedialog, messagebox


class X4LevelDebugger:
    """Tkinter shell around the read-only ARC/resource model."""

    def __init__(self) -> None:
        self.tk, self.ttk, self.filedialog, self.messagebox = _load_tkinter()
        self.root = self.tk.Tk()
        self.root.title("X4 Level Debugger")
        self.root.geometry("1280x760")
        self.root.minsize(980, 580)

        self.arc_path: Path | None = None
        self.entries: list[ArcEntry] = []
        self.detections: list[ResourceDetection] = []
        self.tilemap: TilemapReconstruction | None = None
        self._ui_thread_id = threading.get_ident()
        self._preview_image: Any = None
        self._tilemap_image: Any = None
        self._tilemap_base_image: Any = None

        self._build_widgets()

    def _build_widgets(self) -> None:
        tk, ttk = self.tk, self.ttk
        self.root.columnconfigure(0, weight=1)
        self.root.rowconfigure(1, weight=1)

        toolbar = ttk.Frame(self.root, padding=8)
        toolbar.grid(row=0, column=0, sticky="ew")
        toolbar.columnconfigure(1, weight=1)
        ttk.Button(toolbar, text="Open ARC", command=self.open_arc).grid(row=0, column=0, padx=(0, 10))
        self.path_var = tk.StringVar(value="No archive selected")
        ttk.Label(toolbar, textvariable=self.path_var, anchor="w").grid(row=0, column=1, sticky="ew")

        body = ttk.PanedWindow(self.root, orient="horizontal")
        body.grid(row=1, column=0, sticky="nsew", padx=8, pady=(0, 8))

        entries_frame = ttk.LabelFrame(body, text="ARC entries", padding=6)
        entries_frame.columnconfigure(0, weight=1)
        entries_frame.rowconfigure(0, weight=1)
        self.tree = ttk.Treeview(
            entries_frame,
            columns=("index", "type", "size", "offset", "detected"),
            show="headings",
            selectmode="browse",
        )
        headings = {
            "index": ("Index", 55),
            "type": ("Type ID", 90),
            "size": ("Size", 90),
            "offset": ("Archive offset", 110),
            "detected": ("Detected resource", 270),
        }
        for column, (heading, width) in headings.items():
            self.tree.heading(column, text=heading)
            self.tree.column(column, width=width, anchor="w")
        self.tree.grid(row=0, column=0, sticky="nsew")
        tree_scroll = ttk.Scrollbar(entries_frame, orient="vertical", command=self.tree.yview)
        tree_scroll.grid(row=0, column=1, sticky="ns")
        self.tree.configure(yscrollcommand=tree_scroll.set)
        self.tree.bind("<<TreeviewSelect>>", self._selection_changed)

        preview_notebook = ttk.Notebook(body)

        preview_frame = ttk.Frame(preview_notebook, padding=6)
        preview_frame.columnconfigure(0, weight=1)
        preview_frame.rowconfigure(0, weight=1)
        self.preview_canvas = tk.Canvas(preview_frame, background="#20242b", highlightthickness=0)
        self.preview_canvas.grid(row=0, column=0, sticky="nsew")
        preview_notebook.add(preview_frame, text="Resource Preview")

        tilemap_frame = ttk.Frame(preview_notebook, padding=6)
        tilemap_frame.columnconfigure(0, weight=1)
        tilemap_frame.rowconfigure(1, weight=1)
        tilemap_toolbar = ttk.Frame(tilemap_frame)
        tilemap_toolbar.grid(row=0, column=0, sticky="ew", pady=(0, 6))
        tilemap_toolbar.columnconfigure(7, weight=1)
        ttk.Label(tilemap_toolbar, text="Zoom:").grid(row=0, column=0, padx=(0, 4))
        self.tilemap_zoom_var = tk.StringVar(value="1x")
        zoom_box = ttk.Combobox(
            tilemap_toolbar,
            textvariable=self.tilemap_zoom_var,
            values=("1x", "2x", "4x"),
            state="readonly",
            width=5,
        )
        zoom_box.grid(row=0, column=1, padx=(0, 10))
        zoom_box.bind("<<ComboboxSelected>>", self._tilemap_zoom_changed)
        self.tilemap_grid_var = tk.BooleanVar(value=False)
        ttk.Checkbutton(
            tilemap_toolbar,
            text="Grid",
            variable=self.tilemap_grid_var,
            command=self._render_tilemap,
        ).grid(row=0, column=2, padx=(0, 10))
        ttk.Button(
            tilemap_toolbar,
            text="Rebuild",
            command=self._prepare_tilemap,
        ).grid(row=0, column=3, padx=(0, 10))
        ttk.Label(tilemap_toolbar, text="Columns:").grid(row=0, column=4, padx=(0, 4))
        self.tilemap_width_var = tk.StringVar(value="256")
        ttk.Spinbox(
            tilemap_toolbar,
            from_=1,
            to=4096,
            textvariable=self.tilemap_width_var,
            width=6,
        ).grid(row=0, column=5, padx=(0, 10))
        self.tilemap_status_var = tk.StringVar(
            value="Experimental indexed-color reconstruction; open a stage ARC."
        )
        ttk.Label(tilemap_toolbar, textvariable=self.tilemap_status_var, anchor="w").grid(
            row=0, column=7, sticky="ew"
        )

        tilemap_area = ttk.Frame(tilemap_frame)
        tilemap_area.grid(row=1, column=0, sticky="nsew")
        tilemap_area.columnconfigure(0, weight=1)
        tilemap_area.rowconfigure(0, weight=1)
        self.tilemap_canvas = tk.Canvas(tilemap_area, background="#20242b", highlightthickness=0)
        self.tilemap_canvas.grid(row=0, column=0, sticky="nsew")
        tilemap_xscroll = ttk.Scrollbar(tilemap_area, orient="horizontal", command=self.tilemap_canvas.xview)
        tilemap_xscroll.grid(row=1, column=0, sticky="ew")
        tilemap_yscroll = ttk.Scrollbar(tilemap_area, orient="vertical", command=self.tilemap_canvas.yview)
        tilemap_yscroll.grid(row=0, column=1, sticky="ns")
        self.tilemap_canvas.configure(
            xscrollcommand=tilemap_xscroll.set,
            yscrollcommand=tilemap_yscroll.set,
        )
        self.tilemap_canvas.bind("<Button-1>", self._tilemap_cell_clicked)

        self.tilemap_cell_var = tk.StringVar(
            value="Click a tilemap cell to inspect its raw Entry 5 and Entry 7 fields."
        )
        ttk.Label(
            tilemap_frame,
            textvariable=self.tilemap_cell_var,
            anchor="w",
            justify="left",
            wraplength=760,
        ).grid(row=2, column=0, sticky="ew", pady=(6, 0))
        preview_notebook.add(tilemap_frame, text="Tilemap Preview (Experimental)")

        info_frame = ttk.LabelFrame(body, text="Resource information", padding=6)
        info_frame.columnconfigure(0, weight=1)
        info_frame.rowconfigure(0, weight=1)
        self.info = tk.Text(info_frame, width=38, wrap="word", state="disabled")
        self.info.grid(row=0, column=0, sticky="nsew")
        info_scroll = ttk.Scrollbar(info_frame, orient="vertical", command=self.info.yview)
        info_scroll.grid(row=0, column=1, sticky="ns")
        self.info.configure(yscrollcommand=info_scroll.set)

        body.add(entries_frame, weight=4)
        body.add(preview_notebook, weight=5)
        body.add(info_frame, weight=3)

        self.status_var = tk.StringVar(value="Open an ARC to inspect its resources.")
        ttk.Label(self.root, textvariable=self.status_var, anchor="w", relief="sunken", padding=(6, 3)).grid(
            row=2, column=0, sticky="ew", padx=8, pady=(0, 8)
        )

    def run(self) -> None:
        self.root.mainloop()

    def _prepare_tilemap(self) -> None:
        """Build the model and validation summary without altering any bytes."""
        if not self.entries:
            self.tilemap = None
            self.tilemap_status_var.set("Experimental view: open a stage ARC first.")
            self._render_tilemap()
            return
        try:
            width = int(self.tilemap_width_var.get())
            self.tilemap = reconstruct_tilemap(self.entries, width=width)
        except ValueError as exc:
            self.tilemap = None
            self.tilemap_status_var.set(f"Tilemap unavailable: {exc}")
            self._render_tilemap()
            return

        self.tilemap_status_var.set(
            f"{self.tilemap.cell_count:,} cells; {self.tilemap.width}x{self.tilemap.height}; "
            f"invalid logical={len(self.tilemap.invalid_logical_cells)}, "
            f"invalid source={len(self.tilemap.invalid_source_cells)}"
        )
        self.tilemap_cell_var.set(
            "Click a tilemap cell to inspect its raw Entry 5 and Entry 7 fields."
        )
        self._render_tilemap()

    def _tilemap_zoom(self) -> int:
        try:
            return max(1, int(self.tilemap_zoom_var.get().rstrip("x")))
        except (AttributeError, ValueError):
            return 1

    def _tilemap_zoom_changed(self, _event: Any = None) -> None:
        self._render_tilemap()

    def _render_tilemap(self) -> None:
        self.tilemap_canvas.delete("all")
        self._tilemap_image = None
        self._tilemap_base_image = None
        if self.tilemap is None:
            self.tilemap_canvas.configure(scrollregion=(0, 0, 640, 400))
            self.tilemap_canvas.create_text(
                20, 20, anchor="nw", fill="#e6e6e6",
                text="No experimental tilemap is available for the current archive.",
            )
            return

        graphics_entry = next(
            (entry for entry in self.entries if entry.index == self.tilemap.graphics_entry_index),
            None,
        )
        if graphics_entry is None:
            return

        try:
            # Keep all Tk work on the thread that created the root window.
            # Tkinter may otherwise report an image error even when the
            # encoded image itself is valid.
            if threading.get_ident() != self._ui_thread_id:
                raise RuntimeError("tilemap image creation was requested from a non-UI thread")
            if not self.root.winfo_exists():
                raise RuntimeError("the Tk root window no longer exists")
            if not self.tilemap_canvas.winfo_exists():
                raise RuntimeError("the tilemap canvas no longer exists")

            pixels = self.tilemap.diagnostic_pixels(graphics_entry.data)
            diagnostic_palette = [(index * 17, index * 17, index * 17) for index in range(16)]
            width = self.tilemap.image_width
            height = self.tilemap.image_height
            ppm = make_ppm(pixels, diagnostic_palette, width, height)
            ppm_header = f"P6\n{width} {height}\n255\n".encode("ascii")
            expected_ppm_size = len(ppm_header) + width * height * 3
            if len(pixels) != width * height:
                raise ValueError(
                    f"diagnostic pixel count is {len(pixels):,}, expected {width * height:,}"
                )
            if len(ppm) != expected_ppm_size:
                raise ValueError(
                    f"diagnostic PPM size is {len(ppm):,}, expected {expected_ppm_size:,}"
                )

            # Pass the raw PPM byte array, not a base64-encoded Tcl string.
            # This avoids an extra 33% allocation and lets Tk's PPM handler
            # consume the exact validated byte payload.  The explicit master
            # prevents Tk from selecting a different/default interpreter.
            base_image = self.tk.PhotoImage(
                master=self.root,
                data=ppm,
                format="PPM",
            )
            if (base_image.width(), base_image.height()) != (width, height):
                raise RuntimeError(
                    "Tk returned unexpected diagnostic image dimensions: "
                    f"{base_image.width()}x{base_image.height()} (expected {width}x{height})"
                )
            zoom = self._tilemap_zoom()
            image = base_image.zoom(zoom, zoom) if zoom > 1 else base_image
            self._tilemap_base_image = base_image
            self._tilemap_image = image
            display_width = width * zoom
            display_height = height * zoom
            self.tilemap_status_var.set(
                f"{self.tilemap.cell_count:,} cells; {self.tilemap.width}x{self.tilemap.height}; "
                f"invalid logical={len(self.tilemap.invalid_logical_cells)}, "
                f"invalid source={len(self.tilemap.invalid_source_cells)}; "
                f"rendered RGB {width}x{height} at {zoom}x"
            )
            self.tilemap_canvas.configure(scrollregion=(0, 0, display_width, display_height))
            self.tilemap_canvas.create_image(0, 0, anchor="nw", image=image, tags=("tilemap-image",))

            if self.tilemap_grid_var.get():
                cell_size = 8 * zoom
                for column in range(self.tilemap.width + 1):
                    x = column * cell_size
                    self.tilemap_canvas.create_line(
                        x, 0, x, display_height, fill="#77808a", tags=("tile-grid",)
                    )
                for row in range(self.tilemap.height + 1):
                    y = row * cell_size
                    self.tilemap_canvas.create_line(
                        0, y, display_width, y, fill="#77808a", tags=("tile-grid",)
                    )
            self.tilemap_canvas.tag_raise("tile-grid", "tilemap-image")
            selected = getattr(self, "_selected_tilemap_cell", None)
            if selected is not None:
                self._highlight_tilemap_cell(selected.row, selected.column)
        except Exception as exc:
            # Keep the actual exception visible.  A generic TclError message
            # made malformed image data, a missing Tk interpreter, and a
            # thread/lifetime problem indistinguishable during diagnosis.
            detail = f"{type(exc).__name__}: {exc}".strip()
            diagnostic = (
                f"Tilemap image render failed: {detail}\n"
                f"Pillow check: {pillow_status()}\n"
                "The tilemap reconstruction and reference validation were not changed."
            )
            print(diagnostic, file=sys.stderr)
            traceback.print_exc(file=sys.stderr)
            self.tilemap_status_var.set(detail)
            self.tilemap_cell_var.set(diagnostic)
            self.tilemap_canvas.configure(scrollregion=(0, 0, 640, 400))
            self.tilemap_canvas.create_text(
                20, 20, anchor="nw", fill="#e6e6e6",
                width=max(200, self.tilemap_canvas.winfo_width() - 40),
                text=diagnostic,
            )

    def _highlight_tilemap_cell(self, row: int, column: int) -> None:
        self.tilemap_canvas.delete("tile-selection")
        zoom = self._tilemap_zoom()
        cell_size = 8 * zoom
        self.tilemap_canvas.create_rectangle(
            column * cell_size,
            row * cell_size,
            (column + 1) * cell_size,
            (row + 1) * cell_size,
            outline="#ffd24a",
            width=max(2, zoom),
            tags=("tile-selection",),
        )

    def _tilemap_cell_clicked(self, event: Any) -> None:
        if self.tilemap is None:
            return
        zoom = self._tilemap_zoom()
        cell_size = 8 * zoom
        column = int(self.tilemap_canvas.canvasx(event.x) // cell_size)
        row = int(self.tilemap_canvas.canvasy(event.y) // cell_size)
        cell = self.tilemap.cell_at(row, column)
        if cell is None:
            return
        self._selected_tilemap_cell = cell
        self._highlight_tilemap_cell(row, column)
        self._show_tilemap_cell(cell)

    def _show_tilemap_cell(self, cell: TilemapCell) -> None:
        map_entry = _find_entry(self.entries, TYPE_TILEMAP)
        descriptor_entry = _find_entry(self.entries, TYPE_TILE_DESCRIPTORS)
        graphics_entry = _find_entry(self.entries, TYPE_ADDITIONAL_GRAPHICS)
        lines = [
            "Experimental indexed-color tilemap cell",
            f"Map cell: row {cell.row}, column {cell.column}, linear index {cell.map_index}",
            f"Entry 5 raw uint16: 0x{cell.entry5_value:04X}",
            f"Entry 5 high attributes: 0x{cell.entry5_flags:04X} (raw; meanings unassigned)",
            f"Logical tile ID: {cell.logical_id} (0x{cell.logical_id:04X})",
            f"Logical ID resolves to Entry 7: {'yes' if cell.logical_id_valid else 'no'}",
        ]
        if map_entry is not None:
            lines.append(f"Entry 5 byte offset: 0x{map_entry.offset + cell.map_index * 2:X}")
        if cell.descriptor_value is None:
            lines.append("Entry 7 descriptor: unavailable because the logical ID is invalid")
        else:
            lines.extend([
                f"Entry 7 raw uint32: 0x{cell.descriptor_value:08X}",
                f"Entry 7 source reference: {cell.source_reference} (0x{cell.source_reference:04X})",
                f"Entry 7 low 16-bit field: 0x{cell.entry7_low_field:04X} (raw; meaning unresolved)",
                f"Source reference resolves to Entry 0 8x8 tile: {'yes' if cell.source_reference_valid else 'no'}",
            ])
            if descriptor_entry is not None:
                lines.append(
                    f"Entry 7 descriptor byte offset: 0x{descriptor_entry.offset + cell.logical_id * 4:X}"
                )
            if graphics_entry is not None and cell.source_reference is not None:
                lines.append(
                    f"Entry 0 source-tile byte offset: 0x{graphics_entry.offset + cell.source_reference * 32:X}"
                )
        lines.extend([
            "",
            "No flip, palette-bank, transparency, or low-field interpretation is applied.",
        ])
        self.tilemap_cell_var.set("\n".join(lines))

    def open_arc(self) -> None:
        path = self.filedialog.askopenfilename(
            title="Open Mega Man X4 ARC",
            filetypes=[("ARC files", "*.ARC"), ("All files", "*.*")],
        )
        if path:
            self.load_archive(path)

    def load_archive(self, path: str | os.PathLike[str]) -> None:
        try:
            entries = parse_arc(path)
            detections = detect_entries(entries)
        except (OSError, ArcFormatError, ValueError) as exc:
            self.messagebox.showerror("Unable to open ARC", str(exc))
            return

        self.arc_path = Path(path).resolve()
        self.entries = entries
        self.detections = detections
        self._selected_tilemap_cell = None
        self.path_var.set(f"{self.arc_path.name} — {self.arc_path}")
        self.tree.delete(*self.tree.get_children())
        for entry, detection in zip(entries, detections):
            self.tree.insert(
                "", "end", iid=str(entry.index),
                values=(entry.index, f"0x{entry.type_id:X}", f"{entry.size:,}", f"0x{entry.offset:X}", detection.display),
            )

        if entries:
            first = self.tree.get_children()[0]
            self.tree.selection_set(first)
            self.tree.focus(first)
            self._selection_changed()
        self._prepare_tilemap()
        self.status_var.set(f"Loaded {self.arc_path.name}: {len(entries)} entries; source bytes remain read-only.")

    def _selection_changed(self, _event: Any = None) -> None:
        selected = self.tree.selection()
        if not selected:
            return
        index = int(selected[0])
        entry = self.entries[index]
        detection = self.detections[index]
        self._show_information(entry, detection)
        self._show_preview(entry, detection)

    def _set_info(self, text: str) -> None:
        self.info.configure(state="normal")
        self.info.delete("1.0", "end")
        self.info.insert("1.0", text)
        self.info.configure(state="disabled")

    def _show_information(self, entry: ArcEntry, detection: ResourceDetection) -> None:
        archive = str(self.arc_path) if self.arc_path else "(none)"
        lines = [
            f"Archive filename: {self.arc_path.name if self.arc_path else '(none)'}",
            f"Full path: {archive}",
            "",
            f"Entry index: {entry.index}",
            f"Type ID: 0x{entry.type_id:X} ({entry.type_id})",
            f"Payload size: {entry.size:,} bytes",
            f"Archive offset: 0x{entry.offset:X} ({entry.offset:,})",
            "",
            f"Detected: {detection.category}",
            f"Confidence: {detection.confidence}",
            f"Explanation: {detection.explanation}",
            "",
            "The tilemap tab is an experimental indexed-color reconstruction. It does not assign original palette banks, interpret uncertain attributes, or modify the ARC.",
            "",
            "First bytes:",
            entry.data[:64].hex(" "),
        ]
        if entry.type_id == TYPE_STAGE_GRAPHICS and entry.size % 0x100 == 0:
            lines.extend([
                "",
                f"Diagnostic 4bpp geometry: 256-byte source rows, {entry.size // 0x100} inferred rows, 512 decoded pixels per row.",
                "This is the tested low-nibble-first byte interpretation, not a complete stage layout.",
            ])
        if entry.type_id == TYPE_PALETTES and entry.size % PALETTE_BYTES == 0:
            lines.append(f"Palette banks: {entry.size // PALETTE_BYTES} (PS1 BGR555 word decoding).")
        self._set_info("\n".join(lines))

    def _clear_preview(self, message: str) -> None:
        self._preview_image = None
        self.preview_canvas.delete("all")
        self.preview_canvas.create_text(
            20, 20, anchor="nw", fill="#e6e6e6", width=max(200, self.preview_canvas.winfo_width() - 40),
            text=message,
        )

    def _show_preview(self, entry: ArcEntry, detection: ResourceDetection) -> None:
        self.preview_canvas.delete("all")
        self._preview_image = None

        if entry.type_id == TYPE_PALETTES and entry.size % PALETTE_BYTES == 0:
            self._show_palette_preview(entry)
            return

        if entry.type_id == TYPE_STAGE_GRAPHICS and entry.size % 0x100 == 0:
            self._show_graphics_preview(entry)
            return

        if entry.type_id in (TYPE_CHUNK_OFFSETS, TYPE_AUX_LOOKUP):
            values = _u32_values(entry.data)
            self._clear_preview("\n".join(f"{i:03d}: 0x{value:08X} ({value})" for i, value in enumerate(values[:64])))
            return

        if entry.type_id in (TYPE_TILEMAP, TYPE_TILE_DESCRIPTORS):
            sample = entry.data[:128].hex(" ")
            self._clear_preview(
                f"Structural preview only\n\n{detection.category}\n\nFirst 128 bytes:\n{sample}\n\nUse the Tilemap Preview (Experimental) tab for the Entry 5 -> Entry 7 -> Entry 0 diagnostic view."
            )
            return

        self._clear_preview(f"No non-speculative image preview for this resource.\n\n{detection.explanation}")

    def _show_palette_preview(self, entry: ArcEntry) -> None:
        palettes = decode_palette_table(entry.data)
        columns = 8
        swatch = 22
        label_width = 42
        for bank_index, palette in enumerate(palettes[: min(len(palettes), 32)]):
            x0 = (bank_index % columns) * (label_width + PALETTE_COLORS * swatch + 12)
            y0 = (bank_index // columns) * 58
            self.preview_canvas.create_text(x0, y0, anchor="nw", fill="white", text=f"Bank {bank_index}")
            for color_index, (red, green, blue) in enumerate(palette):
                color = f"#{red:02x}{green:02x}{blue:02x}"
                left = x0 + label_width + color_index * swatch
                self.preview_canvas.create_rectangle(left, y0 + 2, left + swatch, y0 + 24, fill=color, outline="#555")
        note = f"Showing the first {min(len(palettes), 32)} of {len(palettes)} banks; no bank-to-tile assignment is assumed."
        self.preview_canvas.create_text(10, max(40, min(len(palettes), 32) // columns * 58 + 12), anchor="nw", fill="#dddddd", text=note)

    def _show_graphics_preview(self, entry: ArcEntry) -> None:
        row_stride = 0x100
        width = row_stride * 2
        height = min(entry.size // row_stride, 256)
        pixels = decode_low_nibble_4bpp(entry.data, width, height, row_stride)

        # A grayscale diagnostic avoids pretending that palette bank 0 is the
        # correct bank.  It still makes row/blank/repetition structure visible.
        palette = [(i * 17, i * 17, i * 17) for i in range(16)]
        ppm = make_ppm(pixels, palette, width, height)
        try:
            image = self.tk.PhotoImage(data=base64.b64encode(ppm).decode("ascii"), format="PPM")
            factor = max(1, (width + 639) // 640)
            if factor > 1:
                image = image.subsample(factor, factor)
            self._preview_image = image
            self.preview_canvas.create_image(10, 10, anchor="nw", image=image)
            self.preview_canvas.create_text(
                10, 10 + image.height() + 8, anchor="nw", fill="#dddddd",
                text=f"Diagnostic grayscale: first {height} inferred rows; low-nibble-first, no palette assignment.",
            )
        except self.tk.TclError:
            self._clear_preview("Tk could not create the diagnostic image preview.\n\n" + entry.data[:128].hex(" "))


def self_test(path: str | os.PathLike[str]) -> int:
    """Non-GUI validation helper used during development and smoke testing."""
    entries = parse_arc(path)
    detections = detect_entries(entries)
    print(f"{Path(path).name}: {len(entries)} entries")
    for entry, detection in zip(entries, detections):
        print(
            f"{entry.index}: type=0x{entry.type_id:X} size={entry.size} "
            f"offset=0x{entry.offset:X} detected={detection.display}"
        )
    try:
        tilemap = reconstruct_tilemap(entries, width=256)
    except ValueError as exc:
        print(f"tilemap: unavailable: {exc}")
    else:
        graphics_entry = next(
            entry for entry in entries if entry.index == tilemap.graphics_entry_index
        )
        print(
            "tilemap: "
            f"cells={tilemap.cell_count} dimensions={tilemap.width}x{tilemap.height} "
            f"image={tilemap.image_width}x{tilemap.image_height} "
            f"source_tile_capacity={tilemap.source_tile_capacity} "
            f"logical_invalid={len(tilemap.invalid_logical_cells)} "
            f"source_invalid={len(tilemap.invalid_source_cells)}"
        )
        print(
            "tilemap validation: "
            f"logical_resolved={tilemap.cell_count - len(tilemap.invalid_logical_cells)}/"
            f"{tilemap.cell_count}, "
            f"source_resolved={tilemap.cell_count - len(tilemap.invalid_source_cells)}/"
            f"{tilemap.cell_count}, "
            f"diagnostic_pixels={tilemap.image_width * tilemap.image_height} "
            f"(Entry {graphics_entry.index} low-nibble-first 4bpp indices)"
        )
    return 0


def main(argv: list[str] | None = None) -> int:
    argv = list(sys.argv[1:] if argv is None else argv)
    if argv and argv[0] == "--self-test":
        if len(argv) != 2:
            print("Usage: x4_level_debugger.py --self-test ARCHIVE.ARC", file=sys.stderr)
            return 2
        try:
            return self_test(argv[1])
        except (OSError, ArcFormatError, ValueError) as exc:
            print(f"Self-test failed: {exc}", file=sys.stderr)
            return 1

    try:
        app = X4LevelDebugger()
    except RuntimeError as exc:
        print(str(exc), file=sys.stderr)
        return 1
    app.run()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

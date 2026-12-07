import argparse
import os
import struct
from PIL import Image


def bgr555_to_rgba(val: int, transparent_zero: bool = True) -> tuple[int, int, int, int]:
    """Convert a 16-bit PS1 BGR555 palette entry to (R, G, B, A)."""
    if transparent_zero and val == 0x0000:
        return (0, 0, 0, 0)
    r = ((val & 0x001F) * 255 + 15) // 31
    g = (((val >> 5) & 0x001F) * 255 + 15) // 31
    b = (((val >> 10) & 0x001F) * 255 + 15) // 31
    return (r, g, b, 255)


def load_clut_palette(clut_path: str, clut_id: int) -> list[tuple[int, int, int, int]]:
    """
    Load a 16-color PS1 CLUT from pl00_u_clut.bin.
    Supports either:
      - direct CLUT index (0..N) -> 32 bytes per 16-color palette
      - PS1 VRAM CLUT attribute word (e.g. 0x7802 / 0x7803):
          clut_x_word = (clut_id & 0x3F) * 16
          clut_y      = (clut_id >> 6) & 0x1FF
        mapped onto a 1024x512 16-bit VRAM layout (2048 bytes/line).
    """
    with open(clut_path, "rb") as f:
        data = f.read()

    # If the file looks like a full 1MB (1024x512x2) VRAM dump, index via VRAM coords
    if len(data) == 1024 * 512 * 2 and clut_id >= 0x100:
        cx = (clut_id & 0x3F) * 16
        cy = (clut_id >> 6) & 0x1FF
        offset = cy * 2048 + cx * 2
    else:
        # Otherwise treat low bits as palette slot index (32 bytes per 16-entry CLUT)
        slot = clut_id & 0xFF
        offset = slot * 32

    if offset + 32 > len(data):
        raise ValueError(f"CLUT 0x{clut_id:X} (offset {offset}) out of range for {clut_path}")

    palette = []
    for i in range(16):
        word = struct.unpack_from("<H", data, offset + i * 2)[0]
        palette.append(bgr555_to_rgba(word, transparent_zero=(i == 0)))
    return palette


def decompress_capcom_lzss(src: bytes) -> bytes:
    """
    Standard LZSS unpacker with 12-bit offset / 4-bit length (+3) backreferences.
    Adjust flag bit polarity or offset encoding if your Entry 2 stream uses a variant.
    """
    out = bytearray()
    ring = bytearray(4096)
    ring_pos = 0xFEE
    src_pos = 0
    n = len(src)

    while src_pos < n:
        flags = src[src_pos]
        src_pos += 1

        for bit in range(8):
            if src_pos >= n:
                break

            # Bit == 1: literal byte; Bit == 0: (offset, length) backreference
            if flags & (1 << bit):
                val = src[src_pos]
                src_pos += 1
                out.append(val)
                ring[ring_pos] = val
                ring_pos = (ring_pos + 1) & 0xFFF
            else:
                if src_pos + 1 >= n:
                    break
                b1 = src[src_pos]
                b2 = src[src_pos + 1]
                src_pos += 2

                offset = b1 | ((b2 & 0xF0) << 4)
                length = (b2 & 0x0F) + 3

                for k in range(length):
                    val = ring[(offset + k) & 0xFFF]
                    out.append(val)
                    ring[ring_pos] = val
                    ring_pos = (ring_pos + 1) & 0xFFF

    return bytes(out)


def decode_4bpp_chunk(chunk: bytes, width: int, palette: list[tuple[int, int, int, int]]) -> Image.Image:
    """Decode raw 4bpp packed bytes (low nibble first, then high nibble) into an RGBA image."""
    pixels_per_row = width
    bytes_per_row = pixels_per_row // 2
    height = max(1, len(chunk) // bytes_per_row)
    img = Image.new("RGBA", (pixels_per_row, height))
    px = img.load()

    for y in range(height):
        row_start = y * bytes_per_row
        for bx in range(bytes_per_row):
            idx = row_start + bx
            if idx >= len(chunk):
                break
            byte = chunk[idx]
            c0 = byte & 0x0F
            c1 = (byte >> 4) & 0x0F
            x0 = bx * 2
            px[x0, y] = palette[c0]
            if x0 + 1 < pixels_per_row:
                px[x0 + 1, y] = palette[c1]

    return img


def main() -> None:
    parser = argparse.ArgumentParser(description="Decompress PL00_U.ARC Entry 2 and dump 4bpp previews.")
    parser.add_argument("entry2_bin", help="Path to exported PL00_U.ARC Entry 2 binary")
    parser.add_argument("clut_bin", help="Path to pl00_u_clut.bin (or 1MB VRAM dump)")
    parser.add_argument("-o", "--out-dir", default="entry2_previews", help="Output directory for PNGs")
    parser.add_argument("--width", type=int, default=128, choices=[128, 256], help="4bpp sheet width in pixels")
    parser.add_argument("--slice-bytes", type=int, default=4096, help="Chunk size in bytes per preview sheet")
    parser.add_argument("--skip-header", type=int, default=0, help="Optional header bytes to skip before LZSS")
    args = parser.parse_args()

    os.makedirs(args.out_dir, exist_ok=True)

    with open(args.entry2_bin, "rb") as f:
        raw = f.read()

    payload = raw[args.skip_header :]
    decompressed = decompress_capcom_lzss(payload)

    decomp_path = os.path.join(args.out_dir, "entry2_decompressed.bin")
    with open(decomp_path, "wb") as f:
        f.write(decompressed)

    print(f"Input: {len(raw)} bytes -> Decompressed: {len(decompressed)} bytes ({decomp_path})")

    cluts = {
        "7802": load_clut_palette(args.clut_bin, 0x7802),
        "7803": load_clut_palette(args.clut_bin, 0x7803),
    }

    total_chunks = (len(decompressed) + args.slice_bytes - 1) // args.slice_bytes
    for i in range(total_chunks):
        start = i * args.slice_bytes
        end = start + args.slice_bytes
        chunk = decompressed[start:end]
        for label, pal in cluts.items():
            img = decode_4bpp_chunk(chunk, args.width, pal)
            out_name = f"chunk_{i:03d}_off_{start:06X}_clut{label}.png"
            img.save(os.path.join(args.out_dir, out_name))

    print(f"Saved {total_chunks * 2} preview images to '{args.out_dir}/'")


if __name__ == "__main__":
    main()
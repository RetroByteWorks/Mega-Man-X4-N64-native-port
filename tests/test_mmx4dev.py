"""Host tests for the reusable development-toolkit primitives."""

from __future__ import annotations

import struct
import unittest

from tools.mmx4dev.arc import ARC_SECTOR, ArcFormatError, parse_arc_bytes
from tools.mmx4dev.animation_debug import AnimationDebugState, DebugCommand
from tools.mmx4dev.color import decode_n64_rgba5551, decode_ps1_bgr555
from tools.mmx4dev.indexed import decode_4bpp, decode_8bpp
from tools.mmx4dev.sprite import (SpriteBitmap, SpriteLayer, SpriteOrigin,
                                  SpritePiece, compose_indexed, place_origin,
                                  sprite_bounds)
from tools.mmx4dev.timing import object_lifetimes
from tools.mmx4dev.vram import VramDump, VramRect


class ToolkitTests(unittest.TestCase):
    def test_animation_debug_state_clamps_steps_and_supports_reverse(self) -> None:
        state = AnimationDebugState(10, current_frame=8)
        state.apply(DebugCommand("frame_step", value=1))
        self.assertEqual(state.current_frame, 9)
        state.apply(DebugCommand("frame_step", value=-20))
        self.assertEqual(state.current_frame, 0)
        state.apply(DebugCommand("frame_set", value=6))
        self.assertEqual(state.current_frame, 6)

    def test_animation_debug_state_visibility_overrides_and_reset(self) -> None:
        state = AnimationDebugState(4)
        state.apply(DebugCommand("visibility_toggle", target="sprite:4"))
        state.apply(DebugCommand("override_set", target="sprite:4.x", value=123))
        self.assertFalse(state.is_visible("sprite:4"))
        self.assertEqual(state.overrides["sprite:4.x"], 123)
        state.apply(DebugCommand("reset_all"))
        self.assertTrue(state.is_visible("sprite:4"))
        self.assertEqual(state.overrides, {})

    def test_animation_debug_activation_replays_captured_staggered_sequence(self) -> None:
        state = AnimationDebugState(960)
        chord = (1 << 10) | (1 << 11) | (1 << 2)
        state.update_activation(1 << 2, (1 << 10) | (1 << 11), chord)
        self.assertTrue(state.active)
        state.update_activation(0, chord, chord)
        self.assertTrue(state.active)
        state.update_activation(0, 0, chord)
        state.update_activation(1 << 2, (1 << 10) | (1 << 11), chord)
        self.assertFalse(state.active)

    def test_arc_parser_preserves_record_offsets_and_type_fields(self) -> None:
        record = b"abc"
        blob = bytearray(ARC_SECTOR * 2)
        struct.pack_into("<II", blob, 0, 1, len(blob))
        struct.pack_into("<II", blob, 8, 0x01020304, len(record))
        blob[ARC_SECTOR:ARC_SECTOR + len(record)] = record
        entries = parse_arc_bytes(bytes(blob))
        self.assertEqual(entries[0].data, record)
        self.assertEqual(entries[0].offset, ARC_SECTOR)
        self.assertEqual(entries[0].handler, 0x0102)
        self.assertEqual(entries[0].operation, 3)
        self.assertEqual(entries[0].argument, 4)

    def test_arc_parser_rejects_bad_declared_size(self) -> None:
        blob = bytearray(ARC_SECTOR)
        struct.pack_into("<II", blob, 0, 1, len(blob) + 1)
        with self.assertRaises(ArcFormatError):
            parse_arc_bytes(bytes(blob))

    def test_ps1_stp_and_n64_alpha_are_retained(self) -> None:
        ps1 = decode_ps1_bgr555(0xFFFF)
        self.assertEqual(ps1.rgb888, (255, 255, 255))
        self.assertTrue(ps1.stp)
        self.assertEqual(decode_n64_rgba5551(0xFFFF), (255, 255, 255, 255))
        self.assertEqual(decode_n64_rgba5551(0xFFFE)[3], 0)

    def test_vram_physical_word_and_low_nibble_order(self) -> None:
        data = bytearray(1024 * 512 * 2)
        # A word with nibbles 0,1,2,3 in physical low-to-high order.
        struct.pack_into("<H", data, 2 * (7 * 1024 + 11), 0x3210)
        dump = VramDump(bytes(data))
        self.assertEqual(dump.word(11, 7), 0x3210)
        self.assertEqual(dump.indexed_4bpp(VramRect(11, 7, 1, 1)), [0, 1, 2, 3])

    def test_indexed_decoders_support_stride_and_nibble_order(self) -> None:
        self.assertEqual(decode_4bpp(bytes([0x21, 0x43]), 4, 1), [1, 2, 3, 4])
        self.assertEqual(decode_4bpp(bytes([0x21, 0x43]), 4, 1,
                                     low_nibble_first=False), [2, 1, 4, 3])
        self.assertEqual(decode_8bpp(bytes([1, 2, 9, 3, 4, 9]), 2, 2,
                                     row_stride=3), [1, 2, 3, 4])

    def test_vram_compare_reports_coordinates_and_stp(self) -> None:
        first = bytearray(1024 * 512 * 2)
        second = bytearray(first)
        struct.pack_into("<H", second, 2 * (2 * 1024 + 3), 0x8001)
        changes = VramDump(bytes(first)).compare(
            VramDump(bytes(second)), VramRect(0, 0, 8, 8))
        self.assertEqual(len(changes), 1)
        self.assertEqual((changes[0].x, changes[0].y), (3, 2))
        self.assertTrue(changes[0].after_color.stp)

    def test_timing_lifetimes_split_gaps(self) -> None:
        lifetimes = object_lifetimes([
            {"x"}, {"x", "sparkle"}, {"sparkle"}, set(), {"x"}
        ])
        self.assertEqual([(item.object_id, item.start_frame, item.end_frame)
                          for item in lifetimes],
                         [("x", 0, 1), ("sparkle", 1, 2), ("x", 4, 4)])

    def test_sprite_origin_keeps_signed_piece_offsets(self) -> None:
        pieces = [SpritePiece(0, 0xF8, 0xFE), SpritePiece(1, 8, 4)]
        self.assertEqual(sprite_bounds(pieces), (-8, -2, 24, 20))
        self.assertEqual(place_origin(sprite_bounds(pieces), SpriteOrigin(100, 50)),
                         (92, 48, 124, 70))

    def test_sprite_composition_preserves_layer_order_and_transparency(self) -> None:
        layers = [
            SpriteLayer(SpriteBitmap(2, 1, (1, 2)), 0, 0),
            SpriteLayer(SpriteBitmap(2, 1, (0, 3)), 1, 0),
        ]
        self.assertEqual(compose_indexed(layers, SpriteOrigin(0, 0), 3, 1),
                         [1, 2, 3])


if __name__ == "__main__":
    unittest.main()

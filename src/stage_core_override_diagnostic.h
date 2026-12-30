#ifndef MMX4_STAGE_CORE_OVERRIDE_DIAGNOSTIC_H
#define MMX4_STAGE_CORE_OVERRIDE_DIAGNOSTIC_H

#include <stdbool.h>
#include <stdint.h>

#ifndef STAGE_CORE_OVERRIDE_DIAGNOSTICS
#define STAGE_CORE_OVERRIDE_DIAGNOSTICS 0
#endif

#if STAGE_CORE_OVERRIDE_DIAGNOSTICS
void stage_core_override_diagnostic_set_frame(uint32_t frame,
                                              uint32_t vblank);
void stage_core_override_diagnostic_note_original_tile(
    uint8_t effect_id, uint32_t tile_x, uint32_t tile_y,
    uint16_t original_entry, uint16_t replacement_entry,
    uint32_t original_descriptor, uint32_t replacement_descriptor);
void stage_core_override_diagnostic_note_pending_mask(const char *point,
                                                      uint8_t mask);
void stage_core_override_diagnostic_note_sync_begin(uint8_t requested_mask,
                                                    uint8_t applied_mask,
                                                    uint32_t tile_count);
void stage_core_override_diagnostic_note_sync_end(uint8_t applied_mask,
                                                  uint32_t tile_count);
void stage_core_override_diagnostic_note_pass_begin(uint8_t phase);
void stage_core_override_diagnostic_note_dynamic_metadata(
    uint32_t index, int16_t world_x, int16_t world_y,
    uint16_t descriptor_index, uint8_t page, uint8_t palette_bank,
    uint8_t u, uint8_t v, uint8_t ordering_lane, uint8_t semitransparent,
    uint32_t canonical_sequence);
void stage_core_override_diagnostic_note_static_exclusion(
    uint32_t index, int16_t world_x, int16_t world_y,
    uint16_t descriptor_index, uint8_t page, uint8_t palette_bank,
    uint8_t ordering_lane);
void stage_core_override_diagnostic_note_static_submission(
    uint8_t phase, uint32_t canonical_sequence,
    int16_t world_x, int16_t world_y, int screen_x, int screen_y,
    uint8_t ordering_lane, uint8_t region_page, uint8_t region_u,
    uint8_t region_v, uint16_t region_width, uint16_t region_height);
void stage_core_override_diagnostic_note_dynamic_draw(
    uint32_t index, int16_t world_x, int16_t world_y,
    uint16_t descriptor_index, uint8_t page, uint8_t palette_bank,
    uint8_t u, uint8_t v, uint8_t palette_slot,
    bool palette_upload, bool texture_upload, bool palette_rebind,
    bool forced_palette_slot_zero,
    int32_t tmem_addr, uint16_t tmem_pitch,
    uint16_t s0, uint16_t t0, uint16_t s1, uint16_t t1,
    uint8_t semitransparent, uint8_t ordering_lane, uint8_t phase,
    int screen_x, int screen_y,
    uint32_t expected_canonical_sequence);
void stage_core_override_diagnostic_note_explosion_activity(
    uint32_t active_effect_count);
#else
static inline void stage_core_override_diagnostic_set_frame(uint32_t frame,
                                                             uint32_t vblank)
{
    (void)frame;
    (void)vblank;
}
static inline void stage_core_override_diagnostic_note_original_tile(
    uint8_t effect_id, uint32_t tile_x, uint32_t tile_y,
    uint16_t original_entry, uint16_t replacement_entry,
    uint32_t original_descriptor, uint32_t replacement_descriptor)
{
    (void)effect_id; (void)tile_x; (void)tile_y; (void)original_entry;
    (void)replacement_entry; (void)original_descriptor;
    (void)replacement_descriptor;
}
static inline void stage_core_override_diagnostic_note_pending_mask(
    const char *point, uint8_t mask)
{
    (void)point; (void)mask;
}
static inline void stage_core_override_diagnostic_note_sync_begin(
    uint8_t requested_mask, uint8_t applied_mask, uint32_t tile_count)
{
    (void)requested_mask; (void)applied_mask; (void)tile_count;
}
static inline void stage_core_override_diagnostic_note_sync_end(
    uint8_t applied_mask, uint32_t tile_count)
{
    (void)applied_mask; (void)tile_count;
}
static inline void stage_core_override_diagnostic_note_pass_begin(uint8_t phase)
{
    (void)phase;
}
static inline void stage_core_override_diagnostic_note_dynamic_metadata(
    uint32_t index, int16_t world_x, int16_t world_y,
    uint16_t descriptor_index, uint8_t page, uint8_t palette_bank,
    uint8_t u, uint8_t v, uint8_t ordering_lane, uint8_t semitransparent,
    uint32_t canonical_sequence)
{
    (void)index; (void)world_x; (void)world_y; (void)descriptor_index;
    (void)page; (void)palette_bank; (void)u; (void)v;
    (void)ordering_lane; (void)semitransparent; (void)canonical_sequence;
}
static inline void stage_core_override_diagnostic_note_static_exclusion(
    uint32_t index, int16_t world_x, int16_t world_y,
    uint16_t descriptor_index, uint8_t page, uint8_t palette_bank,
    uint8_t ordering_lane)
{
    (void)index; (void)world_x; (void)world_y; (void)descriptor_index;
    (void)page; (void)palette_bank; (void)ordering_lane;
}
static inline void stage_core_override_diagnostic_note_static_submission(
    uint8_t phase, uint32_t canonical_sequence,
    int16_t world_x, int16_t world_y, int screen_x, int screen_y,
    uint8_t ordering_lane, uint8_t region_page, uint8_t region_u,
    uint8_t region_v, uint16_t region_width, uint16_t region_height)
{
    (void)phase; (void)canonical_sequence; (void)world_x; (void)world_y;
    (void)screen_x; (void)screen_y; (void)ordering_lane; (void)region_page;
    (void)region_u; (void)region_v; (void)region_width; (void)region_height;
}
static inline void stage_core_override_diagnostic_note_dynamic_draw(
    uint32_t index, int16_t world_x, int16_t world_y,
    uint16_t descriptor_index, uint8_t page, uint8_t palette_bank,
    uint8_t u, uint8_t v, uint8_t palette_slot,
    bool palette_upload, bool texture_upload, bool palette_rebind,
    bool forced_palette_slot_zero,
    int32_t tmem_addr, uint16_t tmem_pitch,
    uint16_t s0, uint16_t t0, uint16_t s1, uint16_t t1,
    uint8_t semitransparent, uint8_t ordering_lane, uint8_t phase,
    int screen_x, int screen_y,
    uint32_t expected_canonical_sequence)
{
    (void)index; (void)world_x; (void)world_y; (void)descriptor_index;
    (void)page; (void)palette_bank; (void)u; (void)v;
    (void)palette_slot; (void)palette_upload; (void)texture_upload;
    (void)palette_rebind; (void)forced_palette_slot_zero;
    (void)tmem_addr; (void)tmem_pitch;
    (void)s0; (void)t0; (void)s1; (void)t1; (void)semitransparent;
    (void)ordering_lane;
    (void)phase; (void)screen_x; (void)screen_y;
    (void)expected_canonical_sequence;
}
static inline void stage_core_override_diagnostic_note_explosion_activity(
    uint32_t active_effect_count)
{
    (void)active_effect_count;
}
#endif

#endif

#include "stage_core_override_diagnostic.h"

#if STAGE_CORE_OVERRIDE_DIAGNOSTICS

#include <libdragon.h>

#include "ps1_clut.h"

typedef struct {
    int16_t world_x;
    int16_t world_y;
    int screen_x;
    int screen_y;
    uint8_t phase;
    uint8_t ordering_lane;
    uint32_t canonical_sequence;
    uint32_t actual_sequence;
} relevant_static_submission_t;

typedef struct {
    uint32_t frame;
    uint32_t vblank;
    uint32_t previous_frame;
    uint32_t previous_vblank;
    uint32_t destruction_frame;
    uint32_t explosion_finished_frame;
    uint32_t original_count;
    uint32_t dynamic_count;
    uint32_t static_exclusion_count;
    bool event_active;
    bool saw_explosion;
    bool explosion_finished;
    bool followup_one_reported;
    bool followup_two_reported;
    uint8_t target_effect_id;
    uint8_t active_phase;
    uint32_t actual_submission_sequence;
    uint16_t relevant_static_count;
    bool inversion_reported;
    relevant_static_submission_t relevant_static[128];
} diagnostic_state_t;

static diagnostic_state_t diagnostic_state;

static int descriptor_palette_bank(uint32_t descriptor)
{
    uint16_t clut_id = (uint16_t)(0x7900u |
        ((descriptor & 0xF000u) >> 6) |
        ((descriptor & 0x0F00u) >> 8));
    ps1_clut_address_t address = ps1_decode_clut_address(clut_id);
    int row = (int)address.y - 480;
    int column = (int)(address.x_words / 16u);
    int bank = row * 16 + column;
    return bank >= 0 && bank < 128 ? bank : -1;
}

static unsigned descriptor_page(uint32_t descriptor)
{
    return (unsigned)((descriptor >> 24) & 0xFFu);
}

static unsigned descriptor_u(uint32_t descriptor)
{
    return (unsigned)((descriptor >> 12) & 0xF0u);
}

static unsigned descriptor_v(uint32_t descriptor)
{
    return (unsigned)((descriptor >> 16) & 0xF0u);
}

static uint32_t canonical_tile_sequence(uint32_t tile_x, uint32_t tile_y)
{
    return (((tile_y / 16u) * 32u + (tile_x / 16u)) * 256u) +
           ((tile_y & 15u) * 16u) + (tile_x & 15u) + 1u;
}

static unsigned entry_lane(uint16_t entry)
{
    return (entry & 0x8000u) != 0 ? 5u : 8u;
}

static bool target_effect_active(void)
{
    return diagnostic_state.target_effect_id == 1u;
}

static bool world_near_effect1(int16_t world_x, int16_t world_y)
{
    return world_x >= 0x680 - 16 && world_x < 0x680 + 0x60 + 16 &&
           world_y >= 0x130 - 16 && world_y < 0x130 + 0x90 + 16;
}

static bool rectangles_overlap(int left_a, int top_a, int width_a,
                               int height_a, int left_b, int top_b,
                               int width_b, int height_b)
{
    return left_a < left_b + width_b && left_b < left_a + width_a &&
           top_a < top_b + height_b && top_b < top_a + height_a;
}

static void note_first_inversion(uint8_t phase, int16_t dynamic_world_x,
                                 int16_t dynamic_world_y, int dynamic_screen_x,
                                 int dynamic_screen_y, uint8_t dynamic_lane,
                                 uint32_t dynamic_sequence,
                                 uint32_t expected_sequence)
{
    if (diagnostic_state.inversion_reported || phase != diagnostic_state.active_phase) {
        return;
    }
    for (uint16_t index = 0; index < diagnostic_state.relevant_static_count;
         index++) {
        const relevant_static_submission_t *static_tile =
            &diagnostic_state.relevant_static[index];
        bool expected_dynamic_before = dynamic_lane > static_tile->ordering_lane ||
            (dynamic_lane == static_tile->ordering_lane &&
             expected_sequence < static_tile->canonical_sequence);
        bool actual_dynamic_before = dynamic_sequence < static_tile->actual_sequence;
        if (static_tile->phase == phase &&
            expected_dynamic_before != actual_dynamic_before &&
            rectangles_overlap(static_tile->screen_x, static_tile->screen_y, 16, 16,
                               dynamic_screen_x, dynamic_screen_y, 16, 16)) {
            diagnostic_state.inversion_reported = true;
            debugf("CORE_OVERRIDE_INVERSION phase=%u frame=%u "
                   "static_actual=%u static_canon=%u static_world=(%d,%d) "
                   "static_lane=%u dynamic_actual=%u dynamic_expected=%u "
                   "dynamic_world=(%d,%d) dynamic_lane=%u "
                   "expected_dynamic_before=%u actual_dynamic_before=%u "
                   "result=visible_order_change\n",
                   (unsigned)phase, (unsigned)diagnostic_state.frame,
                   (unsigned)static_tile->actual_sequence,
                   (unsigned)static_tile->canonical_sequence,
                   (int)static_tile->world_x, (int)static_tile->world_y,
                   (unsigned)static_tile->ordering_lane,
                   (unsigned)dynamic_sequence, (unsigned)expected_sequence,
                   (int)dynamic_world_x, (int)dynamic_world_y,
                   (unsigned)dynamic_lane, (unsigned)expected_dynamic_before,
                   (unsigned)actual_dynamic_before);
            return;
        }
    }
}

static bool diagnostic_window(void)
{
    return diagnostic_state.event_active &&
           diagnostic_state.frame <= diagnostic_state.destruction_frame + 2u;
}

void stage_core_override_diagnostic_set_frame(uint32_t frame,
                                              uint32_t vblank)
{
    diagnostic_state.previous_frame = diagnostic_state.frame;
    diagnostic_state.previous_vblank = diagnostic_state.vblank;
    diagnostic_state.frame = frame;
    diagnostic_state.vblank = vblank;
}

void stage_core_override_diagnostic_note_original_tile(
    uint8_t effect_id, uint32_t tile_x, uint32_t tile_y,
    uint16_t original_entry, uint16_t replacement_entry,
    uint32_t original_descriptor, uint32_t replacement_descriptor)
{
    if (!diagnostic_state.event_active) {
        diagnostic_state.event_active = true;
        diagnostic_state.destruction_frame = diagnostic_state.frame;
        diagnostic_state.original_count = 0;
        diagnostic_state.dynamic_count = 0;
        diagnostic_state.static_exclusion_count = 0;
        diagnostic_state.saw_explosion = false;
        diagnostic_state.explosion_finished = false;
        diagnostic_state.followup_one_reported = false;
        diagnostic_state.followup_two_reported = false;
        diagnostic_state.target_effect_id = effect_id;
        diagnostic_state.active_phase = 0xFFu;
        diagnostic_state.actual_submission_sequence = 0;
        diagnostic_state.relevant_static_count = 0;
        diagnostic_state.inversion_reported = false;
        debugf("CORE_OVERRIDE_FRAME phase=pre_destroy frame=%u vblank=%u\n",
               (unsigned)diagnostic_state.previous_frame,
               (unsigned)diagnostic_state.previous_vblank);
    }
    diagnostic_state.original_count++;
    debugf("CORE_OVERRIDE_TILE phase=original frame=%u effect=%u tile=(%u,%u) "
           "entry_old=0x%04X entry_new=0x%04X desc_old=0x%08lX desc_new=0x%08lX "
           "old_page=%u old_pal=%d new_page=%u new_pal=%d old_uv=(%u,%u) new_uv=(%u,%u)\n",
           (unsigned)diagnostic_state.frame, (unsigned)effect_id,
           (unsigned)tile_x, (unsigned)tile_y,
           (unsigned)original_entry, (unsigned)replacement_entry,
           (unsigned long)original_descriptor,
           (unsigned long)replacement_descriptor,
           descriptor_page(original_descriptor),
           descriptor_palette_bank(original_descriptor),
           descriptor_page(replacement_descriptor),
           descriptor_palette_bank(replacement_descriptor),
           descriptor_u(original_descriptor), descriptor_v(original_descriptor),
           descriptor_u(replacement_descriptor), descriptor_v(replacement_descriptor));
    if (effect_id == 1u) {
        debugf("CORE_OVERRIDE_ORDER phase=expected frame=%u effect=1 "
               "tile=(%u,%u) canonical_seq=%u replacement_present=%u "
               "replacement_lane=%u\n", (unsigned)diagnostic_state.frame,
               (unsigned)tile_x, (unsigned)tile_y,
               (unsigned)canonical_tile_sequence(tile_x, tile_y),
               (unsigned)(replacement_entry != 0),
               entry_lane(replacement_entry));
    }
}

void stage_core_override_diagnostic_note_pending_mask(const char *point,
                                                      uint8_t mask)
{
    if (!diagnostic_window() || diagnostic_state.frame !=
            diagnostic_state.destruction_frame) {
        return;
    }
    debugf("CORE_OVERRIDE_MASK frame=%u point=%s mask=0x%02X\n",
           (unsigned)diagnostic_state.frame, point, (unsigned)mask);
}

void stage_core_override_diagnostic_note_sync_begin(uint8_t requested_mask,
                                                    uint8_t applied_mask,
                                                    uint32_t tile_count)
{
    if (!diagnostic_window()) {
        return;
    }
    debugf("CORE_OVERRIDE_SYNC phase=begin frame=%u requested=0x%02X applied=0x%02X "
           "tile_count=%u\n", (unsigned)diagnostic_state.frame,
           (unsigned)requested_mask, (unsigned)applied_mask,
           (unsigned)tile_count);
}

void stage_core_override_diagnostic_note_sync_end(uint8_t applied_mask,
                                                  uint32_t tile_count)
{
    if (!diagnostic_window()) {
        return;
    }
    debugf("CORE_OVERRIDE_SYNC phase=end frame=%u applied=0x%02X tile_count=%u\n",
           (unsigned)diagnostic_state.frame, (unsigned)applied_mask,
           (unsigned)tile_count);
}

void stage_core_override_diagnostic_note_pass_begin(uint8_t phase)
{
    if (!diagnostic_window() || !target_effect_active()) {
        return;
    }
    diagnostic_state.active_phase = phase;
    diagnostic_state.actual_submission_sequence = 0;
    diagnostic_state.relevant_static_count = 0;
    diagnostic_state.inversion_reported = false;
    debugf("CORE_OVERRIDE_PASS phase=%u frame=%u\n",
           (unsigned)phase, (unsigned)diagnostic_state.frame);
}

void stage_core_override_diagnostic_note_dynamic_metadata(
    uint32_t index, int16_t world_x, int16_t world_y,
    uint16_t descriptor_index, uint8_t page, uint8_t palette_bank,
    uint8_t u, uint8_t v, uint8_t ordering_lane, uint8_t semitransparent,
    uint32_t canonical_sequence)
{
    if (!diagnostic_window()) {
        return;
    }
    diagnostic_state.dynamic_count++;
    debugf("CORE_OVERRIDE_DYNAMIC phase=metadata frame=%u index=%u world=(%d,%d) "
           "desc=%u page=%u pal=%u uv=(%u,%u) lane=%u semi=%u\n",
           (unsigned)diagnostic_state.frame, (unsigned)index,
           (int)world_x, (int)world_y, (unsigned)descriptor_index,
           (unsigned)page, (unsigned)palette_bank, (unsigned)u, (unsigned)v,
           (unsigned)ordering_lane, (unsigned)semitransparent);
    if (target_effect_active()) {
        debugf("CORE_OVERRIDE_ORDER phase=metadata frame=%u effect=1 index=%u "
               "world=(%d,%d) stored_seq=%u expected_seq=%u lane=%u\n",
               (unsigned)diagnostic_state.frame, (unsigned)index,
               (int)world_x, (int)world_y,
               (unsigned)canonical_sequence,
               (unsigned)canonical_tile_sequence((uint32_t)world_x / 16u,
                                                 (uint32_t)world_y / 16u),
               (unsigned)ordering_lane);
    }
}

void stage_core_override_diagnostic_note_static_exclusion(
    uint32_t index, int16_t world_x, int16_t world_y,
    uint16_t descriptor_index, uint8_t page, uint8_t palette_bank,
    uint8_t ordering_lane)
{
    if (!diagnostic_window()) {
        return;
    }
    diagnostic_state.static_exclusion_count++;
    debugf("CORE_OVERRIDE_STATIC phase=excluded frame=%u index=%u world=(%d,%d) "
           "desc=%u page=%u pal=%u\n", (unsigned)diagnostic_state.frame,
           (unsigned)index, (int)world_x, (int)world_y,
           (unsigned)descriptor_index, (unsigned)page, (unsigned)palette_bank);
    if (target_effect_active()) {
        debugf("CORE_OVERRIDE_ORDER phase=static_excluded frame=%u world=(%d,%d) "
               "canonical_seq=%u lane=%u\n", (unsigned)diagnostic_state.frame,
               (int)world_x, (int)world_y,
               (unsigned)canonical_tile_sequence((uint32_t)world_x / 16u,
                                                 (uint32_t)world_y / 16u),
               (unsigned)ordering_lane);
    }
}

void stage_core_override_diagnostic_note_static_submission(
    uint8_t phase, uint32_t canonical_sequence,
    int16_t world_x, int16_t world_y, int screen_x, int screen_y,
    uint8_t ordering_lane, uint8_t region_page, uint8_t region_u,
    uint8_t region_v, uint16_t region_width, uint16_t region_height)
{
    bool near_effect;
    uint32_t actual_sequence;
    if (!diagnostic_window() || !target_effect_active() ||
        phase != diagnostic_state.active_phase) {
        return;
    }
    actual_sequence = ++diagnostic_state.actual_submission_sequence;
    near_effect = world_near_effect1(world_x, world_y);
    if (!near_effect) {
        return;
    }
    debugf("CORE_OVERRIDE_ORDER phase=static_submit frame=%u actual_seq=%u "
           "canonical_seq=%u world=(%d,%d) screen=(%d,%d) lane=%u "
           "region=(%u,%u,%u,%u,%u) overlap_candidate=1\n",
           (unsigned)diagnostic_state.frame, (unsigned)actual_sequence,
           (unsigned)canonical_sequence, (int)world_x, (int)world_y,
           screen_x, screen_y, (unsigned)ordering_lane,
           (unsigned)region_page, (unsigned)region_u, (unsigned)region_v,
           (unsigned)region_width, (unsigned)region_height);
    if (diagnostic_state.relevant_static_count <
        sizeof(diagnostic_state.relevant_static) /
            sizeof(diagnostic_state.relevant_static[0])) {
        relevant_static_submission_t *record =
            &diagnostic_state.relevant_static[
                diagnostic_state.relevant_static_count++];
        *record = (relevant_static_submission_t){
            .world_x = world_x, .world_y = world_y,
            .screen_x = screen_x, .screen_y = screen_y,
            .phase = phase, .ordering_lane = ordering_lane,
            .canonical_sequence = canonical_sequence,
            .actual_sequence = actual_sequence,
        };
    }
}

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
    uint32_t expected_canonical_sequence)
{
    uint32_t actual_sequence;
    if (!diagnostic_window()) {
        return;
    }
    actual_sequence = ++diagnostic_state.actual_submission_sequence;
    debugf("CORE_OVERRIDE_DYNAMIC phase=draw frame=%u index=%u world=(%d,%d) "
           "page=%u pal=%u uv=(%u,%u) slot=%u upload_tlut=%u upload_tex=%u "
           "rebind=%u force_slot0=%u actual_seq=%u expected_seq=%u "
           "screen=(%d,%d) lane=%u render_phase=%u tmem=(%ld,%u) "
           "bounds=(%u,%u)-(%u,%u) "
           "rdp_mode=standard tlut=rgba16 alpha_compare=1 semi=%u desc=%u\n",
           (unsigned)diagnostic_state.frame, (unsigned)index,
           (int)world_x, (int)world_y, (unsigned)page, (unsigned)palette_bank,
           (unsigned)u, (unsigned)v, (unsigned)palette_slot,
           (unsigned)palette_upload, (unsigned)texture_upload,
           (unsigned)palette_rebind, (unsigned)forced_palette_slot_zero,
           (unsigned)actual_sequence, (unsigned)expected_canonical_sequence,
           screen_x, screen_y, (unsigned)ordering_lane, (unsigned)phase,
           (long)tmem_addr, (unsigned)tmem_pitch,
           (unsigned)s0, (unsigned)t0, (unsigned)s1, (unsigned)t1,
           (unsigned)semitransparent, (unsigned)descriptor_index);
    if (target_effect_active() && phase == diagnostic_state.active_phase) {
        note_first_inversion(phase, world_x, world_y, screen_x, screen_y,
                             ordering_lane,
                             actual_sequence, expected_canonical_sequence);
    }
}

void stage_core_override_diagnostic_note_explosion_activity(
    uint32_t active_effect_count)
{
    if (!diagnostic_state.event_active) {
        return;
    }
    if (!diagnostic_state.saw_explosion && active_effect_count != 0) {
        diagnostic_state.saw_explosion = true;
        return;
    }
    if (diagnostic_state.saw_explosion && !diagnostic_state.explosion_finished &&
        active_effect_count == 0 &&
        diagnostic_state.frame > diagnostic_state.destruction_frame) {
        diagnostic_state.explosion_finished = true;
        diagnostic_state.explosion_finished_frame = diagnostic_state.frame;
        debugf("CORE_OVERRIDE_FRAME phase=explosion_finished frame=%u vblank=%u "
               "original_count=%u dynamic_count=%u static_excluded=%u\n",
               (unsigned)diagnostic_state.frame,
               (unsigned)diagnostic_state.vblank,
               (unsigned)diagnostic_state.original_count,
               (unsigned)diagnostic_state.dynamic_count,
               (unsigned)diagnostic_state.static_exclusion_count);
    }
    if (diagnostic_state.explosion_finished &&
        diagnostic_state.frame == diagnostic_state.explosion_finished_frame + 1u &&
        !diagnostic_state.followup_one_reported) {
        diagnostic_state.followup_one_reported = true;
        debugf("CORE_OVERRIDE_FRAME phase=post_explosion_followup frame=%u offset=1 "
               "active_effects=%u\n", (unsigned)diagnostic_state.frame,
               (unsigned)active_effect_count);
    } else if (diagnostic_state.explosion_finished &&
               diagnostic_state.frame == diagnostic_state.explosion_finished_frame + 2u &&
               !diagnostic_state.followup_two_reported) {
        diagnostic_state.followup_two_reported = true;
        debugf("CORE_OVERRIDE_FRAME phase=post_explosion_followup frame=%u offset=2 "
               "active_effects=%u\n", (unsigned)diagnostic_state.frame,
               (unsigned)active_effect_count);
    }
}

#endif

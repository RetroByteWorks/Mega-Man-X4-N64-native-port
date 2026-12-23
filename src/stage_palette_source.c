#include "stage_palette_source.h"

#include <libdragon.h>
#include <stddef.h>
#include <string.h>

static const uint8_t core_palette_banks[STAGE_PALETTE_CORE_BANK_COUNT] = {
    119, 121, 122, 123, 124, 125,
};

/* These are the 26 PS1 entries replaced by 0xFFFF by the verified core
 * palette-write effect.  The bank-120 contents are identical for normal and
 * flash states and are therefore intentionally not listed here. */
static const uint8_t flash_palette_indices[STAGE_PALETTE_CORE_BANK_COUNT][16] = {
    { 8, 9, 10, 15 },
    { 5, 6, 7, 14 },
    { 1, 4 },
    { 1, 2, 4, 8, 10 },
    { 2, 3, 4, 6, 7, 8, 9, 14, 15 },
    { 12, 13 },
};

static const uint8_t flash_palette_counts[STAGE_PALETTE_CORE_BANK_COUNT] = {
    4, 4, 2, 5, 9, 2,
};

static uint16_t read_le16(const uint8_t *value)
{
    return (uint16_t)value[0] | ((uint16_t)value[1] << 8);
}

uint16_t stage_palette_source_ps1_word_to_n64_rgba16(uint16_t word,
                                                    uint32_t color_index)
{
    const int red = word & 0x1F;
    const int green = (word >> 5) & 0x1F;
    const int blue = (word >> 10) & 0x1F;

    /* PS1 STP is retained in the STG0 palette section.  It is not treated as
     * N64 alpha yet: index zero is the validated transparent color and every
     * other indexed color is kept opaque until framebuffer-dependent PS1
     * semitransparency is implemented. */
    return color_to_packed16(RGBA16(red, green, blue, color_index != 0));
}

static uint16_t *animation_slot(stage_palette_source_t *source,
                                uint8_t slot)
{
    return source->bank120_animation_frames[slot];
}

static const uint16_t *animation_frame_lookup(
    const stage_palette_source_t *source, uint8_t animation_frame)
{
    uint8_t frame_index;

    if (!source->bank120_animation_initialized ||
        animation_frame > STAGE_PALETTE_BANK120_ANIMATION_LAST_FRAME) {
        return source->core_bank120;
    }
    frame_index = (uint8_t)(animation_frame -
                            STAGE_PALETTE_BANK120_ANIMATION_FIRST_FRAME);
    if (source->bank120_animation_slots[frame_index] == 0xFFu) {
        return source->core_bank120;
    }
    return source->bank120_animation_frames[
        source->bank120_animation_slots[frame_index]];
}

void stage_palette_source_reset(stage_palette_source_t *source)
{
    if (!source) {
        return;
    }

    /* Do not clear the arrays: after initialization they are immutable RDP
     * sources and may still be referenced by queued commands. */
    source->bank120_animation_frame_count = 0;
    source->initialized = false;
    source->bank120_animation_initialized = false;
}

void stage_palette_source_selection_init(
    stage_palette_source_selection_t *selection)
{
    if (!selection) {
        return;
    }
    *selection = (stage_palette_source_selection_t){
        .core_variant = STAGE_PALETTE_SOURCE_NORMAL,
    };
}

bool stage_palette_source_selection_consume_write(
    stage_palette_source_selection_t *selection, uint32_t serial,
    stage_palette_source_variant_t variant)
{
    if (!selection || serial == selection->palette_write_serial ||
        (variant != STAGE_PALETTE_SOURCE_NORMAL &&
         variant != STAGE_PALETTE_SOURCE_FLASH)) {
        return false;
    }
    selection->palette_write_serial = serial;
    selection->core_variant = variant;
    /* The global core write occurs after animation updates in the simulation
     * tick, so it owns bank 120 until a later animation event. */
    selection->bank120_animation_active = false;
    return true;
}

void stage_palette_source_selection_note_bank120_animation(
    stage_palette_source_selection_t *selection, uint8_t animation_frame)
{
    if (!selection || animation_frame >
            STAGE_PALETTE_BANK120_ANIMATION_LAST_FRAME) {
        return;
    }
    selection->bank120_animation_frame = animation_frame;
    selection->bank120_animation_active = true;
}

bool stage_palette_source_init(stage_palette_source_t *source,
                               const stage_asset_t *asset)
{
    if (!source || !asset || !asset->palette ||
        asset->palette_bank_count < STG0_PALETTE_BANK_COUNT) {
        return false;
    }

    memset(source, 0, sizeof(*source));
    for (uint32_t core = 0; core < STAGE_PALETTE_CORE_BANK_COUNT; core++) {
        uint32_t bank = core_palette_banks[core];

        for (uint32_t color = 0; color < 16u; color++) {
            source->core_normal_banks[core][color] =
                stage_palette_source_ps1_word_to_n64_rgba16(
                    stage_asset_palette_word(asset, bank, color), color);
            source->core_flash_banks[core][color] =
                source->core_normal_banks[core][color];
        }
        for (uint32_t index = 0; index < flash_palette_counts[core]; index++) {
            uint8_t color = flash_palette_indices[core][index];
            source->core_flash_banks[core][color] =
                stage_palette_source_ps1_word_to_n64_rgba16(0xFFFFu, color);
        }
    }
    for (uint32_t color = 0; color < 16u; color++) {
        source->core_bank120[color] =
            stage_palette_source_ps1_word_to_n64_rgba16(
                stage_asset_palette_word(asset, 120, color), color);
    }

    source->initialized = true;
    return true;
}

bool stage_palette_source_prepare_bank120_animation(
    stage_palette_source_t *source, const uint8_t *resource,
    uint32_t resource_size, uint8_t first_frame, uint8_t last_frame)
{
    uint32_t frame_count;
    uint8_t unique_count = 0;

    if (!source || !source->initialized || !resource ||
        source->bank120_animation_initialized ||
        first_frame != STAGE_PALETTE_BANK120_ANIMATION_FIRST_FRAME ||
        last_frame != STAGE_PALETTE_BANK120_ANIMATION_LAST_FRAME ||
        last_frame < first_frame) {
        return false;
    }
    frame_count = (uint32_t)last_frame - first_frame + 1u;
    if (resource_size <
        ((uint32_t)last_frame + 1u) *
            STAGE_PALETTE_BANK120_ANIMATION_FRAME_BYTES) {
        return false;
    }

    for (uint32_t frame = 0; frame < frame_count; frame++) {
        const uint8_t *frame_data = resource +
            ((uint32_t)first_frame + frame) *
            STAGE_PALETTE_BANK120_ANIMATION_FRAME_BYTES;
        uint16_t converted[16];
        uint8_t slot = 0xFFu;
        bool matched_core = false;

        for (uint32_t color = 0; color < 16u; color++) {
            converted[color] = stage_palette_source_ps1_word_to_n64_rgba16(
                read_le16(frame_data + color * 2u), color);
        }
        if (memcmp(converted, source->core_bank120,
                   sizeof(converted)) == 0) {
            matched_core = true;
        } else {
            for (uint8_t candidate = 0; candidate < unique_count; candidate++) {
                if (memcmp(converted, animation_slot(source, candidate),
                           sizeof(converted)) == 0) {
                    slot = candidate;
                    break;
                }
            }
        }
        if (!matched_core && slot == 0xFFu) {
            if (unique_count >= STAGE_PALETTE_BANK120_ANIMATION_FRAME_COUNT) {
                return false;
            }
            memcpy(animation_slot(source, unique_count), converted,
                   sizeof(converted));
            slot = unique_count++;
        }
        source->bank120_animation_slots[frame] = slot;
    }

    source->bank120_animation_frame_count = (uint8_t)frame_count;
    source->bank120_animation_initialized = true;
    return true;
}

const uint16_t *stage_palette_source_lookup(
    const stage_palette_source_t *source,
    const uint16_t fallback[STG0_PALETTE_BANK_COUNT][16],
    uint8_t palette_bank, stage_palette_source_variant_t variant,
    uint8_t animation_frame)
{
    if (!fallback || palette_bank >= STG0_PALETTE_BANK_COUNT) {
        return NULL;
    }
    if (!source || !source->initialized) {
        return fallback[palette_bank];
    }
    if (palette_bank == 120u) {
        if (variant == STAGE_PALETTE_SOURCE_BANK120_ANIMATION) {
            return animation_frame_lookup(source, animation_frame);
        }
        if (variant == STAGE_PALETTE_SOURCE_NORMAL ||
            variant == STAGE_PALETTE_SOURCE_FLASH) {
            return source->core_bank120;
        }
        return fallback[palette_bank];
    }
    for (uint32_t core = 0; core < STAGE_PALETTE_CORE_BANK_COUNT; core++) {
        if (palette_bank != core_palette_banks[core]) {
            continue;
        }
        if (variant == STAGE_PALETTE_SOURCE_NORMAL) {
            return source->core_normal_banks[core];
        }
        if (variant == STAGE_PALETTE_SOURCE_FLASH) {
            return source->core_flash_banks[core];
        }
        return fallback[palette_bank];
    }
    return fallback[palette_bank];
}

const uint16_t *stage_palette_source_lookup_selected(
    const stage_palette_source_t *source,
    const uint16_t fallback[STG0_PALETTE_BANK_COUNT][16],
    const stage_palette_source_selection_t *selection,
    uint8_t palette_bank)
{
    stage_palette_source_variant_t variant =
        selection ? selection->core_variant : STAGE_PALETTE_SOURCE_NORMAL;
    uint8_t animation_frame = selection
        ? selection->bank120_animation_frame : 0;

    if (palette_bank == 120u && selection &&
        selection->bank120_animation_active) {
        variant = STAGE_PALETTE_SOURCE_BANK120_ANIMATION;
    }
    return stage_palette_source_lookup(source, fallback, palette_bank,
                                      variant, animation_frame);
}

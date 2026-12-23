#ifndef MMX4_STAGE_PALETTE_SOURCE_H
#define MMX4_STAGE_PALETTE_SOURCE_H

#include <stdbool.h>
#include <stdint.h>

#include "stage_loader.h"

#define STAGE_PALETTE_CORE_BANK_COUNT 6u
#define STAGE_PALETTE_BANK120_ANIMATION_FIRST_FRAME 0u
#define STAGE_PALETTE_BANK120_ANIMATION_LAST_FRAME 11u
#define STAGE_PALETTE_BANK120_ANIMATION_FRAME_BYTES 32u
#define STAGE_PALETTE_BANK120_ANIMATION_FRAME_COUNT \
    (STAGE_PALETTE_BANK120_ANIMATION_LAST_FRAME - \
     STAGE_PALETTE_BANK120_ANIMATION_FIRST_FRAME + 1u)

typedef enum {
    STAGE_PALETTE_SOURCE_NORMAL = 0,
    STAGE_PALETTE_SOURCE_FLASH = 1,
    STAGE_PALETTE_SOURCE_BANK120_ANIMATION = 2,
} stage_palette_source_variant_t;

typedef struct {
    uint16_t core_normal_banks[STAGE_PALETTE_CORE_BANK_COUNT][16]
        __attribute__((aligned(8)));
    uint16_t core_flash_banks[STAGE_PALETTE_CORE_BANK_COUNT][16]
        __attribute__((aligned(8)));
    /* One immutable bank-120 source is shared by normal and flash states. */
    uint16_t core_bank120[16] __attribute__((aligned(8)));
    /* This is a fixed upper bound.  Identical frames share a slot through
     * bank120_animation_slots instead of being copied twice. */
    uint16_t bank120_animation_frames[
        STAGE_PALETTE_BANK120_ANIMATION_FRAME_COUNT][16]
        __attribute__((aligned(8)));
    uint8_t bank120_animation_slots[
        STAGE_PALETTE_BANK120_ANIMATION_FRAME_COUNT];
    uint8_t bank120_animation_frame_count;
    bool initialized;
    bool bank120_animation_initialized;
} stage_palette_source_t;

typedef struct {
    stage_palette_source_variant_t core_variant;
    uint8_t bank120_animation_frame;
    uint32_t palette_write_serial;
    bool bank120_animation_active;
} stage_palette_source_selection_t;

/* This is the existing STG0 PS1-to-N64 conversion, shared by all immutable
 * and mutable palette preparation paths. */
uint16_t stage_palette_source_ps1_word_to_n64_rgba16(uint16_t word,
                                                    uint32_t color_index);

void stage_palette_source_reset(stage_palette_source_t *source);

void stage_palette_source_selection_init(
    stage_palette_source_selection_t *selection);

bool stage_palette_source_selection_consume_write(
    stage_palette_source_selection_t *selection, uint32_t serial,
    stage_palette_source_variant_t variant);

void stage_palette_source_selection_note_bank120_animation(
    stage_palette_source_selection_t *selection, uint8_t animation_frame);

bool stage_palette_source_init(stage_palette_source_t *source,
                               const stage_asset_t *asset);

/* Prepare bank 120 before the first frame can queue an RDP command.  A
 * successful call is one-time-only so the source buffers cannot be replaced
 * while the RDP may still reference them. */
bool stage_palette_source_prepare_bank120_animation(
    stage_palette_source_t *source, const uint8_t *resource,
    uint32_t resource_size, uint8_t first_frame, uint8_t last_frame);

const uint16_t *stage_palette_source_lookup(
    const stage_palette_source_t *source,
    const uint16_t fallback[STG0_PALETTE_BANK_COUNT][16],
    uint8_t palette_bank, stage_palette_source_variant_t variant,
    uint8_t animation_frame);

const uint16_t *stage_palette_source_lookup_selected(
    const stage_palette_source_t *source,
    const uint16_t fallback[STG0_PALETTE_BANK_COUNT][16],
    const stage_palette_source_selection_t *selection,
    uint8_t palette_bank);

#endif

#include "stage_palette_animator.h"

#include <libdragon.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#define STAGE_PALETTE_ANIMATION_DFS_PATH \
    "rom:/stages/ST00_00_palette_anim.bin"

static const stage_palette_animator_definition_t st00_palette_animators[
    STAGE_PALETTE_ANIMATOR_COUNT] = {
    {  0, 11, 0x78,  3 },
    { 12, 17, 0x6B, 16 },
    { 18, 25, 0x6E, 14 },
    { 26, 33, 0x6F, 16 },
    { 34, 36, 0x56, 16 },
    { 37, 42, 0x55, 16 },
    { 43, 51, 0x51, 16 },
    { 52, 55, 0x57, 13 },
    { 56, 68, 0x53, 14 },
    { 69, 76, 0x54, 21 },
};

static uint16_t read_le16(const uint8_t *value)
{
    return (uint16_t)value[0] | ((uint16_t)value[1] << 8);
}

static const stage_palette_animator_definition_t *animator_definition(
    uint32_t index)
{
    return &st00_palette_animators[index];
}

static bool animator_copy_frame(stage_palette_animator_t *animator,
                                uint32_t index)
{
    const stage_palette_animator_definition_t *definition;
    uint16_t words[16];
    uint32_t frame_offset;

    if (!animator || !animator->renderer || !animator->resource ||
        index >= STAGE_PALETTE_ANIMATOR_COUNT) {
        return false;
    }

    definition = animator_definition(index);
    frame_offset = (uint32_t)animator->states[index].frame *
                   STAGE_PALETTE_ANIMATION_FRAME_BYTES;
    if (frame_offset + STAGE_PALETTE_ANIMATION_FRAME_BYTES >
        animator->resource_size) {
        debugf("stage palette anim: subtype=%u frame=%u outside resource\n",
               (unsigned)index,
               (unsigned)animator->states[index].frame);
        return false;
    }

    for (uint32_t color = 0; color < 16u; color++) {
        words[color] = read_le16(animator->resource + frame_offset + color * 2u);
    }

    if (!stage_renderer_set_active_palette_bank_ps1(
            animator->renderer, definition->target_bank, words)) {
        debugf("stage palette anim: subtype=%u bank=%02X update failed\n",
               (unsigned)index, (unsigned)definition->target_bank);
        return false;
    }
    if (definition->target_bank == 120u) {
        stage_renderer_set_bank120_animation_frame(
            animator->renderer, (uint8_t)animator->states[index].frame);
    }
    return true;
}

bool stage_palette_animator_init(stage_palette_animator_t *animator,
                                 stage_renderer_t *renderer)
{
    int loaded_size = 0;

    if (!animator || !renderer) {
        return false;
    }
    memset(animator, 0, sizeof(*animator));

    animator->resource = asset_load(STAGE_PALETTE_ANIMATION_DFS_PATH,
                                    &loaded_size);
    if (!animator->resource || loaded_size !=
            (int)STAGE_PALETTE_ANIMATION_RESOURCE_BYTES) {
        debugf("stage palette anim: resource load failed size=%d expected=%u\n",
               loaded_size, (unsigned)STAGE_PALETTE_ANIMATION_RESOURCE_BYTES);
        if (animator->resource) {
            free(animator->resource);
        }
        memset(animator, 0, sizeof(*animator));
        return false;
    }

    animator->renderer = renderer;
    animator->resource_size = (uint32_t)loaded_size;
    if (!stage_renderer_prepare_bank120_animation(
            renderer, animator->resource, animator->resource_size,
            STAGE_PALETTE_BANK120_ANIMATION_FIRST_FRAME,
            STAGE_PALETTE_BANK120_ANIMATION_LAST_FRAME)) {
        debugf("stage palette anim: immutable bank 120 preparation failed\n");
        stage_palette_animator_shutdown(animator);
        return false;
    }
    for (uint32_t index = 0; index < STAGE_PALETTE_ANIMATOR_COUNT; index++) {
        const stage_palette_animator_definition_t *definition =
            animator_definition(index);
        animator->states[index].frame = definition->first_frame;
        animator->states[index].timer = definition->timer_value;
        if (!animator_copy_frame(animator, index)) {
            stage_palette_animator_shutdown(animator);
            return false;
        }
#if STAGE_PALETTE_ANIMATION_DIAGNOSTICS
        debugf("stage palette anim: init subtype=%u bank=%02X frame=%u..%u timer=%u\n",
               (unsigned)index, (unsigned)definition->target_bank,
               (unsigned)definition->first_frame,
               (unsigned)definition->last_frame,
               (unsigned)definition->timer_value);
#endif
    }

    animator->initialized = true;
#if STAGE_PALETTE_ANIMATION_DIAGNOSTICS
    debugf("stage palette anim: ST00_00 loaded %u bytes, animators=%u\n",
           (unsigned)animator->resource_size,
           (unsigned)STAGE_PALETTE_ANIMATOR_COUNT);
#endif
    return true;
}

void stage_palette_animator_update(stage_palette_animator_t *animator)
{
    if (!animator || !animator->initialized) {
        return;
    }

    for (uint32_t index = 0; index < STAGE_PALETTE_ANIMATOR_COUNT; index++) {
        const stage_palette_animator_definition_t *definition =
            animator_definition(index);

        /* This intentionally preserves the original timer-- == 0 test. */
        if (animator->states[index].timer-- == 0) {
            if (animator->states[index].frame == definition->last_frame) {
                animator->states[index].frame = definition->first_frame;
            } else {
                animator->states[index].frame++;
            }
            animator->states[index].timer = definition->timer_value;
            if (animator_copy_frame(animator, index)) {
#if STAGE_PALETTE_ANIMATION_DIAGNOSTICS
                debugf("stage palette anim: step subtype=%u bank=%02X frame=%u\n",
                       (unsigned)index, (unsigned)definition->target_bank,
                       (unsigned)animator->states[index].frame);
#endif
            }
        }
    }
}

void stage_palette_animator_reset(stage_palette_animator_t *animator)
{
    if (!animator || !animator->initialized) {
        return;
    }
    for (uint32_t index = 0; index < STAGE_PALETTE_ANIMATOR_COUNT; index++) {
        const stage_palette_animator_definition_t *definition =
            animator_definition(index);
        animator->states[index].frame = definition->first_frame;
        animator->states[index].timer = definition->timer_value;
        (void)animator_copy_frame(animator, index);
    }
}

void stage_palette_animator_shutdown(stage_palette_animator_t *animator)
{
    if (!animator) {
        return;
    }
    if (animator->resource) {
        free(animator->resource);
    }
    memset(animator, 0, sizeof(*animator));
}

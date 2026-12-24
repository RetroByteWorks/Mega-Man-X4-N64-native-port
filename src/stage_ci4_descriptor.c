#include "stage_ci4_descriptor.h"

#define STAGE_CI4_TMEM_BYTES 2048u
#define STAGE_CI4_TMEM_ALIGNMENT 8u

bool stage_ci4_descriptor_build(
    stage_ci4_descriptor_t *descriptor, uint8_t palette_slot,
    int32_t tmem_addr, uint16_t source_u, uint16_t source_v,
    uint16_t width, uint16_t height)
{
    uint32_t source_s1;
    uint32_t source_t1;
    uint32_t normalized_s0;
    uint32_t normalized_s1;
    uint32_t normalized_width;
    uint32_t pitch;

    if (!descriptor || palette_slot >= 16u || tmem_addr < 0 ||
        (uint32_t)tmem_addr % STAGE_CI4_TMEM_ALIGNMENT != 0u ||
        width == 0u || height == 0u) {
        return false;
    }

    source_s1 = (uint32_t)source_u + width;
    source_t1 = (uint32_t)source_v + height;
    if (source_s1 > 1024u || source_t1 > 1024u) {
        return false;
    }

    /* Match texload_set_rect in libdragon: CI4 loads are rounded to an even
     * source span before bytes-per-row and TMEM pitch are calculated. */
    normalized_s0 = (uint32_t)source_u & ~1u;
    normalized_s1 = (source_s1 + 1u) & ~1u;
    normalized_width = normalized_s1 - normalized_s0;
    pitch = ((normalized_width / 2u) + (STAGE_CI4_TMEM_ALIGNMENT - 1u)) &
        ~(STAGE_CI4_TMEM_ALIGNMENT - 1u);
    if (pitch == 0u || pitch * height > STAGE_CI4_TMEM_BYTES ||
        pitch > UINT16_MAX) {
        return false;
    }

    *descriptor = (stage_ci4_descriptor_t){
        .palette_slot = palette_slot,
        .tmem_addr = tmem_addr,
        .tmem_pitch = (uint16_t)pitch,
        .s0 = (uint16_t)normalized_s0,
        .t0 = source_v,
        .s1 = (uint16_t)normalized_s1,
        .t1 = (uint16_t)source_t1,
    };
    return true;
}

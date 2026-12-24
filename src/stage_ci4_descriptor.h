#ifndef MMX4_STAGE_CI4_DESCRIPTOR_H
#define MMX4_STAGE_CI4_DESCRIPTOR_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint8_t palette_slot;
    int32_t tmem_addr;
    uint16_t tmem_pitch;
    uint16_t s0;
    uint16_t t0;
    uint16_t s1;
    uint16_t t1;
} stage_ci4_descriptor_t;

/* Build the descriptor that libdragon's CI4 texture loader emits for a
 * resident source rectangle. The renderer uses this for palette-only
 * rebinds, so the TMEM address, pitch, and source bounds remain unchanged. */
bool stage_ci4_descriptor_build(
    stage_ci4_descriptor_t *descriptor, uint8_t palette_slot,
    int32_t tmem_addr, uint16_t source_u, uint16_t source_v,
    uint16_t width, uint16_t height);

#endif

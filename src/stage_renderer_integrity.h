#ifndef MMX4_STAGE_RENDERER_INTEGRITY_H
#define MMX4_STAGE_RENDERER_INTEGRITY_H

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    STAGE_RENDERER_INTEGRITY_CHECK_BIND = 0,
    STAGE_RENDERER_INTEGRITY_CHECK_INIT,
    STAGE_RENDERER_INTEGRITY_CHECK_CAMERA_BEFORE,
    STAGE_RENDERER_INTEGRITY_CHECK_CAMERA_AFTER,
    STAGE_RENDERER_INTEGRITY_CHECK_PALETTE_BEFORE,
    STAGE_RENDERER_INTEGRITY_CHECK_PALETTE_AFTER,
    STAGE_RENDERER_INTEGRITY_CHECK_CANDIDATES_BEFORE,
    STAGE_RENDERER_INTEGRITY_CHECK_CANDIDATES_AFTER,
    STAGE_RENDERER_INTEGRITY_CHECK_REGION_BEFORE,
    STAGE_RENDERER_INTEGRITY_CHECK_REGION_AFTER,
    STAGE_RENDERER_INTEGRITY_CHECK_TEXTURE_BEFORE,
    STAGE_RENDERER_INTEGRITY_CHECK_TEXTURE_AFTER,
    STAGE_RENDERER_INTEGRITY_CHECK_REBIND_BEFORE,
    STAGE_RENDERER_INTEGRITY_CHECK_REBIND_AFTER,
    STAGE_RENDERER_INTEGRITY_CHECK_DRAW_BEFORE,
    STAGE_RENDERER_INTEGRITY_CHECK_DRAW_AFTER,
} stage_renderer_integrity_checkpoint_t;

enum {
    STAGE_RENDERER_INTEGRITY_FLAG_INITIALIZED_FALSE = 1u << 0,
    STAGE_RENDERER_INTEGRITY_FLAG_PREFIX_CANARY = 1u << 1,
    STAGE_RENDERER_INTEGRITY_FLAG_SUFFIX_CANARY = 1u << 2,
    STAGE_RENDERER_INTEGRITY_FLAG_CANDIDATE_CAPACITY = 1u << 3,
    STAGE_RENDERER_INTEGRITY_FLAG_REGION_TMEM = 1u << 4,
};

typedef struct {
    bool initialized;
    uint32_t candidate_index;
    uint32_t candidate_count;
    uint32_t candidate_capacity;
    int16_t camera_x;
    int16_t camera_y;
    uint8_t page;
    uint8_t palette_bank;
    uint8_t source_u;
    uint8_t source_v;
    uint16_t region_width;
    uint16_t region_height;
    uint32_t region_bytes;
    uint32_t flags;
} stage_renderer_integrity_context_t;

typedef struct {
    uintptr_t renderer_address;
    const uint32_t *prefix_canary;
    const uint32_t *suffix_canary;
    uint32_t prefix_words;
    uint32_t suffix_words;
    uint32_t canary_value;
    uint32_t check_count;
    uint32_t failure_count;
    bool has_last_initialized;
    bool last_initialized;
    bool transition_captured;
    bool report_emitted;
    stage_renderer_integrity_checkpoint_t last_checkpoint;
    stage_renderer_integrity_checkpoint_t last_success_checkpoint;
    stage_renderer_integrity_checkpoint_t first_failure_checkpoint;
    stage_renderer_integrity_checkpoint_t first_transition_checkpoint;
    stage_renderer_integrity_context_t last_context;
    stage_renderer_integrity_context_t last_success_context;
    stage_renderer_integrity_context_t first_failure_context;
    stage_renderer_integrity_context_t first_transition_context;
} stage_renderer_integrity_state_t;

void stage_renderer_integrity_init(
    stage_renderer_integrity_state_t *state, uintptr_t renderer_address,
    const uint32_t *prefix_canary, uint32_t prefix_words,
    const uint32_t *suffix_canary, uint32_t suffix_words,
    uint32_t canary_value);

bool stage_renderer_integrity_check(
    stage_renderer_integrity_state_t *state,
    stage_renderer_integrity_checkpoint_t checkpoint,
    const stage_renderer_integrity_context_t *context);

const char *stage_renderer_integrity_checkpoint_name(
    stage_renderer_integrity_checkpoint_t checkpoint);

#endif

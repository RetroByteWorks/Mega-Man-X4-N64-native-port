#include <assert.h>
#include <stdint.h>
#include <stdio.h>

#include "stage_renderer_integrity.h"

static stage_renderer_integrity_context_t context(bool initialized)
{
    return (stage_renderer_integrity_context_t){
        .initialized = initialized,
        .candidate_count = 4,
        .candidate_capacity = 8,
        .camera_x = 1500,
        .camera_y = 251,
        .page = 2,
        .palette_bank = 0x57,
        .source_u = 32,
        .source_v = 64,
        .region_width = 32,
        .region_height = 16,
        .region_bytes = 256,
    };
}

int main(void)
{
    uint32_t prefix[2] = { 0x51A7C0DEu, 0x51A7C0DEu };
    uint32_t suffix[2] = { 0x51A7C0DEu, 0x51A7C0DEu };
    stage_renderer_integrity_state_t state;
    stage_renderer_integrity_context_t valid = context(true);
    stage_renderer_integrity_context_t invalid = context(false);

    stage_renderer_integrity_init(&state, 0x80001000u, prefix, 2,
                                  suffix, 2, 0x51A7C0DEu);
    assert(stage_renderer_integrity_check(
        &state, STAGE_RENDERER_INTEGRITY_CHECK_INIT, &valid));
    assert(!stage_renderer_integrity_check(
        &state, STAGE_RENDERER_INTEGRITY_CHECK_CAMERA_AFTER, &invalid));
    assert(state.failure_count == 1);
    assert(state.transition_captured);
    assert(state.first_transition_checkpoint ==
           STAGE_RENDERER_INTEGRITY_CHECK_CAMERA_AFTER);
    assert(state.first_failure_context.camera_x == 1500);
    assert(state.first_failure_context.camera_y == 251);

    invalid = valid;
    invalid.candidate_count = 9;
    assert(!stage_renderer_integrity_check(
        &state, STAGE_RENDERER_INTEGRITY_CHECK_CANDIDATES_AFTER, &invalid));
    assert(state.failure_count == 2);

    invalid = valid;
    suffix[0] ^= 1u;
    assert(!stage_renderer_integrity_check(
        &state, STAGE_RENDERER_INTEGRITY_CHECK_REGION_AFTER, &invalid));
    assert(state.failure_count == 3);
    assert((state.last_context.flags &
            STAGE_RENDERER_INTEGRITY_FLAG_SUFFIX_CANARY) != 0);

    puts("stage renderer integrity tests passed");
    return 0;
}

#include "stage_renderer_integrity.h"

static bool canary_matches(const uint32_t *canary, uint32_t words,
                           uint32_t expected)
{
    if (!canary) {
        return false;
    }
    for (uint32_t index = 0; index < words; index++) {
        if (canary[index] != expected) {
            return false;
        }
    }
    return true;
}

static bool context_is_valid(const stage_renderer_integrity_context_t *context)
{
    return context && context->candidate_count <= context->candidate_capacity &&
           context->region_bytes <= 2048u;
}

void stage_renderer_integrity_init(
    stage_renderer_integrity_state_t *state, uintptr_t renderer_address,
    const uint32_t *prefix_canary, uint32_t prefix_words,
    const uint32_t *suffix_canary, uint32_t suffix_words,
    uint32_t canary_value)
{
    if (!state) {
        return;
    }
    *state = (stage_renderer_integrity_state_t){
        .renderer_address = renderer_address,
        .prefix_canary = prefix_canary,
        .suffix_canary = suffix_canary,
        .prefix_words = prefix_words,
        .suffix_words = suffix_words,
        .canary_value = canary_value,
        .last_checkpoint = STAGE_RENDERER_INTEGRITY_CHECK_BIND,
        .last_success_checkpoint = STAGE_RENDERER_INTEGRITY_CHECK_BIND,
        .first_failure_checkpoint = STAGE_RENDERER_INTEGRITY_CHECK_BIND,
        .first_transition_checkpoint = STAGE_RENDERER_INTEGRITY_CHECK_BIND,
    };
}

bool stage_renderer_integrity_check(
    stage_renderer_integrity_state_t *state,
    stage_renderer_integrity_checkpoint_t checkpoint,
    const stage_renderer_integrity_context_t *context)
{
    uint32_t flags = context ? context->flags : 0;
    bool valid;

    if (!state || !context) {
        return false;
    }

    state->check_count++;
    state->last_checkpoint = checkpoint;
    state->last_context = *context;
    if (!context->initialized) {
        flags |= STAGE_RENDERER_INTEGRITY_FLAG_INITIALIZED_FALSE;
    }
    if (!canary_matches(state->prefix_canary, state->prefix_words,
                       state->canary_value)) {
        flags |= STAGE_RENDERER_INTEGRITY_FLAG_PREFIX_CANARY;
    }
    if (!canary_matches(state->suffix_canary, state->suffix_words,
                       state->canary_value)) {
        flags |= STAGE_RENDERER_INTEGRITY_FLAG_SUFFIX_CANARY;
    }
    if (context->candidate_count > context->candidate_capacity) {
        flags |= STAGE_RENDERER_INTEGRITY_FLAG_CANDIDATE_CAPACITY;
    }
    if (context->region_bytes > 2048u) {
        flags |= STAGE_RENDERER_INTEGRITY_FLAG_REGION_TMEM;
    }
    state->last_context.flags = flags;

    if (state->has_last_initialized && state->last_initialized &&
        !context->initialized && !state->transition_captured) {
        state->transition_captured = true;
        state->first_transition_checkpoint = checkpoint;
        state->first_transition_context = state->last_context;
    }
    state->has_last_initialized = true;
    state->last_initialized = context->initialized;

    valid = flags == 0 && context_is_valid(context);
    if (valid) {
        state->last_success_checkpoint = checkpoint;
        state->last_success_context = state->last_context;
        return true;
    }

    state->failure_count++;
    if (state->failure_count == 1) {
        state->first_failure_checkpoint = checkpoint;
        state->first_failure_context = state->last_context;
    }
    return false;
}

const char *stage_renderer_integrity_checkpoint_name(
    stage_renderer_integrity_checkpoint_t checkpoint)
{
    switch (checkpoint) {
    case STAGE_RENDERER_INTEGRITY_CHECK_BIND: return "bind";
    case STAGE_RENDERER_INTEGRITY_CHECK_INIT: return "init";
    case STAGE_RENDERER_INTEGRITY_CHECK_CAMERA_BEFORE: return "camera-before";
    case STAGE_RENDERER_INTEGRITY_CHECK_CAMERA_AFTER: return "camera-after";
    case STAGE_RENDERER_INTEGRITY_CHECK_PALETTE_BEFORE: return "palette-before";
    case STAGE_RENDERER_INTEGRITY_CHECK_PALETTE_AFTER: return "palette-after";
    case STAGE_RENDERER_INTEGRITY_CHECK_CANDIDATES_BEFORE: return "candidates-before";
    case STAGE_RENDERER_INTEGRITY_CHECK_CANDIDATES_AFTER: return "candidates-after";
    case STAGE_RENDERER_INTEGRITY_CHECK_REGION_BEFORE: return "region-before";
    case STAGE_RENDERER_INTEGRITY_CHECK_REGION_AFTER: return "region-after";
    case STAGE_RENDERER_INTEGRITY_CHECK_TEXTURE_BEFORE: return "texture-before";
    case STAGE_RENDERER_INTEGRITY_CHECK_TEXTURE_AFTER: return "texture-after";
    case STAGE_RENDERER_INTEGRITY_CHECK_REBIND_BEFORE: return "rebind-before";
    case STAGE_RENDERER_INTEGRITY_CHECK_REBIND_AFTER: return "rebind-after";
    case STAGE_RENDERER_INTEGRITY_CHECK_DRAW_BEFORE: return "draw-before";
    case STAGE_RENDERER_INTEGRITY_CHECK_DRAW_AFTER: return "draw-after";
    default: return "unknown";
    }
}

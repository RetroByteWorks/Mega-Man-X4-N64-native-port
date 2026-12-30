#ifndef MMX4_REJECTION_FEEDBACK_AUDIO_H
#define MMX4_REJECTION_FEEDBACK_AUDIO_H

#include <stdbool.h>
#include <stdint.h>
#include <libdragon.h>

#include "audio_runtime.h"

typedef struct {
    audio_runtime_t runtime;
    wav64_t sound;
    bool sound_ready;
    bool has_last_token;
    uint32_t last_token;
} rejection_feedback_audio_t;

bool rejection_feedback_audio_init(rejection_feedback_audio_t *audio);
void rejection_feedback_audio_service(rejection_feedback_audio_t *audio);
void rejection_feedback_audio_play(rejection_feedback_audio_t *audio,
                                   int16_t world_x, int16_t camera_world_x,
                                   uint32_t token);
void rejection_feedback_audio_shutdown(rejection_feedback_audio_t *audio);

#endif

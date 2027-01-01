#ifndef MMX4_REJECTION_FEEDBACK_AUDIO_H
#define MMX4_REJECTION_FEEDBACK_AUDIO_H

#include <stdbool.h>
#include <stdint.h>
#include <libdragon.h>

#include "audio_runtime.h"

typedef struct {
    audio_runtime_t runtime;
    wav64_t sound;
    wav64_t ready_sound;
    wav64_t normal_x_beam_sound;
    wav64_t zero_beam_sound;
    wav64_t health_pickup_sound;
    bool sound_ready;
    bool stage_entry_sounds_ready;
    bool has_last_token;
    uint32_t last_token;
    bool ready_played;
    bool beam_played;
    bool health_pickup_sound_ready;
} rejection_feedback_audio_t;

bool rejection_feedback_audio_init(rejection_feedback_audio_t *audio);
void rejection_feedback_audio_service(rejection_feedback_audio_t *audio);
void rejection_feedback_audio_play(rejection_feedback_audio_t *audio,
                                   int16_t world_x, int16_t camera_world_x,
                                   uint32_t token);
void rejection_feedback_audio_play_ready(rejection_feedback_audio_t *audio);
void rejection_feedback_audio_play_beam(rejection_feedback_audio_t *audio,
                                        uint8_t character);
void rejection_feedback_audio_play_health_pickup(
    rejection_feedback_audio_t *audio);
void rejection_feedback_audio_reset_stage_entry(
    rejection_feedback_audio_t *audio);
void rejection_feedback_audio_shutdown(rejection_feedback_audio_t *audio);

#endif

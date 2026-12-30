#include "rejection_feedback_audio.h"

#include <libdragon.h>

#define REJECTION_FEEDBACK_AUDIO_CHANNEL 2
#define REJECTION_FEEDBACK_AUDIO_VOLUME (110.0f / 127.0f)

bool rejection_feedback_audio_init(rejection_feedback_audio_t *audio)
{
    if (!audio || !audio_runtime_init(&audio->runtime)) {
        return false;
    }
    *audio = (rejection_feedback_audio_t){
        .runtime = audio->runtime,
    };
    wav64_open(&audio->sound, "rom:/audio/core_rejection.wav64");
    audio->sound_ready = true;
    return true;
}

void rejection_feedback_audio_service(rejection_feedback_audio_t *audio)
{
    if (audio) {
        audio_runtime_service(&audio->runtime);
    }
}

void rejection_feedback_audio_play(rejection_feedback_audio_t *audio,
                                   int16_t world_x, int16_t camera_world_x,
                                   uint32_t token)
{
    int screen_x;
    float left;
    float right;

    if (!audio || !audio->sound_ready || !audio->runtime.initialized ||
        (audio->has_last_token && audio->last_token == token)) {
        return;
    }
    audio->has_last_token = true;
    audio->last_token = token;

    /* func_800154E8 uses the weapon's background-relative X for a 5..27
     * pan position and tone volume 0x6E. Camera-relative world X is the N64
     * equivalent of that background-relative coordinate. */
    screen_x = world_x - camera_world_x;
    if (screen_x < 5) {
        screen_x = 5;
    } else if (screen_x > 27) {
        screen_x = 27;
    }
    if (screen_x < 17) {
        left = REJECTION_FEEDBACK_AUDIO_VOLUME * (screen_x / 16.0f);
        right = REJECTION_FEEDBACK_AUDIO_VOLUME;
    } else {
        left = REJECTION_FEEDBACK_AUDIO_VOLUME;
        right = REJECTION_FEEDBACK_AUDIO_VOLUME * ((32 - screen_x) / 16.0f);
    }
    mixer_ch_set_vol(REJECTION_FEEDBACK_AUDIO_CHANNEL, left, right);
    wav64_play(&audio->sound, REJECTION_FEEDBACK_AUDIO_CHANNEL);
}

void rejection_feedback_audio_shutdown(rejection_feedback_audio_t *audio)
{
    if (!audio) {
        return;
    }
    mixer_ch_stop(REJECTION_FEEDBACK_AUDIO_CHANNEL);
    if (audio->runtime.initialized) {
        audio_runtime_shutdown(&audio->runtime);
    }
    audio->sound_ready = false;
}

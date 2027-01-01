#include "rejection_feedback_audio.h"

#include <libdragon.h>

#define REJECTION_FEEDBACK_AUDIO_CHANNEL 2
#define STAGE_ENTRY_AUDIO_CHANNEL 1
#define REJECTION_FEEDBACK_AUDIO_VOLUME (110.0f / 127.0f)
#define STAGE_ENTRY_READY_PATH "rom:/audio/stage_entry_ready.wav64"
#define STAGE_ENTRY_NORMAL_X_BEAM_PATH \
    "rom:/audio/stage_entry_normal_x_beam.wav64"
#define STAGE_ENTRY_ZERO_BEAM_PATH "rom:/audio/stage_entry_zero_beam.wav64"
#define HEALTH_PICKUP_AUDIO_PATH "rom:/audio/health_pickup.wav64"

enum {
    STAGE_ENTRY_AUDIO_CHARACTER_X = 0,
    STAGE_ENTRY_AUDIO_CHARACTER_ZERO = 2,
};

bool rejection_feedback_audio_init(rejection_feedback_audio_t *audio)
{
    if (!audio || !audio_runtime_init(&audio->runtime)) {
        return false;
    }
    *audio = (rejection_feedback_audio_t){
        .runtime = audio->runtime,
    };
    wav64_open(&audio->sound, "rom:/audio/core_rejection.wav64");
    wav64_open(&audio->ready_sound, STAGE_ENTRY_READY_PATH);
    wav64_open(&audio->normal_x_beam_sound,
               STAGE_ENTRY_NORMAL_X_BEAM_PATH);
    wav64_open(&audio->zero_beam_sound, STAGE_ENTRY_ZERO_BEAM_PATH);
    wav64_open(&audio->health_pickup_sound, HEALTH_PICKUP_AUDIO_PATH);
    audio->sound_ready = true;
    audio->stage_entry_sounds_ready = true;
    audio->health_pickup_sound_ready = true;
    mixer_ch_set_vol(STAGE_ENTRY_AUDIO_CHANNEL, 1.0f, 1.0f);
    return true;
}

void rejection_feedback_audio_play_health_pickup(
    rejection_feedback_audio_t *audio)
{
    if (!audio || !audio->health_pickup_sound_ready ||
        !audio->runtime.initialized) {
        return;
    }
    wav64_play(&audio->health_pickup_sound, REJECTION_FEEDBACK_AUDIO_CHANNEL);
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

void rejection_feedback_audio_play_ready(rejection_feedback_audio_t *audio)
{
    if (!audio || !audio->stage_entry_sounds_ready ||
        !audio->runtime.initialized || audio->ready_played) {
        return;
    }
    audio->ready_played = true;
    wav64_play(&audio->ready_sound, STAGE_ENTRY_AUDIO_CHANNEL);
}

void rejection_feedback_audio_play_beam(rejection_feedback_audio_t *audio,
                                        uint8_t character)
{
    wav64_t *sound;

    if (!audio || !audio->stage_entry_sounds_ready ||
        !audio->runtime.initialized || audio->beam_played) {
        return;
    }
    if (character == STAGE_ENTRY_AUDIO_CHARACTER_ZERO) {
        sound = &audio->zero_beam_sound;
    } else if (character == STAGE_ENTRY_AUDIO_CHARACTER_X) {
        sound = &audio->normal_x_beam_sound;
    } else {
        return;
    }
    audio->beam_played = true;
    wav64_play(sound, STAGE_ENTRY_AUDIO_CHANNEL);
}

void rejection_feedback_audio_reset_stage_entry(
    rejection_feedback_audio_t *audio)
{
    if (!audio) {
        return;
    }
    mixer_ch_stop(STAGE_ENTRY_AUDIO_CHANNEL);
    mixer_ch_stop(REJECTION_FEEDBACK_AUDIO_CHANNEL);
    audio->ready_played = false;
    audio->beam_played = false;
    audio->has_last_token = false;
    audio->last_token = 0;
}

void rejection_feedback_audio_shutdown(rejection_feedback_audio_t *audio)
{
    if (!audio) {
        return;
    }
    mixer_ch_stop(STAGE_ENTRY_AUDIO_CHANNEL);
    mixer_ch_stop(REJECTION_FEEDBACK_AUDIO_CHANNEL);
    if (audio->stage_entry_sounds_ready) {
        wav64_close(&audio->zero_beam_sound);
        wav64_close(&audio->normal_x_beam_sound);
        wav64_close(&audio->ready_sound);
        audio->stage_entry_sounds_ready = false;
    }
    if (audio->health_pickup_sound_ready) {
        wav64_close(&audio->health_pickup_sound);
        audio->health_pickup_sound_ready = false;
    }
    if (audio->sound_ready) {
        wav64_close(&audio->sound);
    }
    if (audio->runtime.initialized) {
        audio_runtime_shutdown(&audio->runtime);
    }
    audio->sound_ready = false;
}

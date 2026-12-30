#include "character_select_audio.h"

#define CHARACTER_SELECT_AUDIO_MUSIC \
    "rom:/audio/character_select_bgm.wav64"
#define CHARACTER_SELECT_AUDIO_NAVIGATION \
    "rom:/audio/character_select_navigation.wav64"
#define CHARACTER_SELECT_AUDIO_CONFIRMATION \
    "rom:/audio/character_select_confirmation.wav64"

#define CHARACTER_SELECT_AUDIO_MUSIC_CHANNEL 0
#define CHARACTER_SELECT_AUDIO_SFX_CHANNEL 2
#define CHARACTER_SELECT_AUDIO_MUSIC_VOLUME (112.0f / 127.0f)

bool character_select_audio_init(character_select_audio_t *audio)
{
    if (!audio || !audio_runtime_init(&audio->runtime)) {
        return false;
    }

    wav64_open(&audio->music, CHARACTER_SELECT_AUDIO_MUSIC);
    wav64_open(&audio->navigation, CHARACTER_SELECT_AUDIO_NAVIGATION);
    wav64_open(&audio->confirmation, CHARACTER_SELECT_AUDIO_CONFIRMATION);
    wav64_set_loop(&audio->music, true);
    mixer_ch_set_vol(CHARACTER_SELECT_AUDIO_MUSIC_CHANNEL,
                     CHARACTER_SELECT_AUDIO_MUSIC_VOLUME,
                     CHARACTER_SELECT_AUDIO_MUSIC_VOLUME);
    wav64_play(&audio->music, CHARACTER_SELECT_AUDIO_MUSIC_CHANNEL);
    audio->initialized = true;
    return true;
}

void character_select_audio_service(character_select_audio_t *audio)
{
    if (!audio || !audio->initialized) {
        return;
    }
    audio_runtime_service(&audio->runtime);
}

void character_select_audio_play_navigation(character_select_audio_t *audio)
{
    if (!audio || !audio->initialized) {
        return;
    }
    wav64_play(&audio->navigation, CHARACTER_SELECT_AUDIO_SFX_CHANNEL);
}

void character_select_audio_play_confirmation(character_select_audio_t *audio)
{
    if (!audio || !audio->initialized) {
        return;
    }
    wav64_play(&audio->confirmation, CHARACTER_SELECT_AUDIO_SFX_CHANNEL);
}

void character_select_audio_shutdown(character_select_audio_t *audio)
{
    if (!audio || !audio->initialized) {
        return;
    }
    mixer_ch_stop(CHARACTER_SELECT_AUDIO_MUSIC_CHANNEL);
    mixer_ch_stop(CHARACTER_SELECT_AUDIO_SFX_CHANNEL);
    wav64_close(&audio->confirmation);
    wav64_close(&audio->navigation);
    wav64_close(&audio->music);
    audio_runtime_shutdown(&audio->runtime);
    audio->initialized = false;
}

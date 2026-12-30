#ifndef MMX4_CHARACTER_SELECT_AUDIO_H
#define MMX4_CHARACTER_SELECT_AUDIO_H

#include <stdbool.h>
#include <libdragon.h>

#include "audio_runtime.h"

typedef struct {
    audio_runtime_t runtime;
    wav64_t music;
    wav64_t navigation;
    wav64_t confirmation;
    bool initialized;
} character_select_audio_t;

bool character_select_audio_init(character_select_audio_t *audio);
void character_select_audio_service(character_select_audio_t *audio);
void character_select_audio_play_navigation(character_select_audio_t *audio);
void character_select_audio_play_confirmation(character_select_audio_t *audio);
void character_select_audio_shutdown(character_select_audio_t *audio);

#endif

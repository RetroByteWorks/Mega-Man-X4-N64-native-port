#ifndef MMX4_TITLE_AUDIO_H
#define MMX4_TITLE_AUDIO_H

#include <stdbool.h>
#include <libdragon.h>

#include "audio_runtime.h"

typedef struct {
    audio_runtime_t runtime;
    wav64_t title_track;
    bool initialized;
} title_audio_t;

bool title_audio_init(title_audio_t *audio);
void title_audio_service(title_audio_t *audio);
void title_audio_shutdown(title_audio_t *audio);

#endif

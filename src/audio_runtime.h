#ifndef MMX4_AUDIO_RUNTIME_H
#define MMX4_AUDIO_RUNTIME_H

#include <stdbool.h>

typedef struct {
    bool initialized;
} audio_runtime_t;

bool audio_runtime_init(audio_runtime_t *runtime);
void audio_runtime_service(audio_runtime_t *runtime);
void audio_runtime_shutdown(audio_runtime_t *runtime);

#endif

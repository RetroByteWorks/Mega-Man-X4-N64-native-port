#include "audio_runtime.h"

#include <libdragon.h>

#define AUDIO_RUNTIME_OUTPUT_FREQUENCY 48000
#define AUDIO_RUNTIME_LATENCY_MS 160
#define AUDIO_RUNTIME_MIXER_CHANNELS 3

bool audio_runtime_init(audio_runtime_t *runtime)
{
    if (!runtime) {
        return false;
    }

    *runtime = (audio_runtime_t){ 0 };
    audio_init(AUDIO_RUNTIME_OUTPUT_FREQUENCY,
               AUDIO_INIT_LATENCY_MS(AUDIO_RUNTIME_LATENCY_MS));
    mixer_init(AUDIO_RUNTIME_MIXER_CHANNELS);
    wav64_init_compression(3);
    runtime->initialized = true;
    return true;
}

void audio_runtime_service(audio_runtime_t *runtime)
{
    short *buffer;

    if (!runtime || !runtime->initialized || !audio_can_write()) {
        return;
    }
    buffer = audio_write_begin();
    mixer_poll(buffer, audio_get_buffer_length());
    audio_write_end();
}

void audio_runtime_shutdown(audio_runtime_t *runtime)
{
    if (!runtime || !runtime->initialized) {
        return;
    }
    mixer_close();
    audio_close();
    runtime->initialized = false;
}

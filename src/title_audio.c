#include "title_audio.h"

#define TITLE_AUDIO_TRACK_PATH "rom:/audio/title_bgm5.wav64"
#define TITLE_AUDIO_OUTPUT_FREQUENCY 48000
#define TITLE_AUDIO_LATENCY_MS 160
#define TITLE_AUDIO_MIXER_CHANNELS 2
#define TITLE_AUDIO_CHANNEL 0

bool title_audio_init(title_audio_t *audio)
{
    if (!audio) {
        return false;
    }
    *audio = (title_audio_t){ 0 };

    /* BGM5_U.XA[0].wav64 is WAV64 Opus (format 3).  WAV64 keeps the
     * compressed stream in ROM and asks the mixer for data as playback runs. */
    audio_init(TITLE_AUDIO_OUTPUT_FREQUENCY,
               AUDIO_INIT_LATENCY_MS(TITLE_AUDIO_LATENCY_MS));
    mixer_init(TITLE_AUDIO_MIXER_CHANNELS);
    wav64_init_compression(3);
    wav64_open(&audio->title_track, TITLE_AUDIO_TRACK_PATH);
    mixer_ch_set_vol(TITLE_AUDIO_CHANNEL, 1.0f, 1.0f);
    wav64_play(&audio->title_track, TITLE_AUDIO_CHANNEL);
    audio->initialized = true;
    return true;
}

void title_audio_service(title_audio_t *audio)
{
    short *buffer;

    if (!audio || !audio->initialized || !audio_can_write()) {
        return;
    }
    buffer = audio_write_begin();
    mixer_poll(buffer, audio_get_buffer_length());
    audio_write_end();
}

void title_audio_shutdown(title_audio_t *audio)
{
    if (!audio || !audio->initialized) {
        return;
    }
    mixer_ch_stop(TITLE_AUDIO_CHANNEL);
    wav64_close(&audio->title_track);
    mixer_close();
    audio_close();
    audio->initialized = false;
}

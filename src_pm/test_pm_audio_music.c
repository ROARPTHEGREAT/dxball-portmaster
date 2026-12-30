#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

FILE *dxball_pm_fopen_ci(const char *path, const char *mode)
{
    return fopen(path, mode);
}

#include "pm_music.c"
#include "pm_audio.c"

static int test_repeated_play_keeps_position(void)
{
    uint8_t samples[] = {0, 255, 0, 255};
    NativeSoundBuffer buffer;
    memset(&buffer, 0, sizeof(buffer));
    buffer.samples = samples;
    buffer.bytes = sizeof(samples);
    buffer.frequency = 44100;
    buffer.channels = 1;
    buffer.bits = 8;
    buffers = &buffer;
    audio_sample_rate = 44100;
    audio_format = AUDIO_F32SYS;

    buffer_play((DxBallSoundBuffer *)&buffer, 0, 0, 1);
    float first[2] = {0};
    audio_mix(NULL, (Uint8 *)first, (int)sizeof(first));

    buffer_play((DxBallSoundBuffer *)&buffer, 0, 0, 1);
    float second[2] = {0};
    audio_mix(NULL, (Uint8 *)second, (int)sizeof(second));
    buffers = NULL;
    return first[0] < -0.9f && second[0] > 0.9f;
}

static int test_fractional_pitch_interpolates(void)
{
    uint8_t samples[] = {128, 255, 128};
    NativeSoundBuffer buffer;
    memset(&buffer, 0, sizeof(buffer));
    buffer.samples = samples;
    buffer.bytes = sizeof(samples);
    buffer.frequency = 22050;
    buffer.channels = 1;
    buffer.bits = 8;
    buffers = &buffer;
    audio_sample_rate = 44100;
    audio_format = AUDIO_F32SYS;

    buffer_play((DxBallSoundBuffer *)&buffer, 0, 0, 0);
    float output[4] = {0};
    audio_mix(NULL, (Uint8 *)output, (int)sizeof(output));
    buffers = NULL;
    return fabsf(output[0]) < 0.01f && output[2] > 0.4f && output[2] < 0.6f;
}

static int test_looping_pitch_keeps_fractional_phase(void)
{
    uint8_t samples[] = {0, 255};
    NativeSoundBuffer buffer;
    memset(&buffer, 0, sizeof(buffer));
    buffer.samples = samples;
    buffer.bytes = sizeof(samples);
    buffer.frequency = 66150;
    buffer.channels = 1;
    buffer.bits = 8;
    buffers = &buffer;
    audio_sample_rate = 44100;
    audio_format = AUDIO_F32SYS;

    buffer_play((DxBallSoundBuffer *)&buffer, 0, 0, 1);
    float first[4] = {0};
    audio_mix(NULL, (Uint8 *)first, (int)sizeof(first));
    float next[2] = {0};
    audio_mix(NULL, (Uint8 *)next, (int)sizeof(next));
    buffers = NULL;
    return next[0] > 0.9f;
}

static int test_s16_48khz_mixing_and_pan(void)
{
    int16_t pcm16[] = {16384, 16384, 16384, 16384};
    NativeSoundBuffer buffer;
    memset(&buffer, 0, sizeof(buffer));
    buffer.samples = (uint8_t *)pcm16;
    buffer.bytes = sizeof(pcm16);
    buffer.frequency = 48000;
    buffer.channels = 1;
    buffer.bits = 16;
    buffer.volume = 0;
    buffer.pan = 5000; /* panned right -> left attenuated by 50% */
    buffers = &buffer;
    audio_sample_rate = 48000;
    audio_format = AUDIO_S16SYS;

    buffer_play((DxBallSoundBuffer *)&buffer, 0, 0, 0);
    int16_t out[8] = {0};
    audio_mix(NULL, (Uint8 *)out, (int)sizeof(out));
    buffers = NULL;
    free(mix_scratch);
    mix_scratch = NULL;
    mix_scratch_frames = 0;
    return out[0] > 7000 && out[0] < 9000 && out[1] > 15000 && out[1] < 17000;
}

static int test_all_mds_tracks(const char *data_dir)
{
    static const char *const tracks[] = {
        "12FLIGHT.MDS", "ACKER-GS.MDS", "BRAIN.MDS",
        "ETHNO_PA.MDS", "FREEBEE.MDS", "GMFIGARO.MDS"
    };
    static const int rates[] = {44100, 48000};
    float buf[2400 * 2];

    for (size_t i = 0; i < sizeof(tracks) / sizeof(tracks[0]); ++i) {
        char path[512];
        snprintf(path, sizeof(path), "%s/%s", data_dir, tracks[i]);
        for (size_t r = 0; r < 2; ++r) {
            if (!dxball_load_music(path, 1)) {
                fprintf(stderr, "FAIL: load %s\n", path);
                return 0;
            }
            int nonzero = 0;
            double peak = 0.0;
            for (int c = 0; c < 40; ++c) {
                memset(buf, 0, sizeof(buf));
                dxball_sdl_music_mix(buf, 2400, rates[r]);
                for (int s = 0; s < 2400 * 2; ++s) {
                    if (!isfinite(buf[s])) {
                        fprintf(stderr, "FAIL: NaN in %s @ %d Hz\n", tracks[i], rates[r]);
                        dxball_close_music();
                        return 0;
                    }
                    double a = fabs((double)buf[s]);
                    if (a > 1e-4) ++nonzero;
                    if (a > peak) peak = a;
                }
            }
            dxball_close_music();
            if (nonzero < 1000 || peak <= 0.01) {
                fprintf(stderr, "FAIL: weak/silent %s @ %d Hz (nonzero=%d peak=%.4f)\n",
                    tracks[i], rates[r], nonzero, peak);
                return 0;
            }
            if (r == 1) {
                printf("  MDS %-13s @ 48kHz: nonzero=%d peak=%.3f OK\n", tracks[i], nonzero, peak);
            }
        }
    }
    return 1;
}

int main(int argc, char **argv)
{
    if (!test_repeated_play_keeps_position()) {
        fputs("FAIL: repeated_play_keeps_position\n", stderr);
        return 1;
    }
    if (!test_fractional_pitch_interpolates()) {
        fputs("FAIL: fractional_pitch_interpolates\n", stderr);
        return 1;
    }
    if (!test_looping_pitch_keeps_fractional_phase()) {
        fputs("FAIL: looping_pitch_keeps_fractional_phase\n", stderr);
        return 1;
    }
    if (!test_s16_48khz_mixing_and_pan()) {
        fputs("FAIL: s16_48khz_mixing_and_pan\n", stderr);
        return 1;
    }
    if (argc > 1 && !test_all_mds_tracks(argv[1])) {
        return 1;
    }
    puts("ALL AUDIO + GM MUSIC TESTS PASSED!");
    return 0;
}

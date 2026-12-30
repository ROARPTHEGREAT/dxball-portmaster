#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "midi.h"

void dxball_sdl_audio_lock(void);
void dxball_sdl_audio_unlock(void);
FILE *dxball_pm_fopen_ci(const char *path, const char *mode);

#define PM_MAX_VOICES 48
#define PM_TWO_PI 6.28318530717958647692

typedef struct MusicEvent {
    double time_sec;
    uint32_t word;
} MusicEvent;

typedef struct ChannelState {
    uint8_t program;
    uint8_t volume;
    uint8_t expression;
    uint8_t pan;
    uint8_t sustain;
    double pitch_bend; /* semitones */
} ChannelState;

typedef struct MusicVoice {
    double phase;
    double phase2;
    double base_freq;
    double age;
    double env;
    double vel_gain;
    double lp_state;
    double hp_prev_in;
    double hp_prev_out;
    int note;
    int channel;
    int program;
    int active;
    int released;
    int sustained;
} MusicVoice;

static MusicEvent *events;
static size_t event_count, event_index;
static double song_time_sec, song_duration_sec;
static int song_playing, song_looping;
static MusicVoice voices[PM_MAX_VOICES];
static ChannelState channels[16];
static uint32_t noise_state = 0x74a83d12u;

static uint32_t read_u32_le(const uint8_t *bytes)
{
    uint32_t value;
    memcpy(&value, bytes, 4);
    return value;
}

static void reset_channels(void)
{
    for (int i = 0; i < 16; ++i) {
        channels[i].program = 0;
        channels[i].volume = 100;
        channels[i].expression = 127;
        channels[i].pan = 64;
        channels[i].sustain = 0;
        channels[i].pitch_bend = 0.0;
    }
}

static void clear_voices(void)
{
    memset(voices, 0, sizeof(voices));
    reset_channels();
}

static void end_music(void)
{
    free(events);
    events = NULL;
    event_count = 0;
    event_index = 0;
    song_time_sec = 0.0;
    song_duration_sec = 0.0;
    song_playing = 0;
    song_looping = 0;
    clear_voices();
}

static double next_noise(void)
{
    noise_state = noise_state * 1664525u + 1013904223u;
    return ((double)(noise_state >> 16) / 32768.0) - 1.0;
}

static void note_off(int channel, int note)
{
    for (int i = 0; i < PM_MAX_VOICES; ++i) {
        if (voices[i].active && voices[i].channel == channel && voices[i].note == note) {
            if (channels[channel].sustain) {
                voices[i].sustained = 1;
            } else {
                voices[i].released = 1;
            }
        }
    }
}

static MusicVoice *alloc_voice(void)
{
    for (int i = 0; i < PM_MAX_VOICES; ++i) {
        if (!voices[i].active) return &voices[i];
    }
    /* Steal quietest released voice first, otherwise quietest active voice. */
    int best = 0;
    double best_score = 1e9;
    for (int i = 0; i < PM_MAX_VOICES; ++i) {
        double score = voices[i].env * voices[i].vel_gain + (voices[i].released ? 0.0 : 10.0);
        if (score < best_score) {
            best_score = score;
            best = i;
        }
    }
    return &voices[best];
}

static void apply_event(uint32_t word)
{
    int kind = (int)((word >> 24) & 0xffu);
    if (kind != 0) return;

    int status = (int)(word & 0xffu);
    int d1 = (int)((word >> 8) & 0xffu);
    int d2 = (int)((word >> 16) & 0xffu);
    int channel = status & 15;

    switch (status & 0xf0) {
    case 0x80:
        note_off(channel, d1);
        break;
    case 0x90:
        if (d2 == 0) {
            note_off(channel, d1);
            break;
        }
        {
            MusicVoice *v = alloc_voice();
            memset(v, 0, sizeof(*v));
            v->active = 1;
            v->note = d1;
            v->channel = channel;
            v->program = channels[channel].program;
            v->base_freq = 440.0 * pow(2.0, (double)(d1 - 69) / 12.0);
            v->vel_gain = pow((double)d2 / 127.0, 1.35);
            v->env = 0.0;
        }
        break;
    case 0xb0:
        switch (d1) {
        case 7:
            channels[channel].volume = (uint8_t)d2;
            break;
        case 10:
            channels[channel].pan = (uint8_t)d2;
            break;
        case 11:
            channels[channel].expression = (uint8_t)d2;
            break;
        case 64:
            channels[channel].sustain = (d2 >= 64) ? 1 : 0;
            if (!channels[channel].sustain) {
                for (int i = 0; i < PM_MAX_VOICES; ++i) {
                    if (voices[i].active && voices[i].channel == channel && voices[i].sustained) {
                        voices[i].sustained = 0;
                        voices[i].released = 1;
                    }
                }
            }
            break;
        case 120:
            for (int i = 0; i < PM_MAX_VOICES; ++i) {
                if (voices[i].channel == channel) voices[i].active = 0;
            }
            break;
        case 121:
            channels[channel].volume = 100;
            channels[channel].expression = 127;
            channels[channel].pan = 64;
            channels[channel].sustain = 0;
            channels[channel].pitch_bend = 0.0;
            break;
        case 123:
            for (int i = 0; i < PM_MAX_VOICES; ++i) {
                if (voices[i].active && voices[i].channel == channel) {
                    voices[i].sustained = 0;
                    voices[i].released = 1;
                }
            }
            break;
        default:
            break;
        }
        break;
    case 0xc0:
        channels[channel].program = (uint8_t)d1;
        break;
    case 0xe0:
        {
            int bend = ((d2 << 7) | d1) - 8192;
            channels[channel].pitch_bend = ((double)bend / 8192.0) * 2.0;
        }
        break;
    default:
        break;
    }
}

static double synth_drum(MusicVoice *v, double dt)
{
    double n = next_noise();
    double t = v->age;
    double out = 0.0;

    if (v->note == 35 || v->note == 36) {
        /* Kick drum: punchy downward pitch sweep */
        double freq = 46.0 + 115.0 * exp(-t * 38.0);
        v->phase += PM_TWO_PI * freq * dt;
        if (v->phase > PM_TWO_PI) v->phase -= PM_TWO_PI;
        double env = exp(-t * 11.0);
        double click = (t < 0.006) ? (n * 0.35 * (1.0 - t / 0.006)) : 0.0;
        out = (sin(v->phase) * 1.15 + click) * env;
        if (env < 0.002) v->active = 0;
    } else if (v->note == 38 || v->note == 40) {
        /* Snare: crisp body + bandpassed noise */
        double freq = 185.0 + 40.0 * exp(-t * 30.0);
        v->phase += PM_TWO_PI * freq * dt;
        if (v->phase > PM_TWO_PI) v->phase -= PM_TWO_PI;
        double hp = n - v->hp_prev_in + 0.72 * v->hp_prev_out;
        v->hp_prev_in = n;
        v->hp_prev_out = hp;
        double body_env = exp(-t * 18.0);
        double snap_env = exp(-t * 14.0);
        out = sin(v->phase) * 0.55 * body_env + hp * 0.65 * snap_env;
        if (snap_env < 0.002) v->active = 0;
    } else if (v->note == 39) {
        /* Hand clap: triple burst noise */
        double hp = n - v->hp_prev_in + 0.78 * v->hp_prev_out;
        v->hp_prev_in = n;
        v->hp_prev_out = hp;
        double env = exp(-t * 17.0);
        double burst = (t < 0.030 && fmod(t, 0.011) < 0.005) ? 1.2 : 0.75;
        out = hp * env * burst * 0.7;
        if (env < 0.002) v->active = 0;
    } else if (v->note == 42 || v->note == 44) {
        /* Closed / pedal hi-hat */
        double hp = n - v->hp_prev_in + 0.85 * v->hp_prev_out;
        v->hp_prev_in = n;
        v->hp_prev_out = hp;
        double env = exp(-t * 48.0);
        out = hp * env * 0.42;
        if (env < 0.002) v->active = 0;
    } else if (v->note == 46 || v->note == 49 || v->note == 51 ||
               v->note == 52 || v->note == 55 || v->note == 57 || v->note == 59) {
        /* Open hi-hat / crash / ride cymbal */
        double hp = n - v->hp_prev_in + 0.84 * v->hp_prev_out;
        v->hp_prev_in = n;
        v->hp_prev_out = hp;
        double decay = (v->note == 46) ? 11.0 : 3.2;
        double env = exp(-t * decay);
        v->phase += PM_TWO_PI * 523.0 * dt;
        v->phase2 += PM_TWO_PI * 787.0 * dt;
        double ring = 0.2 * sin(v->phase) * sin(v->phase2);
        out = (hp * 0.45 + ring) * env;
        if (env < 0.002) v->active = 0;
    } else if (v->note == 41 || v->note == 43 || v->note == 45 ||
               v->note == 47 || v->note == 48 || v->note == 50 ||
               (v->note >= 60 && v->note <= 66)) {
        /* Toms, congas, bongos, timbales */
        double pitch = (v->note >= 60) ? (220.0 + (v->note - 60) * 32.0) :
                                         (85.0 + (v->note - 41) * 14.0);
        double freq = pitch * (0.72 + 0.45 * exp(-t * 24.0));
        v->phase += PM_TWO_PI * freq * dt;
        if (v->phase > PM_TWO_PI) v->phase -= PM_TWO_PI;
        double env = exp(-t * 10.5);
        out = sin(v->phase) * env * 0.85;
        if (env < 0.002) v->active = 0;
    } else if (v->note == 56 || v->note == 67 || v->note == 68 || v->note == 76 || v->note == 77) {
        /* Cowbell / agogo / woodblock */
        double f1 = (v->note == 56) ? 540.0 : (620.0 + (v->note & 7) * 55.0);
        v->phase += PM_TWO_PI * f1 * dt;
        v->phase2 += PM_TWO_PI * (f1 * 1.48) * dt;
        double env = exp(-t * 22.0);
        out = (0.6 * sin(v->phase) + 0.4 * sin(v->phase2)) * env * 0.6;
        if (env < 0.002) v->active = 0;
    } else {
        /* Shaker / tambourine / cabasa / guiro / miscellaneous percussion */
        double hp = n - v->hp_prev_in + 0.80 * v->hp_prev_out;
        v->hp_prev_in = n;
        v->hp_prev_out = hp;
        double env = exp(-t * 26.0);
        out = hp * env * 0.35;
        if (env < 0.002) v->active = 0;
    }
    return out;
}

static double synth_melodic(MusicVoice *v, double dt)
{
    int p = v->program;
    double bend_ratio = (channels[v->channel].pitch_bend != 0.0) ?
        pow(2.0, channels[v->channel].pitch_bend / 12.0) : 1.0;
    double freq = v->base_freq * bend_ratio;
    if (freq > 14000.0) freq = 14000.0;

    /* Envelope parameters by GM program family */
    double attack_rate = 140.0;
    double decay_rate = 1.6;
    double sustain_level = 0.65;
    double release_rate = 12.0;

    if (p <= 15) {
        /* Piano, Electric Piano, Clavinet, Chromatic Percussion */
        attack_rate = 250.0;
        decay_rate = (p >= 8) ? 5.0 : 2.4;
        sustain_level = (p >= 8) ? 0.08 : 0.22;
        release_rate = 14.0;
    } else if (p <= 23) {
        /* Organs */
        attack_rate = 180.0;
        decay_rate = 0.3;
        sustain_level = 0.90;
        release_rate = 18.0;
    } else if (p <= 31 || p == 45 || p == 46 || (p >= 104 && p <= 111)) {
        /* Guitars, Pizzicato, Harp, Ethnic Plucked (Sitar, Kalimba) */
        attack_rate = 300.0;
        decay_rate = (p == 45) ? 9.0 : 4.2;
        sustain_level = 0.05;
        release_rate = 16.0;
    } else if (p <= 39) {
        /* Acoustic / Electric / Fretless / Synth Bass */
        attack_rate = 220.0;
        decay_rate = 2.8;
        sustain_level = 0.45;
        release_rate = 16.0;
    } else if (p == 47 || (p >= 112 && p <= 119)) {
        /* Timpani & melodic percussion */
        attack_rate = 320.0;
        decay_rate = 4.5;
        sustain_level = 0.0;
        release_rate = 10.0;
    } else if (p <= 55 || (p >= 88 && p <= 103)) {
        /* Strings, Choir, Pads */
        attack_rate = 22.0;
        decay_rate = 0.4;
        sustain_level = 0.82;
        release_rate = 5.5;
    } else if (p <= 79) {
        /* Brass, Sax, Woodwinds */
        attack_rate = 65.0;
        decay_rate = 0.8;
        sustain_level = 0.78;
        release_rate = 12.0;
    } else if (p <= 87) {
        /* Synth Leads */
        attack_rate = 180.0;
        decay_rate = 1.2;
        sustain_level = 0.72;
        release_rate = 14.0;
    } else {
        /* SFX (e.g. Gunshot 127) */
        attack_rate = 400.0;
        decay_rate = 8.0;
        sustain_level = 0.0;
        release_rate = 15.0;
    }

    if (v->released) {
        v->env *= exp(-release_rate * dt);
        if (v->env < 0.0015) {
            v->active = 0;
            return 0.0;
        }
    } else if (v->age < (1.0 / attack_rate)) {
        v->env += attack_rate * dt;
        if (v->env > 1.0) v->env = 1.0;
    } else {
        v->env = sustain_level + (v->env - sustain_level) * exp(-decay_rate * dt);
        if (sustain_level == 0.0 && v->env < 0.0015) {
            v->active = 0;
            return 0.0;
        }
    }

    /* Oscillator waveform by GM program family */
    v->phase += PM_TWO_PI * freq * dt;
    if (v->phase > PM_TWO_PI) v->phase -= PM_TWO_PI;

    double wave = 0.0;
    if (p == 127) {
        /* Gunshot SFX in BRAIN.MDS */
        double n = next_noise();
        v->lp_state += 0.25 * (n - v->lp_state);
        wave = v->lp_state * 1.4;
    } else if (p <= 15) {
        /* FM piano / bell brightness decaying with note age */
        double mod_idx = ((p >= 8) ? 2.2 : 1.15) * exp(-v->age * 5.0);
        double ratio = (p >= 8) ? 3.5 : 2.0;
        wave = sin(v->phase + mod_idx * sin(v->phase * ratio));
    } else if (p <= 23) {
        /* Drawbar organ */
        wave = 0.52 * sin(v->phase) + 0.26 * sin(v->phase * 2.0) +
               0.14 * sin(v->phase * 3.0) + 0.08 * sin(v->phase * 4.0);
    } else if (p <= 31 || p == 45 || p == 46 || (p >= 104 && p <= 111)) {
        /* Plucked guitar / sitar / harp / kalimba */
        double bright = exp(-v->age * 7.5);
        double mod_ratio = (p == 104) ? 3.0 : 2.0;
        wave = 0.72 * sin(v->phase + bright * 1.4 * sin(v->phase * mod_ratio)) +
               0.28 * sin(v->phase * 2.0) * bright;
    } else if (p <= 39) {
        /* Bass: rich warm fundamental + filtered saw harmonics */
        double bright = 0.35 + 0.65 * exp(-v->age * 5.5);
        wave = 0.65 * sin(v->phase) + 0.25 * sin(v->phase * 2.0) * bright +
               0.12 * sin(v->phase * 3.0) * bright;
    } else if (p == 47) {
        /* Timpani */
        double sweep = 1.0 + 0.22 * exp(-v->age * 24.0);
        v->phase2 += PM_TWO_PI * (freq * sweep) * dt;
        if (v->phase2 > PM_TWO_PI) v->phase2 -= PM_TWO_PI;
        wave = 0.85 * sin(v->phase2) + 0.20 * sin(v->phase2 * 1.5);
    } else if (p <= 55 || (p >= 88 && p <= 103)) {
        /* Strings / Choir / Pad: dual detuned chorus oscillators */
        v->phase2 += PM_TWO_PI * (freq * 1.0045) * dt;
        if (v->phase2 > PM_TWO_PI) v->phase2 -= PM_TWO_PI;
        double s1 = 0.62 * sin(v->phase) + 0.24 * sin(v->phase * 2.0) + 0.14 * sin(v->phase * 3.0);
        double s2 = 0.62 * sin(v->phase2) + 0.24 * sin(v->phase2 * 2.0) + 0.14 * sin(v->phase2 * 3.0);
        wave = 0.5 * (s1 + s2);
    } else if (p >= 72 && p <= 79) {
        /* Flute / Woodwind */
        wave = 0.82 * sin(v->phase) + 0.14 * sin(v->phase * 2.0) + 0.04 * sin(v->phase * 3.0);
    } else if (p <= 71) {
        /* Brass / Sax / Reed */
        double swell = 0.4 + 0.6 * (1.0 - exp(-v->age * 16.0));
        wave = 0.52 * sin(v->phase) + 0.26 * sin(v->phase * 2.0) * swell +
               0.15 * sin(v->phase * 3.0) * swell + 0.07 * sin(v->phase * 4.0) * swell;
    } else {
        /* Synth Lead (80-87): bright OPL/Amiga saw-FM */
        double saw = 1.0 - (v->phase / 3.14159265358979323846);
        v->lp_state += 0.35 * (saw - v->lp_state);
        wave = 0.55 * v->lp_state + 0.45 * sin(v->phase);
    }

    return wave * v->env;
}

void dxball_sdl_music_mix(float *output, int frames, int sample_rate)
{
    if (!song_playing || !events || !event_count || frames <= 0) return;
    if (sample_rate <= 0) sample_rate = 44100;
    double dt = 1.0 / (double)sample_rate;

    for (int frame = 0; frame < frames; ++frame) {
        while (event_index < event_count && events[event_index].time_sec <= song_time_sec) {
            apply_event(events[event_index++].word);
        }
        if (event_index == event_count && song_time_sec > song_duration_sec) {
            if (!song_looping) {
                song_playing = 0;
                break;
            }
            event_index = 0;
            song_time_sec = 0.0;
            clear_voices();
        }

        double left_sum = 0.0;
        double right_sum = 0.0;

        for (int i = 0; i < PM_MAX_VOICES; ++i) {
            MusicVoice *v = &voices[i];
            if (!v->active) continue;

            double sample = (v->channel == 9) ? synth_drum(v, dt) : synth_melodic(v, dt);
            v->age += dt;
            if (!v->active) continue;

            const ChannelState *ch = &channels[v->channel];
            double ch_gain = ((double)ch->volume / 127.0) * ((double)ch->expression / 127.0);
            double s = sample * v->vel_gain * ch_gain;

            /* Equal-power stereo panning from MIDI CC 10 */
            double pan_norm = (double)ch->pan / 127.0;
            double pan_l = cos(pan_norm * 1.5707963267948966);
            double pan_r = sin(pan_norm * 1.5707963267948966);

            left_sum += s * pan_l;
            right_sum += s * pan_r;
        }

        output[frame * 2] += (float)(left_sum * 0.16);
        output[frame * 2 + 1] += (float)(right_sum * 0.16);
        song_time_sec += dt;
    }
}

static int parse_mds(const uint8_t *bytes, size_t length)
{
    if (length < 32 || memcmp(bytes, "RIFF", 4) != 0 || memcmp(bytes + 8, "MIDS", 4) != 0) {
        return 0;
    }
    uint32_t division = 96, capacity = 0, flags = 0;
    const uint8_t *data = NULL;
    size_t data_length = 0;

    for (size_t offset = 12; offset + 8 <= length;) {
        uint32_t chunk = read_u32_le(bytes + offset + 4);
        offset += 8;
        if (chunk > length - offset) return 0;
        if (memcmp(bytes + offset - 8, "fmt ", 4) == 0 && chunk >= 12) {
            division = read_u32_le(bytes + offset);
            capacity = read_u32_le(bytes + offset + 4);
            flags = read_u32_le(bytes + offset + 8);
        }
        if (memcmp(bytes + offset - 8, "data", 4) == 0) {
            data = bytes + offset;
            data_length = chunk;
        }
        offset += (chunk + 1u) & ~1u;
    }

    if (!data || data_length < 4 || !division || !capacity) return 0;

    uint32_t blocks = read_u32_le(data);
    size_t offset = 4;
    uint32_t tempo = 500000;
    double current_sec = 0.0;
    size_t allocated = data_length / 8 + 1;
    MusicEvent *parsed = (MusicEvent *)calloc(allocated, sizeof(*parsed));
    if (!parsed) return 0;
    size_t count = 0;

    for (uint32_t block = 0; block < blocks; ++block) {
        if (offset + 8 > data_length) {
            free(parsed);
            return 0;
        }
        uint32_t block_bytes = read_u32_le(data + offset + 4);
        offset += 8;
        if (block_bytes > data_length - offset) {
            free(parsed);
            return 0;
        }
        size_t end = offset + block_bytes;
        while (offset + ((flags & 1u) ? 8u : 12u) <= end) {
            uint32_t delta = read_u32_le(data + offset);
            offset += 4;
            if (!(flags & 1u)) offset += 4;
            uint32_t word = read_u32_le(data + offset);
            offset += 4;
            uint32_t payload = (word & 0x80000000u) ? (((word & 0xffffffu) + 3u) & ~3u) : 0u;
            if (payload > end - offset) {
                free(parsed);
                return 0;
            }
            offset += payload;
            current_sec += (double)delta * (double)tempo / ((double)division * 1000000.0);
            if ((word >> 24) == 1u) {
                uint32_t new_tempo = word & 0xffffffu;
                if (new_tempo > 0) tempo = new_tempo;
            } else if (count < allocated) {
                parsed[count].time_sec = current_sec;
                parsed[count++].word = word;
            }
        }
        offset = end;
    }

    if (!count) {
        free(parsed);
        return 0;
    }
    events = parsed;
    event_count = count;
    song_duration_sec = current_sec + 1.0;
    return 1;
}

DxBallInt dxball_load_music(const char *path, DxBallInt play)
{
    FILE *file = dxball_pm_fopen_ci(path, "rb");
    if (!file) return 0;
    if (fseek(file, 0, SEEK_END) != 0) {
        fclose(file);
        return 0;
    }
    long length = ftell(file);
    if (length <= 0 || length > 1000000 || fseek(file, 0, SEEK_SET) != 0) {
        fclose(file);
        return 0;
    }
    uint8_t *bytes = (uint8_t *)malloc((size_t)length);
    if (!bytes) {
        fclose(file);
        return 0;
    }
    int read_ok = fread(bytes, 1, (size_t)length, file) == (size_t)length;
    fclose(file);

    dxball_sdl_audio_lock();
    end_music();
    int parsed = read_ok && parse_mds(bytes, (size_t)length);
    song_playing = parsed && play;
    song_looping = 1;
    dxball_sdl_audio_unlock();
    free(bytes);
    return parsed;
}

void dxball_resume_music(void)
{
    dxball_sdl_audio_lock();
    if (events) song_playing = 1;
    dxball_sdl_audio_unlock();
}

void dxball_pause_music(void)
{
    dxball_sdl_audio_lock();
    song_playing = 0;
    dxball_sdl_audio_unlock();
}

void dxball_restart_music(void)
{
    dxball_sdl_audio_lock();
    if (events) {
        song_time_sec = 0.0;
        event_index = 0;
        clear_voices();
        song_playing = 1;
    }
    dxball_sdl_audio_unlock();
}

void dxball_close_music(void)
{
    dxball_sdl_audio_lock();
    end_music();
    dxball_sdl_audio_unlock();
}

int dxball_sdl_music_is_playing(void)
{
    return song_playing;
}

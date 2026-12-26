// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// Sound: the engine's sound_effect and song on a small mixer. The effects
// are WAV files of 8 bits, mixed as they are. The music is HMI, which the
// engine's own load_hmi() turns into MIDI, on an emulated OPL3
// (components/opl) with Freedoom's instruments.

#include <math.h>
#include <string.h>

#include "common.h"

#include "ab_platform.h"
#include "genmidi_freedoom.h"
#include "opl_midi.h"
#include "sdlport/hmi.h"
#include "sdlport/sound.h"
#include "specs.h"

struct Mix_Chunk {
    uint8_t* file;   // the whole WAV file
    uint8_t* data;   // its samples, unsigned 8 bit
    uint32_t count;
    uint32_t step;   // samples of the file for one of ours, 16.16
    bool     gone;   // the engine has let go of it; free when silent
    Mix_Chunk* next;  // in the list of those
};

struct Mix_Music {
    midi_file_t* midi;
};

namespace {

const int VOICES = 24;
struct voice_t {
    Mix_Chunk* chunk;  // NULL: free
    uint32_t   at;     // the sample
    uint32_t   part;   // and the 16 bits behind the point
    int        left, right;  // 0 to 256
};

voice_t    voices[VOICES];
Mix_Chunk* gone;
bool       enabled;

midi_file_t* current;  // the song that sounds
int          music_gain;     // of opl_chip_render: 128 is 1
int          fade;           // samples left of a fade out, 0: none
const int    FADE = ABP_AUDIO_RATE / 10;

uint32_t mix_us, mix_worst;

int32_t mixed[1024 * 2];

void mix_music(int32_t* out, int frames) {
    if (current == NULL) {
        return;
    }
    const int gain = fade > 0 ? (int)((int64_t)music_gain * fade / FADE) : music_gain;
    if (!midi_file_render(current, out, frames, ABP_AUDIO_RATE, gain)) {
        current = NULL;
    }
    if (fade > 0 && (fade -= frames) <= 0) {
        fade    = 0;
        current = NULL;
        opl_midi_all_off();
    }
}

void mix_voice(voice_t* v, int32_t* out, int frames) {
    const uint8_t* data = v->chunk->data;
    const uint32_t last = v->chunk->count - 1, step = v->chunk->step;
    uint32_t       at = v->at, part = v->part;
    for (int i = 0; i < frames; i++) {
        if (at >= last) {
            v->chunk = NULL;
            return;
        }
        const int32_t a = data[at] - 128, b = data[at + 1] - 128;
        const int32_t s = a * 256 + (b - a) * (int32_t)(part >> 8);  // 16 bit
        out[2 * i] += (s * v->left) >> 8;
        out[2 * i + 1] += (s * v->right) >> 8;
        part += step;
        at += part >> 16;
        part &= 0xffff;
    }
    v->at   = at;
    v->part = part;
}

// Loud moments (several explosions at once) are bent, not cut off: above
// 3/4 of the full scale a step of 4 becomes 1.
int16_t squeeze(int32_t s) {
    const int32_t KNEE = 24576;
    if (s > KNEE) {
        s = Min(KNEE + (s - KNEE) / 4, 32767);
    } else if (s < -KNEE) {
        s = Max(-KNEE + (s + KNEE) / 4, -32768);
    }
    return (int16_t)s;
}

// On the audio task.
void fill(int16_t* samples, int frames) {
    const uint32_t start = abp_micros();
    abp_audio_lock();
    while (frames > 0) {
        const int n = Min(frames, 1024);
        memset(mixed, 0, (size_t)n * 8);
        mix_music(mixed, n);
        for (voice_t& v : voices) {
            if (v.chunk != NULL) {
                mix_voice(&v, mixed, n);
            }
        }
        for (int i = 0; i < 2 * n; i++) {
            samples[i] = squeeze(mixed[i]);
        }
        samples += 2 * n;
        frames -= n;
    }
    abp_audio_unlock();
    const uint32_t took = abp_micros() - start;
    mix_us += took;
    mix_worst = Max(mix_worst, took);
}

uint32_t le(const uint8_t* p, int bytes) {
    uint32_t v = 0;
    for (int i = 0; i < bytes; i++) {
        v |= (uint32_t)p[i] << (8 * i);
    }
    return v;
}

// Finds the samples in a WAV file. Only what the game has: 8 bit, mono.
bool find_samples(Mix_Chunk* c, uint32_t size) {
    const uint8_t* f = c->file;
    if (size < 12 || memcmp(f, "RIFF", 4) != 0 || memcmp(f + 8, "WAVE", 4) != 0) {
        return false;
    }
    uint32_t rate = 0;
    for (uint32_t at = 12; at + 8 <= size;) {
        uint32_t length = le(f + at + 4, 4);
        length          = Min(length, size - at - 8);
        if (memcmp(f + at, "fmt ", 4) == 0 && length >= 16) {
            if (le(f + at + 8, 2) != 1 || le(f + at + 10, 2) != 1 || le(f + at + 22, 2) != 8) {
                return false;
            }
            rate = le(f + at + 12, 4);
        } else if (memcmp(f + at, "data", 4) == 0) {
            c->data  = c->file + at + 8;
            c->count = length;
            c->step  = (uint32_t)(((uint64_t)rate << 16) / ABP_AUDIO_RATE);
            return rate > 0 && length > 1;
        }
        at += 8 + length + (length & 1);
    }
    return false;
}

// Frees the effects that the engine deleted and that are silent now.
void free_gone() {
    abp_audio_lock();
    for (Mix_Chunk** p = &gone; *p != NULL;) {
        Mix_Chunk* c    = *p;
        bool       used = false;
        for (const voice_t& v : voices) {
            used |= v.chunk == c;
        }
        if (used) {
            p = &c->next;
        } else {
            *p = c->next;
            free(c->file);
            free(c);
        }
    }
    abp_audio_unlock();
}

// Freedoom's GENMIDI bank (the Doom engine's format: port/genmidi_freedoom.h)
// as the bank of the Miles library, which opl_midi.c reads. Of an instrument
// with two voices only the first is taken.
void load_bank() {
    const int      COUNT = 175, ENTRY = 6, TIMBRE = 14;
    static uint8_t bank[COUNT * (ENTRY + TIMBRE) + 2];
    uint8_t*       entry = bank;
    uint32_t       at    = COUNT * ENTRY + 2;
    for (int i = 0; i < COUNT; i++) {
        const uint8_t* in    = genmidi_freedoom + 8 + i * 36;
        const uint8_t* v     = in + 4;
        const bool     drum  = i >= 128;
        // Note 0 of this format sounds as note 12 of MIDI.
        const int      shift = (int16_t)le(v + 14, 2) + 12;
        entry[0]             = (uint8_t)(drum ? i - 128 + 35 : i);
        entry[1]             = drum ? 127 : 0;
        entry[2]             = (uint8_t)at;
        entry[3]             = (uint8_t)(at >> 8);
        entry += ENTRY;
        const uint8_t timbre[TIMBRE] = {
            TIMBRE, 0, (uint8_t)(drum ? in[3] + 12 : shift),
            v[0],  (uint8_t)(v[4] | v[5]),   v[1], v[2], v[3], v[6],
            v[7],  (uint8_t)(v[11] | v[12]), v[8], v[9], v[10],
        };
        memcpy(bank + at, timbre, TIMBRE);
        at += TIMBRE;
    }
    entry[0] = entry[1] = 0xff;
    opl_midi_load_bank(bank, sizeof(bank));
}

}  // namespace

void ab_sound_stats(uint32_t* us, uint32_t* worst) {
    *us    = mix_us;
    *worst = mix_worst;
    mix_us = mix_worst = 0;
}

int sound_init(int argc, char** argv) {
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-nosound") == 0) {
            return 0;
        }
    }
    // The effects and the music are not free: a card may be without them.
    char path[200];
    int  found = 0;
    snprintf(path, sizeof(path), "%ssfx/ammo01.wav", get_filename_prefix());
    found |= access(path, R_OK) == 0 ? SFX_INITIALIZED : 0;
    snprintf(path, sizeof(path), "%smusic/intro.hmi", get_filename_prefix());
    found |= access(path, R_OK) == 0 ? MUSIC_INITIALIZED : 0;
    printf("Sound effects: %s, music: %s\n", found & SFX_INITIALIZED ? "yes" : "no",
           found & MUSIC_INITIALIZED ? "yes" : "no");
    if (found == 0) {
        return 0;
    }
    load_bank();
    enabled = abp_audio_start(fill);
    return enabled ? found : 0;
}

void sound_uninit() {
    if (enabled) {
        enabled = false;
        abp_audio_stop();
    }
}

sound_effect::sound_effect(char const* filename) : m_chunk(NULL) {
    if (!enabled) {
        return;
    }
    free_gone();
    jFILE fp(filename, "rb");
    if (fp.open_failure()) {
        printf("No sound effect %s\n", filename);
        return;
    }
    const int size = fp.file_size();
    m_chunk        = (Mix_Chunk*)calloc(1, sizeof(Mix_Chunk));
    m_chunk->file  = (uint8_t*)malloc((size_t)size + 1);
    if (m_chunk->file == NULL || fp.read(m_chunk->file, (size_t)size) != size ||
        !find_samples(m_chunk, (uint32_t)size)) {
        printf("Not a sound effect that this port knows: %s\n", filename);
        free(m_chunk->file);
        free(m_chunk);
        m_chunk = NULL;
    }
}

// The engine deletes the effects of a level when it loads the next one. What
// still sounds may end by itself.
sound_effect::~sound_effect() {
    if (m_chunk != NULL) {
        abp_audio_lock();
        m_chunk->next = gone;
        gone          = m_chunk;
        abp_audio_unlock();
        free_gone();
    }
}

// volume: 0 to 127. panpot: 0 is right, 128 the middle, 255 left. (The
// engine never gives another pitch than 128.)
void sound_effect::play(int volume, int, int panpot) {
    if (!enabled || m_chunk == NULL || volume <= 0) {
        return;
    }
    // 256 would be the full scale. The files use all of their 8 bits, and
    // several of them sound at once: a third of it.
    const int level = Min(volume, 127) * 2 / 3;
    const int left = level * Min(panpot, 128) / 128, right = level * Min(255 - panpot, 128) / 128;
    abp_audio_lock();
    voice_t* use = NULL;
    for (voice_t& v : voices) {
        if (v.chunk == m_chunk && v.at < 64) {
            // Eighteen ants wake up in one tick: the same samples on top of
            // each other are only louder. One voice, as loud as the nearest.
            v.left  = Max(v.left, left);
            v.right = Max(v.right, right);
            abp_audio_unlock();
            return;
        }
    }
    for (voice_t& v : voices) {
        if (v.chunk == NULL) {
            use = &v;
            break;
        }
        // All taken: the one that has played longest.
        if (use == NULL || v.at > use->at) {
            use = &v;
        }
    }
    *use = {m_chunk, 0, 0, left, right};
    abp_audio_unlock();
}

song::song(char const* filename) {
    Name    = strdup(filename);
    data    = NULL;
    song_id = 0;
    music   = NULL;
    rw      = NULL;

    char path[255];
    snprintf(path, sizeof(path), "%s%s", get_filename_prefix(), filename);
    uint32_t size = 0;
    data          = load_hmi(path, size);
    if (data != NULL) {
        music       = (Mix_Music*)calloc(1, sizeof(Mix_Music));
        music->midi = midi_file_open(data, size);
    }
    if (data == NULL || music->midi == NULL) {
        printf("No music %s\n", path);
    }
}

song::~song() {
    if (music != NULL) {
        abp_audio_lock();
        if (current != NULL && current == music->midi) {
            current = NULL;
            opl_midi_all_off();
        }
        abp_audio_unlock();
        midi_file_close(music->midi);
        free(music);
    }
    free(data);
    free(Name);
}

void song::play(unsigned char volume) {
    song_id = 1;
    if (!enabled || music == NULL || music->midi == NULL) {
        return;
    }
    abp_audio_lock();
    opl_midi_reset(ABP_AUDIO_RATE);
    midi_file_rewind(music->midi);
    fade    = 0;
    current = music->midi;
    abp_audio_unlock();
    set_volume(volume);
}

void song::stop(long) {
    song_id = 0;
    abp_audio_lock();
    if (music != NULL && current != NULL && current == music->midi && fade == 0) {
        fade = FADE;
    }
    abp_audio_unlock();
}

int song::playing() {
    // A song that could not be loaded "plays", or the engine would start it
    // again in each frame.
    return music == NULL || music->midi == NULL || !enabled || current == music->midi;
}

void song::set_volume(int volume) {
    music_gain = Max(0, Min(volume, 127));
}

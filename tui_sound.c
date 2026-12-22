#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "tui_sound.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>

#define SAMPLE_RATE 22050
#define BLOCK 352

typedef struct {
    const int16_t *samples;
    unsigned frames, cursor;
} Clip;

typedef struct {
    Clip track[2], fx[FX_COUNT];
    float gain, target, level[2], mix[2], duck;
    int start_delay;
} Mixer;

/* All assets are canonical 44-byte-header stereo PCM WAV resources.
 * LockResource gives a read-only view for the lifetime of the executable. */
static int load_clip(Clip *clip, int id)
{
    HMODULE module = GetModuleHandleW(NULL);
    HRSRC res = FindResourceW(module, MAKEINTRESOURCEW(id), MAKEINTRESOURCEW(10));
    const unsigned char *wav;
    DWORD bytes, size;
    if (!res) { return 0; }
    bytes = SizeofResource(module, res);
    wav = (const unsigned char *)LockResource(LoadResource(module, res));
    if (!wav || bytes < 48 || memcmp(wav, "RIFF", 4) ||
        memcmp(wav + 8, "WAVEfmt \x10\0\0\0\1\0\2\0", 16) ||
        memcmp(wav + 24, "\x22\x56\0\0", 4) ||
        memcmp(wav + 32, "\4\0\x10\0data", 8)) { return 0; }
    memcpy(&size, wav + 40, sizeof(size));
    if (size != bytes - 44 || size % 4) { return 0; }
    clip->samples = (const int16_t *)(wav + 44);
    clip->cursor = clip->frames = size / 4;
    return 1;
}

static int init_mixer(Mixer *m)
{
    int i;
    memset(m, 0, sizeof(*m));
    m->duck = 1.0f;
    for (i = 0; i < FX_COUNT; ++i) {
        if (!load_clip(&m->fx[i], 100 + i)) { return 0; }
    }
    for (i = 0; i < 2; ++i) {
        if (FindResourceW(NULL, MAKEINTRESOURCEW(200 + i), MAKEINTRESOURCEW(10)) &&
            !load_clip(&m->track[i], 200 + i)) { return 0; }
        m->track[i].cursor = 0;
    }
    return !!m->track[0].frames == !!m->track[1].frames;
}

static void mixer_settings(Mixer *m, int volume, int music, int effects, SoundScene scene)
{
    int i, game = scene == SOUND_ARENA || scene == SOUND_ALERT || scene == SOUND_RESULT;
    float level = scene == SOUND_RESULT || scene == SOUND_HANDOFF ? 0.55f : 1.0f;
    m->target = (float)volume / 100.0f;
    m->mix[0] = music && !game ? 0.44f * level : 0;
    m->mix[1] = music && game ? 0.65f * level : 0;
    if (!effects) {
        for (i = 0; i < FX_COUNT; ++i) { m->fx[i].cursor = m->fx[i].frames; }
        m->start_delay = 0;
    }
}

static void cue(Mixer *m, SoundCue effect)
{
    if ((unsigned)effect >= FX_COUNT) { return; }
    m->fx[effect].cursor = 0;
    if (effect == FX_BOOT) { m->start_delay = (int)m->fx[effect].frames * 3 / 4; }
    if (effect == FX_WIN || effect == FX_LOSE || effect == FX_BOOT) { m->duck = 0.24f; }
}

static int16_t pcm(float sample)
{
    return (int16_t)(sample < -32000 ? -32000 : sample > 32000 ? 32000 : sample);
}

static void render(Mixer *m, int16_t *out, int frames)
{
    int i, j;
    for (i = 0; i < frames; ++i) {
        float left = 0, right = 0;
        m->gain += (m->target - m->gain) * 0.012f;
        m->duck += (1 - m->duck) * 0.00009f;
        if (m->start_delay) { --m->start_delay; }
        else for (j = 0; j < 2; ++j) {
            Clip *c = &m->track[j];
            unsigned edge;
            float gain;
            if (!c->frames) { continue; }
            m->level[j] += (m->mix[j] - m->level[j]) * 0.00023f;
            if (m->level[j] < 0.00005f && !m->mix[j]) { m->level[j] = 0; continue; }
            /* Fade across scene changes, keep each track's playback position. */
            edge = c->cursor < c->frames / 2 ? c->cursor : c->frames - c->cursor;
            gain = m->level[j] * m->duck * (edge < 512 ? edge / 512.0f : 1.0f);
            left += c->samples[c->cursor * 2] * gain;
            right += c->samples[c->cursor * 2 + 1] * gain;
            if (++c->cursor == c->frames) { c->cursor = 0; }
        }
        for (j = 0; j < FX_COUNT; ++j) {
            Clip *c = &m->fx[j];
            if (c->cursor >= c->frames) { continue; }
            left += c->samples[c->cursor * 2];
            right += c->samples[c->cursor * 2 + 1];
            ++c->cursor;
        }
        *out++ = pcm(left * m->gain);
        *out++ = pcm(right * m->gain);
    }
}

/* Exercise the actual embedded samples, including builds without classroom music. */
int sound_selftest(void)
{
    Mixer m;
    int16_t data[BLOCK * 2];
    int i, j, k;
    if (!init_mixer(&m)) { return 0; }
    mixer_settings(&m, 70, 0, 1, SOUND_HALL);
    for (i = 0; i < FX_COUNT; ++i) {
        int audible = 0;
        cue(&m, (SoundCue)i);
        while (m.fx[i].cursor < m.fx[i].frames) {
            render(&m, data, BLOCK);
            for (j = 0; j < BLOCK * 2; ++j) { audible |= abs(data[j]) > 100; }
        }
        if (!audible) { return 0; }
    }
    for (i = 0; i < 2; ++i) {
        int stereo = 0;
        if (!m.track[i].frames) { continue; }
        mixer_settings(&m, 70, 1, 0, i ? SOUND_ARENA : SOUND_HALL);
        m.track[i].cursor = m.track[i].frames - 1;
        for (k = 0; k < 160; ++k) {
            render(&m, data, BLOCK);
            if (k < 120) { continue; }
            for (j = 0; j < BLOCK * 2; j += 2) {
                stereo |= abs(data[j] - data[j + 1]) > 8;
            }
        }
        if (!stereo || m.track[i].cursor != BLOCK * 160 - 1) { return 0; }
    }
    cue(&m, FX_BOOT);
    mixer_settings(&m, 70, 0, 0, SOUND_HALL);
    for (k = 0; k < 150; ++k) { render(&m, data, BLOCK); }
    for (i = 0; i < BLOCK * 2; ++i) { if (data[i]) { return 0; } }
    return 1;
}

#define AUDIO_BUFFERS 3
#define AUDIO_EVENTS 48

static struct {
    HWAVEOUT device;
    HANDLE wake, thread;
    CRITICAL_SECTION lock;
    WAVEHDR header[AUDIO_BUFFERS];
    int16_t data[AUDIO_BUFFERS][BLOCK * 2];
    Mixer mixer;
    int prepared, head, count;
    SoundCue effects[AUDIO_EVENTS];
    volatile LONG stopped, failed, volume, music, sfx, scene;
} sound;

static LONG atomic_read(volatile LONG *value)
{
    return InterlockedCompareExchange(value, 0, 0);
}

static DWORD WINAPI audio_thread(LPVOID unused)
{
    Mixer *s = &sound.mixer;
    (void)unused;
    while (!atomic_read(&sound.stopped)) {
        SoundCue pending[AUDIO_EVENTS];
        int i, count;
        int fx = (int)atomic_read(&sound.sfx);
        mixer_settings(s, (int)atomic_read(&sound.volume), (int)atomic_read(&sound.music), fx,
                       (SoundScene)atomic_read(&sound.scene));
        EnterCriticalSection(&sound.lock);
        count = sound.count;
        for (i = 0; i < count; i++) { pending[i] = sound.effects[(sound.head + i) % AUDIO_EVENTS]; }
        sound.head = sound.count = 0;
        LeaveCriticalSection(&sound.lock);
        if (fx) { for (i = 0; i < count; i++) { cue(s, pending[i]); } }
        for (i = 0; i < AUDIO_BUFFERS; i++) {
            if (!(sound.header[i].dwFlags & WHDR_INQUEUE)) {
                render(s, sound.data[i], BLOCK);
                if (waveOutWrite(sound.device, &sound.header[i], sizeof(WAVEHDR)) != MMSYSERR_NOERROR) {
                    InterlockedExchange(&sound.failed, 1);
                    return 0;
                }
            }
        }
        WaitForSingleObject(sound.wake, 32);
    }
    return 0;
}

int sound_open(int volume, int music, int effects)
{
    WAVEFORMATEX format;
    int i;
    if (!init_mixer(&sound.mixer)) { return 0; }
    memset(&format, 0, sizeof(format));
    format.wFormatTag = WAVE_FORMAT_PCM;
    format.nChannels = 2;
    format.nSamplesPerSec = SAMPLE_RATE;
    format.wBitsPerSample = 16;
    format.nBlockAlign = 4;
    format.nAvgBytesPerSec = 4 * SAMPLE_RATE;
    sound.wake = CreateEventW(NULL, FALSE, FALSE, NULL);
    if (!sound.wake) { return 0; }
    if (waveOutOpen(&sound.device, WAVE_MAPPER, &format, (DWORD_PTR)sound.wake, 0, CALLBACK_EVENT) != MMSYSERR_NOERROR) {
        CloseHandle(sound.wake);
        sound.wake = NULL;
        return 0;
    }
    InitializeCriticalSection(&sound.lock);

    sound_configure(volume, music, effects);
    for (i = 0; i < AUDIO_BUFFERS; i++) {
        sound.header[i].lpData = (LPSTR)sound.data[i];
        sound.header[i].dwBufferLength = sizeof(sound.data[i]);
        if (waveOutPrepareHeader(sound.device, &sound.header[i], sizeof(WAVEHDR)) != MMSYSERR_NOERROR) {
            sound_close();
            return 0;
        }
        sound.prepared++;
    }
    sound.thread = CreateThread(NULL, 0, audio_thread, NULL, 0, NULL);
    if (!sound.thread) { sound_close(); return 0; }
    return 1;
}

int sound_has_music(void) { return sound_available() && sound.mixer.track[0].frames != 0; }

int sound_available(void)
{
    return sound.thread != NULL && !atomic_read(&sound.failed);
}

void sound_configure(int volume, int music, int effects)
{
    InterlockedExchange(&sound.volume, volume);
    InterlockedExchange(&sound.music, music);
    InterlockedExchange(&sound.sfx, effects);
    if (sound.wake) { SetEvent(sound.wake); }
}

void sound_scene(SoundScene scene)
{
    InterlockedExchange(&sound.scene, scene);
    if (sound.wake) { SetEvent(sound.wake); }
}

void sound_play(SoundCue effect)
{
    if (!sound_available() || !atomic_read(&sound.sfx)) { return; }
    EnterCriticalSection(&sound.lock);
    if (sound.count == AUDIO_EVENTS) {
        sound.head = (sound.head + 1) % AUDIO_EVENTS;
        sound.count--;
    }
    sound.effects[(sound.head + sound.count++) % AUDIO_EVENTS] = effect;
    LeaveCriticalSection(&sound.lock);
    SetEvent(sound.wake);
}

void sound_close(void)
{
    int i;
    if (!sound.device) { return; }
    InterlockedExchange(&sound.stopped, 1);
    SetEvent(sound.wake);
    if (sound.thread) {
        WaitForSingleObject(sound.thread, INFINITE);
        CloseHandle(sound.thread);
    }
    waveOutReset(sound.device);
    for (i = 0; i < sound.prepared; i++) {
        waveOutUnprepareHeader(sound.device, &sound.header[i], sizeof(WAVEHDR));
    }
    waveOutClose(sound.device);
    DeleteCriticalSection(&sound.lock);
    CloseHandle(sound.wake);
    memset(&sound, 0, sizeof(sound));
}

#else
int sound_has_music(void) { return 0; }
int sound_open(int volume, int music, int effects) { (void)volume; (void)music; (void)effects; return 0; }
int sound_available(void) { return 0; }
void sound_configure(int volume, int music, int effects) { (void)volume; (void)music; (void)effects; }
void sound_scene(SoundScene scene) { (void)scene; }
void sound_play(SoundCue effect) { (void)effect; }
void sound_close(void) {}
#endif

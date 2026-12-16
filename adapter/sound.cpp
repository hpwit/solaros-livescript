// Sound for scripts, on SolarOS's synthesizer (the audio.voice service: 8
// voices sharing one sound, played by frequency):
//
//   synthWave(w)                      0 square, 1 triangle, 2 saw, 3 sine, 4 noise
//   synthEnvelope(a, d, s, r)         attack, decay, release in ms; sustain in %
//   synthFilter(cutoffHz, resonance)  a low-pass filter (resonance in %)
//   noteOn(note, velocity)            a MIDI note (60: middle C), velocity 1..127
//   noteOff(note), allNotesOff()
//   playMusic(tune, loop)             an MML tune, played in the background
//   stopMusic(), musicPlaying()
//
// playMusic() copies the tune and plays it on a worker of the thread service,
// while the script goes on (animation...). MML: up to 4 parts separated by
// ';', played together. In a part: notes c d e f g a b (+ or # sharp, -
// flat), each with an optional length (4: a quarter, 8: an eighth...) and
// dots; r a rest; o4 the octave, < and > one down and up; l8 the length of
// the notes that give none; t120 the tempo (quarters a minute); v100 the
// velocity (1..127); n60 a note by its number. Spaces are ignored.
//
// The voice service lets one caller at a time hold its session: every call
// goes through a mutex, so that main(), the script's tasks and the player
// share it. The music stops, and every note, when the script ends.
#include "livescript.h"
#include "binding.h"
#include "solar_os_native_synth_abi.h"
#include <limits.h>
#include <math.h>
#include <string.h>
#include <stdlib.h>

#define HAS(api, field) \
    ((api) != NULL && (api)->struct_size >= offsetof(__typeof__(*(api)), field) + sizeof((api)->field) && \
     (api)->field != NULL)

void livescriptStopIfRequested();

static const solar_os_native_voice_api_v1_t *voice = NULL;
static solar_os_native_handle_t session = 0;
static void *voiceMutex = NULL;
static bool said = false;
static solar_os_synth_voice_config_t patch;
static bool patchRead = false;
static bool patchNeedsRestore = false;
static bool soundPaused = false;
static int64_t pausedAt = 0;
static constexpr int MIDI_NOTES = 128;
static uint8_t manualNotes[MIDI_NOTES];

static bool voiceLock()
{
    return voiceMutex != NULL && ls.thread->mutex_lock(voiceMutex) == 0;
}

static void voiceUnlock()
{
    (void)ls.thread->mutex_unlock(voiceMutex);
}

// the session, opened at the first sound (under the lock)
static bool openVoiceLocked()
{
    if (session != 0)
        return true;
    if (voice == NULL)
    {
        if (!said)
        {
            said = true;
            livescriptPrint("sound: this firmware has no synthesizer (audio.voice)\r\n");
        }
        return false;
    }
    int r = voice->open(&session);
    if (r != 0)
    {
        session = 0;
        if (!said)
        {
            said = true;
            livescriptPrint("sound: could not open the synthesizer (%d)\r\n", r);
        }
        return false;
    }
    if (!patchRead)
    {
        // the synthesizer's defaults, then its sound in use if it says
        patch.waveform = SOLAR_OS_SYNTH_WAVE_SQUARE;
        patch.attack_ms = SOLAR_OS_SYNTH_VOICE_DEFAULT_ATTACK_MS;
        patch.decay_ms = SOLAR_OS_SYNTH_VOICE_DEFAULT_DECAY_MS;
        patch.sustain_percent = SOLAR_OS_SYNTH_VOICE_DEFAULT_SUSTAIN_PERCENT;
        patch.release_ms = SOLAR_OS_SYNTH_VOICE_DEFAULT_RELEASE_MS;
        patch.oscillator2.waveform = SOLAR_OS_SYNTH_WAVE_SQUARE;
        patch.filter.cutoff_hz = SOLAR_OS_SYNTH_VOICE_DEFAULT_FILTER_CUTOFF_HZ;
        patch.filter.decay_ms = SOLAR_OS_SYNTH_VOICE_DEFAULT_FILTER_DECAY_MS;
        patch.filter.attack_ms = SOLAR_OS_SYNTH_VOICE_DEFAULT_FILTER_ATTACK_MS;
        patch.filter.release_ms = SOLAR_OS_SYNTH_VOICE_DEFAULT_FILTER_RELEASE_MS;
    }
    if (!patchRead && HAS(voice, status))
    {
        solar_os_synth_voice_status_t status;
        memset(&status, 0, sizeof(status));
        if (voice->status(&status) == 0 && status.config.sustain_percent + status.config.attack_ms > 0)
            patch = status.config;
    }
    patchRead = true;
    return true;
}

static bool voiceReady()
{
    if (soundPaused || !openVoiceLocked())
        return false;
    if (patchNeedsRestore)
    {
        if (voice->configure(session, &patch) != 0)
            return false;
        patchNeedsRestore = false;
    }
    return true;
}

static int closeVoiceLocked()
{
    if (session == 0)
        return 0;
    const int result = voice->close(session);
    if (result != 0 && result != SOLAR_OS_NATIVE_ERROR_NOT_FOUND)
        return result;
    session = 0;
    patchNeedsRestore = patchRead;
    return 0;
}

// 440 Hz is note 69; the voices go from 20 to 8000 Hz
static int midiNote(int64_t note)
{
    return note < 0 ? 0 : note >= MIDI_NOTES ? MIDI_NOTES - 1 : (int)note;
}

static uint32_t noteHz(int note)
{
    float hz = 440.0f * powf(2.0f, (float)(note - 69) / 12.0f);
    if (hz < SOLAR_OS_SYNTH_VOICE_FREQUENCY_MIN_HZ)
        hz = SOLAR_OS_SYNTH_VOICE_FREQUENCY_MIN_HZ;
    if (hz > SOLAR_OS_SYNTH_VOICE_FREQUENCY_MAX_HZ)
        hz = SOLAR_OS_SYNTH_VOICE_FREQUENCY_MAX_HZ;
    return (uint32_t)(hz + 0.5f);
}

static void applyPatch()
{
    if (voiceReady())
        (void)voice->configure(session, &patch);
}

static void scriptSynthWave(int w)
{
    livescriptStopIfRequested();
    if (!voiceLock())
        return;
    if (voiceReady())
    {
        patch.waveform = (solar_os_synth_waveform_t)(w >= 0 && w <= 4 ? w : 0);
        applyPatch();
    }
    voiceUnlock();
}

static void scriptSynthEnvelope(int attack, int decay, int sustain, int release)
{
    livescriptStopIfRequested();
    if (!voiceLock())
        return;
    if (voiceReady())
    {
        const int maxMs = SOLAR_OS_SYNTH_VOICE_ENVELOPE_MAX_MS;
        patch.attack_ms = (uint32_t)(attack < 0 ? 0 : attack > maxMs ? maxMs : attack);
        patch.decay_ms = (uint32_t)(decay < 0 ? 0 : decay > maxMs ? maxMs : decay);
        patch.sustain_percent = (uint8_t)(sustain < 0 ? 0 : sustain > 100 ? 100 : sustain);
        patch.release_ms = (uint32_t)(release < 0 ? 0 : release > maxMs ? maxMs : release);
        applyPatch();
    }
    voiceUnlock();
}

static void scriptSynthFilter(int cutoff, int resonance)
{
    livescriptStopIfRequested();
    if (!voiceLock())
        return;
    if (voiceReady())
    {
        if (cutoff < (int)SOLAR_OS_SYNTH_VOICE_FILTER_CUTOFF_MIN_HZ)
            cutoff = SOLAR_OS_SYNTH_VOICE_FILTER_CUTOFF_MIN_HZ;
        if (cutoff > (int)SOLAR_OS_SYNTH_VOICE_FILTER_CUTOFF_MAX_HZ)
            cutoff = SOLAR_OS_SYNTH_VOICE_FILTER_CUTOFF_MAX_HZ;
        patch.filter.cutoff_hz = (uint32_t)cutoff;
        patch.filter.resonance_percent = (uint8_t)(resonance < 0 ? 0 : resonance > 100 ? 100 : resonance);
        applyPatch();
    }
    voiceUnlock();
}

static uint8_t noteVelocity(int velocity)
{
    return (uint8_t)(velocity < 1 ? 1 : velocity > 127 ? 127 : velocity);
}

static int noteOnLocked(uint32_t frequency, uint8_t velocity)
{
    if (!voiceReady())
        return SOLAR_OS_NATIVE_ERROR_NOT_SUPPORTED;
    return voice->note_on(session, frequency, velocity);
}

// ---- the background player ----

#define MUSIC_PARTS 4

namespace
{
struct Part
{
    const char *p = NULL;
    int octave = 4;
    int length = 4;
    int tempo = 120;
    int velocity = 100;
    int64_t nextUs = 0;
    uint32_t soundingHz = 0;
    int64_t offUs = 0;
    bool done = false;
};
} // namespace

static char *tune = NULL;
static bool loopTune = false;
// Control calls hold this through start/join. The worker only takes voiceMutex.
static void *playerMutex = NULL;
static void *worker = NULL;
static bool playing = false;
static bool stopping = false;
static Part parts[MUSIC_PARTS];
static int partCount = 0;

// The service has one voice per frequency. Another part or a manual note
// can still hold it after this caller releases it.
static void releasePitchLocked(uint32_t frequency)
{
    if (session == 0)
        return;
    for (int i = 0; i < partCount; i++)
        if (parts[i].soundingHz == frequency)
            return;
    for (int note = 0; note < MIDI_NOTES; note++)
        if (manualNotes[note] != 0 && noteHz(note) == frequency)
            return;
    (void)voice->note_off(session, frequency);
}

static void releasePartLocked(Part *part)
{
    const uint32_t frequency = part->soundingHz;
    part->soundingHz = 0;
    if (frequency != 0)
        releasePitchLocked(frequency);
}

static void scriptNoteOn(int note, int velocity)
{
    livescriptStopIfRequested();
    if (!voiceLock())
        return;
    const int midi = midiNote(note);
    const uint8_t level = noteVelocity(velocity);
    if (noteOnLocked(noteHz(midi), level) == 0)
        manualNotes[midi] = level;
    voiceUnlock();
}

static void scriptNoteOff(int note)
{
    livescriptStopIfRequested();
    if (!voiceLock())
        return;
    const int midi = midiNote(note);
    manualNotes[midi] = 0;
    releasePitchLocked(noteHz(midi));
    voiceUnlock();
}

static void scriptAllNotesOff()
{
    livescriptStopIfRequested();
    if (!voiceLock())
        return;
    memset(manualNotes, 0, sizeof(manualNotes));
    for (int i = 0; i < partCount; i++)
        parts[i].soundingHz = 0;
    if (session != 0)
        (void)voice->all_notes_off(session);
    voiceUnlock();
}

static int readNumber(const char **p, int fallback)
{
    if (**p < '0' || **p > '9')
        return fallback;
    int n = 0;
    while (**p >= '0' && **p <= '9')
    {
        const int digit = *(*p)++ - '0';
        n = n > (INT_MAX - digit) / 10 ? INT_MAX : n * 10 + digit;
    }
    return n;
}

// a note's (or rest's) length in microseconds: its number, then its dots
static int64_t lengthUs(Part *part, const char **p)
{
    int length = readNumber(p, part->length);
    if (length < 1)
        length = 1;
    // a whole note is 4 quarters; a quarter is 60 s / tempo
    int64_t us = (int64_t)240000000 / ((int64_t)part->tempo * length);
    if (us < 1000)
        us = 1000;
    int64_t add = us / 2;
    while (**p == '.')
    {
        (*p)++;
        us += add;
        add /= 2;
    }
    return us;
}

static void startParts(int64_t now)
{
    partCount = 0;
    const char *p = tune;
    while (p != NULL && partCount < MUSIC_PARTS)
    {
        parts[partCount] = Part{p};
        parts[partCount++].nextUs = now;
        p = strchr(p, ';');
        if (p != NULL)
            p++;
    }
}

// Read the next timed event, applying any settings before it. Note -1 is a rest.
static int64_t readEvent(Part *part, int *note)
{
    static const int semitone[7] = {9, 11, 0, 2, 4, 5, 7}; // a b c d e f g
    while (*part->p != '\0' && *part->p != ';')
    {
        char c = *part->p++;
        if (c >= 'A' && c <= 'Z')
            c = (char)(c - 'A' + 'a');
        if ((c >= 'a' && c <= 'g') || c == 'n')
        {
            int64_t midi;
            if (c == 'n')
                midi = readNumber(&part->p, 60);
            else
            {
                midi = ((int64_t)part->octave + 1) * 12 + semitone[c - 'a'];
                while (*part->p == '+' || *part->p == '#' || *part->p == '-')
                    midi += *part->p++ == '-' ? -1 : 1;
            }
            *note = midiNote(midi);
            return lengthUs(part, &part->p);
        }
        if (c == 'r' || c == 'p')
        {
            *note = -1;
            return lengthUs(part, &part->p);
        }
        else if (c == 'o')
            part->octave = readNumber(&part->p, 4);
        else if (c == '<' && part->octave > INT_MIN)
            part->octave--;
        else if (c == '>' && part->octave < INT_MAX)
            part->octave++;
        else if (c == 'l')
            part->length = readNumber(&part->p, 4);
        else if (c == 't')
        {
            part->tempo = readNumber(&part->p, 120);
            if (part->tempo < 20)
                part->tempo = 20;
        }
        else if (c == 'v')
            part->velocity = readNumber(&part->p, 100);
        // anything else (spaces, |): skipped
    }
    return 0;
}

static bool hasTimedEvents(const char *text)
{
    for (int i = 0; text != NULL && i < MUSIC_PARTS; i++)
    {
        Part part{text};
        int note;
        if (readEvent(&part, &note) != 0)
            return true;
        text = *part.p == ';' ? part.p + 1 : NULL;
    }
    return false;
}

static bool stepPart(Part *part, int64_t now)
{
    if (part->soundingHz != 0 && now >= part->offUs)
        releasePartLocked(part);
    while (!part->done && now >= part->nextUs)
    {
        int note;
        const int64_t us = readEvent(part, &note);
        if (us == 0)
        {
            part->done = true;
            break;
        }
        if (note >= 0)
        {
            releasePartLocked(part);
            const uint32_t frequency = noteHz(note);
            const int result = noteOnLocked(frequency, noteVelocity(part->velocity));
            if (result != 0)
            {
                livescriptPrint("sound: music stopped, synthesizer rejected a note (%d)\r\n", result);
                return false;
            }
            part->soundingHz = frequency;
            // held for 7/8 of its length: the same note twice is heard twice
            part->offUs = part->nextUs + us * 7 / 8;
        }
        part->nextUs += us;
    }
    return true;
}

static bool advanceMusicLocked(int64_t now, int64_t *next, bool *done)
{
    *next = now + 20000;
    *done = true;
    for (int i = 0; i < partCount; i++)
    {
        Part *part = &parts[i];
        if (!stepPart(part, now))
            return false;
        if (!part->done)
        {
            *done = false;
            if (part->nextUs < *next)
                *next = part->nextUs;
        }
        if (part->soundingHz != 0)
        {
            *done = false;
            if (part->offUs < *next)
                *next = part->offUs;
        }
    }
    return true;
}

static void player(void *arg)
{
    (void)arg;
    while (!__atomic_load_n(&stopping, __ATOMIC_ACQUIRE) && voiceLock())
    {
        if (__atomic_load_n(&stopping, __ATOMIC_ACQUIRE))
        {
            voiceUnlock();
            break;
        }
        if (soundPaused)
        {
            voiceUnlock();
            ls.time->sleep_ms(10);
            continue;
        }
        int64_t next;
        bool done;
        const int64_t now = ls.time->now_us();
        const bool ok = advanceMusicLocked(now, &next, &done);
        const bool repeat = ok && done && loopTune;
        if (repeat)
            startParts(now);
        voiceUnlock();
        if (!ok || (done && !repeat))
            break;
        const int64_t wait = repeat ? 0 : next - ls.time->now_us();
        ls.time->sleep_ms(wait > 1000 ? (uint32_t)(wait / 1000) : 1);
    }
    if (voiceLock())
    {
        for (int i = 0; i < partCount; i++)
            releasePartLocked(&parts[i]);
        voiceUnlock();
    }
    __atomic_store_n(&playing, false, __ATOMIC_RELEASE);
}

static void stopMusicLocked()
{
    if (worker == NULL)
        return;
    __atomic_store_n(&stopping, true, __ATOMIC_RELEASE);
    (void)ls.thread->worker_join(worker);
    worker = NULL;
    free(tune);
    tune = NULL;
    __atomic_store_n(&stopping, false, __ATOMIC_RELEASE);
}

static void scriptStopMusic()
{
    livescriptStopIfRequested();
    if (playerMutex != NULL && ls.thread->mutex_lock(playerMutex) == 0)
    {
        stopMusicLocked();
        (void)ls.thread->mutex_unlock(playerMutex);
    }
}

// playMusic(tune, loop): 0, or -1 (no synthesizer, no worker)
static int playMusicLocked(const char *text, int loop)
{
    if (text == NULL)
        return -1;
    char *copy = (char *)malloc(strlen(text) + 1);
    if (copy == NULL)
        return -1;
    strcpy(copy, text);
    if (!hasTimedEvents(copy))
    {
        free(copy);
        return -1;
    }
    stopMusicLocked();
    if (!voiceLock())
    {
        free(copy);
        return -1;
    }
    if (!voiceReady())
    {
        voiceUnlock();
        free(copy);
        return -1;
    }
    tune = copy;
    loopTune = loop != 0;
    // core 0: the scripts draw on core 1 (startTaskOn(..., 1, ...))
    if (ls.thread->worker_start(&worker, player, NULL, 4096, 0) != 0)
    {
        worker = NULL;
        voiceUnlock();
        free(tune);
        tune = NULL;
        return -1;
    }
    // Let the caller see rejection of a note due at the start. The worker
    // waits for voiceMutex until this first batch has finished.
    const int64_t now = ls.time->now_us();
    startParts(now);
    int64_t next;
    bool done;
    const bool ready = advanceMusicLocked(now, &next, &done);
    if (ready)
        __atomic_store_n(&playing, true, __ATOMIC_RELEASE);
    else
        __atomic_store_n(&stopping, true, __ATOMIC_RELEASE);
    voiceUnlock();
    if (!ready)
    {
        stopMusicLocked();
        return -1;
    }
    return 0;
}

static int scriptPlayMusic(const char *text, int loop)
{
    livescriptStopIfRequested();
    if (playerMutex == NULL || ls.thread->mutex_lock(playerMutex) != 0)
        return -1;
    const int result = playMusicLocked(text, loop);
    (void)ls.thread->mutex_unlock(playerMutex);
    return result;
}

static int scriptMusicPlaying()
{
    livescriptStopIfRequested();
    return __atomic_load_n(&playing, __ATOMIC_ACQUIRE);
}

// ---- installation ----

void livescriptSoundBind()
{
    bindFunction((char *)"void", (char *)"synthWave", (char *)"int", (void *)scriptSynthWave);
    bindFunction((char *)"void", (char *)"synthEnvelope", (char *)"int,int,int,int", (void *)scriptSynthEnvelope);
    bindFunction((char *)"void", (char *)"synthFilter", (char *)"int,int", (void *)scriptSynthFilter);
    bindFunction((char *)"void", (char *)"noteOn", (char *)"int,int", (void *)scriptNoteOn);
    bindFunction((char *)"void", (char *)"noteOff", (char *)"int", (void *)scriptNoteOff);
    bindFunction((char *)"void", (char *)"allNotesOff", NULL, (void *)scriptAllNotesOff);
    bindFunction((char *)"int", (char *)"playMusic", (char *)"char*,int", (void *)scriptPlayMusic);
    bindFunction((char *)"void", (char *)"stopMusic", NULL, (void *)scriptStopMusic);
    bindFunction((char *)"int", (char *)"musicPlaying", NULL, (void *)scriptMusicPlaying);
}

void livescriptSoundBegin(const void *voiceApi)
{
    voice = (const solar_os_native_voice_api_v1_t *)voiceApi;
    session = 0;
    said = false;
    patchRead = false;
    patchNeedsRestore = false;
    soundPaused = false;
    memset(&patch, 0, sizeof(patch));
    memset(manualNotes, 0, sizeof(manualNotes));
    partCount = 0;
    if (!HAS(ls.thread, mutex_create) || !HAS(ls.thread, mutex_lock) ||
        !HAS(ls.thread, mutex_unlock) || !HAS(ls.thread, mutex_destroy))
        return;
    if (ls.thread->mutex_create(&voiceMutex, 0) != 0)
        voiceMutex = NULL;
    if (voiceMutex != NULL && HAS(ls.thread, worker_start) && HAS(ls.thread, worker_join) &&
        ls.thread->mutex_create(&playerMutex, 0) != 0)
        playerMutex = NULL;
}

int livescriptPauseSound()
{
    if (voiceMutex == NULL)
        return 0;
    if (!voiceLock())
        return SOLAR_OS_NATIVE_ERROR_FAILED;
    soundPaused = true;
    pausedAt = ls.time->now_us();
    const int result = closeVoiceLocked();
    voiceUnlock();
    return result;
}

void livescriptResumeSound()
{
    if (!voiceLock())
        return;
    soundPaused = false;
    int result = 0;
    for (int midi = 0; result == 0 && midi < MIDI_NOTES; midi++)
        if (manualNotes[midi] != 0)
            result = noteOnLocked(noteHz(midi), manualNotes[midi]);
    for (int i = 0; result == 0 && i < partCount; i++)
        if (parts[i].soundingHz != 0)
            result = noteOnLocked(parts[i].soundingHz, noteVelocity(parts[i].velocity));

    if (result == 0)
    {
        // Keep the remaining time on held notes and rests when the session returns.
        const int64_t elapsed = ls.time->now_us() - pausedAt;
        for (int i = 0; i < partCount; i++)
        {
            parts[i].nextUs += elapsed;
            parts[i].offUs += elapsed;
        }
    }
    else
    {
        if (__atomic_load_n(&playing, __ATOMIC_ACQUIRE))
            __atomic_store_n(&stopping, true, __ATOMIC_RELEASE);
        memset(manualNotes, 0, sizeof(manualNotes));
        for (int i = 0; i < partCount; i++)
            parts[i].soundingHz = 0;
        if (session != 0)
        {
            (void)voice->all_notes_off(session);
            (void)closeVoiceLocked();
        }
        livescriptPrint("sound: could not resume note playback (%d)\r\n", result);
    }
    voiceUnlock();
}

// the script is over: the music, every note, the session
void livescriptSoundEnd()
{
    // The script's tasks have already joined, so there are no control callers.
    stopMusicLocked();
    if (session != 0)
    {
        (void)voice->all_notes_off(session);
        const int result = closeVoiceLocked();
        if (result != 0)
            livescriptPrint("sound: could not close the synthesizer (%d)\r\n", result);
    }
    if (voiceMutex != NULL)
    {
        (void)ls.thread->mutex_destroy(voiceMutex);
        voiceMutex = NULL;
    }
    if (playerMutex != NULL)
    {
        (void)ls.thread->mutex_destroy(playerMutex);
        playerMutex = NULL;
    }
}

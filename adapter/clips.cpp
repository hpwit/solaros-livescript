// Sound files for scripts: playSound("boom.wav", volume) plays a WAV or MP3
// file (volume 0..100, -1: the board's setting) in the background through
// SolarOS's media.audio service, on a worker of the thread service (core 0)
// while the script goes on.
//
// The board's audio output is one stream at a time: while the synthesizer
// plays (playMusic(), noteOn()), a file cannot, and the other way round.
// playSound() then returns -1. One file at a time: a new playSound() stops
// the one playing. The file stops when the script ends.
//
// main() and the script's tasks may call these at the same time: starting,
// stopping and replacing a file are serialized by one mutex, so that a
// worker is joined once (SolarOS frees it on join).
#include "livescript.h"
#include "binding.h"
#include "solar_os_native_audio_abi.h"
#include <string.h>

void livescriptStopIfRequested();
bool livescriptScriptFile(const char *name, char *out, size_t size);

#define HAS(api, member) ((api) != NULL && (api)->member != NULL)

// how long playSound() waits to know that the file plays
static const int START_TIMEOUT_MS = 2000;

static const solar_os_native_audio_api_v1_t *audio = NULL;
static void *clipMutex = NULL;    // start, stop, replacement: one at a time
static void *worker = NULL;       // under clipMutex
static char clipPath[SOLAR_OS_NATIVE_STORAGE_PATH_MAX];
static uint8_t clipVolume = 0;
static uint32_t clipFormat = 0;   // as probe() found it: play() takes no AUTO
static bool clipPlaying = false;  // the worker is in play()
static bool clipStarted = false;  // the output opened, or samples went out
static bool clipCancel = false;
static bool clipPaused = false;
static int clipResult = 0;

static bool shouldCancel(void *user)
{
    (void)user;
    return __atomic_load_n(&clipCancel, __ATOMIC_ACQUIRE);
}

static bool shouldPause(void *user)
{
    (void)user;
    return __atomic_load_n(&clipPaused, __ATOMIC_ACQUIRE);
}

// The playback route opened: the file plays.
static void deviceOpened(bool capture, const char *id, const char *captureStream, const char *playbackStream,
                         void *user)
{
    (void)id;
    (void)captureStream;
    (void)playbackStream;
    (void)user;
    if (!capture)
        __atomic_store_n(&clipStarted, true, __ATOMIC_RELEASE);
}

// Samples went to the output: the same, for a firmware that does not
// report the route.
static void samplesPlayed(const int16_t *samples, size_t count, uint8_t channels, void *user)
{
    (void)samples;
    (void)channels;
    (void)user;
    if (count > 0)
        __atomic_store_n(&clipStarted, true, __ATOMIC_RELEASE);
}

static void clipEntry(void *arg)
{
    (void)arg;
    solar_os_audio_file_options_v1_t options;
    memset(&options, 0, sizeof(options));
    options.owner = "livescript";
    options.should_cancel = shouldCancel;
    options.should_pause = shouldPause;
    options.device = deviceOpened;
    options.samples = samplesPlayed;
    solar_os_audio_file_info_v1_t info;
    memset(&info, 0, sizeof(info));
    const int result = audio->play(clipPath, clipFormat, clipVolume, &options, &info);
    __atomic_store_n(&clipResult, result, __ATOMIC_RELEASE);
    __atomic_store_n(&clipPlaying, false, __ATOMIC_RELEASE);
}

static bool lockClips() { return clipMutex != NULL && ls.thread->mutex_lock(clipMutex) == 0; }
static void unlockClips() { (void)ls.thread->mutex_unlock(clipMutex); }

// the file playing, stopped, and its worker gone. Under clipMutex.
static void stopClipLocked()
{
    if (worker == NULL)
        return;
    __atomic_store_n(&clipCancel, true, __ATOMIC_RELEASE);
    (void)ls.thread->worker_join(worker);
    worker = NULL;
    __atomic_store_n(&clipPlaying, false, __ATOMIC_RELEASE);
}

// The file started under clipMutex: 0 once it plays (or has played: a file
// shorter than the wait), below 0 when it cannot, with play()'s result in
// *error.
static int startClipLocked(const char *name, int volume, int *error)
{
    *error = 0;
    stopClipLocked();
    if (name == NULL || !livescriptScriptFile(name, clipPath, sizeof(clipPath)))
        return -2;
    // 0..100, or below 0 for the board's own volume setting
    if (volume > 100)
        volume = 100;
    clipVolume = volume < 0 ? (uint8_t)SOLAR_OS_AUDIO_FILE_VOLUME_GLOBAL : (uint8_t)volume;
    // the file's format: play() takes the one probe() finds
    solar_os_audio_file_info_v1_t info;
    clipFormat = 0;
    if (audio->probe(clipPath, SOLAR_OS_AUDIO_FORMAT_AUTO, &clipFormat, &info) != 0 ||
        clipFormat == SOLAR_OS_AUDIO_FORMAT_AUTO)
        return -3;
    __atomic_store_n(&clipCancel, false, __ATOMIC_RELEASE);
    __atomic_store_n(&clipStarted, false, __ATOMIC_RELEASE);
    __atomic_store_n(&clipResult, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&clipPlaying, true, __ATOMIC_RELEASE);
    if (ls.thread->worker_start(&worker, clipEntry, NULL, 6144, 0) != 0)
    {
        worker = NULL;
        __atomic_store_n(&clipPlaying, false, __ATOMIC_RELEASE);
        return -4;
    }
    // Until the output has opened (it plays), or play() has returned: a
    // refusal (the synthesizer has the output), or a file already over.
    for (int waited = 0; waited < START_TIMEOUT_MS; waited += 5)
    {
        if (__atomic_load_n(&clipStarted, __ATOMIC_ACQUIRE) || !__atomic_load_n(&clipPlaying, __ATOMIC_ACQUIRE))
            break;
        ls.time->sleep_ms(5);
    }
    if (__atomic_load_n(&clipStarted, __ATOMIC_ACQUIRE))
        return 0;
    if (!__atomic_load_n(&clipPlaying, __ATOMIC_ACQUIRE))
    {
        // play() is over without a sound: its result says why
        *error = __atomic_load_n(&clipResult, __ATOMIC_ACQUIRE);
        stopClipLocked();
        return *error == 0 ? 0 : -5;
    }
    // neither started nor refused in time: not left running unknown
    stopClipLocked();
    return -6;
}

// 0 when the file plays, -1 when it cannot
static int scriptPlaySound(const char *name, int volume)
{
    livescriptStopIfRequested();
    if (!HAS(audio, play) || !HAS(audio, probe) || !HAS(ls.thread, worker_start) || !HAS(ls.thread, worker_join) ||
        !lockClips())
    {
        livescriptPrint("playSound: no sound files on this firmware\r\n");
        return -1;
    }
    int error = 0;
    const int result = startClipLocked(name, volume, &error);
    unlockClips();
    if (name == NULL)
        name = "";
    switch (result)
    {
    case 0:
        return 0;
    case -2:
        livescriptPrint("playSound: %s: no such file\r\n", name);
        break;
    case -3:
        livescriptPrint("playSound: %s: not a WAV or MP3 file this firmware plays\r\n", name);
        break;
    case -4:
        livescriptPrint("playSound: no worker for the sound\r\n");
        break;
    case -5:
        livescriptPrint("playSound: %s: cannot play (%d): the synthesizer may have the output\r\n", name, error);
        break;
    default:
        livescriptPrint("playSound: %s: did not start within %d ms\r\n", name, START_TIMEOUT_MS);
        break;
    }
    return -1;
}

static void scriptStopSound()
{
    livescriptStopIfRequested();
    if (!lockClips())
        return;
    stopClipLocked();
    unlockClips();
}

static int scriptSoundPlaying()
{
    livescriptStopIfRequested();
    return __atomic_load_n(&clipPlaying, __ATOMIC_ACQUIRE) ? 1 : 0;
}

void livescriptClipsBind()
{
    bindFunction((char *)"int", (char *)"playSound", (char *)"char*,int", (void *)scriptPlaySound);
    bindFunction((char *)"void", (char *)"stopSound", NULL, (void *)scriptStopSound);
    bindFunction((char *)"int", (char *)"soundPlaying", NULL, (void *)scriptSoundPlaying);
}

void livescriptClipsBegin(const void *audioApi)
{
    audio = (const solar_os_native_audio_api_v1_t *)audioApi;
    worker = NULL;
    clipPlaying = false;
    clipStarted = false;
    clipCancel = false;
    clipPaused = false;
    clipMutex = NULL;
    if (HAS(ls.thread, mutex_create) && HAS(ls.thread, mutex_lock) && HAS(ls.thread, mutex_unlock) &&
        HAS(ls.thread, mutex_destroy) && ls.thread->mutex_create(&clipMutex, 0) != 0)
        clipMutex = NULL;
}

// the foreground switched away and back: the file waits meanwhile
void livescriptPauseClips() { __atomic_store_n(&clipPaused, true, __ATOMIC_RELEASE); }
void livescriptResumeClips() { __atomic_store_n(&clipPaused, false, __ATOMIC_RELEASE); }

// the script is over (its tasks have joined: no other caller): the file
// stopped, the mutex gone
void livescriptClipsEnd()
{
    if (clipMutex != NULL)
    {
        if (lockClips())
        {
            stopClipLocked();
            unlockClips();
        }
        (void)ls.thread->mutex_destroy(clipMutex);
        clipMutex = NULL;
    }
    clipPaused = false;
}

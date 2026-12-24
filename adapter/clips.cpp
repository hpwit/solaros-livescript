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
//
// A tone of the tone queue (an application's press chirp) holds the output
// while it sounds: playSound() waits for the queue to be quiet, and tries
// again while the output is still taken, for up to START_RETRY_MS.
// soundVolume() changes the volume of the file playing at once, on the
// output device it opened (media.audio.routes); when the script ends, that
// device goes back to the board's own volume.
#include "livescript.h"
#include "binding.h"
#include "solar_os_native_audio_abi.h"
#include "solar_os_native_audio_routes_abi.h"
#include <stddef.h>
#include <string.h>

void livescriptStopIfRequested();
bool livescriptScriptFile(const char *name, char *out, size_t size);

#define HAS(api, member) ((api) != NULL && (api)->member != NULL)

// how long playSound() waits to know that the file plays
static const int START_TIMEOUT_MS = 2000;
// how long it waits for the tone queue, and tries again while the output is
// taken (a chirp: about 80 ms)
static const int TONE_WAIT_MS = 300;
static const int START_RETRY_MS = 600;

static const solar_os_native_audio_api_v1_t *audio = NULL;
static const solar_os_native_audio_routes_api_v1_t *routes = NULL;
// the output device the file opened, for soundVolume(); written by the
// worker before clipStarted
static char clipDevice[SOLAR_OS_AUDIO_DEVICE_ID_MAX];
static bool volumeChanged = false; // that device's volume to put back at the end
static void *clipMutex = NULL;    // start, stop, replacement: one at a time
static void *worker = NULL;       // under clipMutex
static char clipPath[SOLAR_OS_NATIVE_STORAGE_PATH_MAX];
static uint8_t clipVolume = 0;
static uint32_t clipFormat = 0;   // as probe() found it: play() takes no AUTO
static bool clipPlaying = false;  // the worker is in play()
static bool clipStarted = false;  // the output accepted samples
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

// The playback route opened: its device, for soundVolume(). (That the file
// plays is known by its first samples, below.)
static void deviceOpened(bool capture, const char *id, const char *captureStream, const char *playbackStream,
                         void *user)
{
    (void)captureStream;
    (void)playbackStream;
    (void)user;
    if (!capture && id != NULL && id[0] != 0)
    {
        strncpy(clipDevice, id, sizeof(clipDevice) - 1);
        clipDevice[sizeof(clipDevice) - 1] = 0;
    }
}

// The firmware calls this after a successful write to the output.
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

// until the tone queue is quiet (a chirp over), at most TONE_WAIT_MS
static void waitTones()
{
    if (!HAS(audio, tone_status) ||
        audio->struct_size < offsetof(solar_os_native_audio_api_v1_t, tone_status) + sizeof(audio->tone_status))
        return;
    for (int waited = 0; waited < TONE_WAIT_MS; waited += 5)
    {
        solar_os_audio_tone_queue_status_t status;
        memset(&status, 0, sizeof(status));
        audio->tone_status(&status);
        if (!status.playing && status.queued == 0)
            return;
        ls.time->sleep_ms(5);
    }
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
    for (int tried = 0;; tried += 50)
    {
        // a chirp of the tone queue first: it holds the output while it sounds
        waitTones();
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
        // Wait for the first successful write or for playback to finish.
        const int64_t deadline = ls.time->now_us() + START_TIMEOUT_MS * 1000;
        while (!__atomic_load_n(&clipStarted, __ATOMIC_ACQUIRE) &&
               __atomic_load_n(&clipPlaying, __ATOMIC_ACQUIRE) &&
               ls.time->now_us() < deadline)
            ls.time->sleep_ms(5);
        const bool playing = __atomic_load_n(&clipPlaying, __ATOMIC_ACQUIRE);
        if (__atomic_load_n(&clipStarted, __ATOMIC_ACQUIRE))
            return 0;
        if (playing)
        {
            // neither started nor refused in time: not left running unknown
            stopClipLocked();
            return -6;
        }
        // play() is over without a sound: its result says why
        *error = __atomic_load_n(&clipResult, __ATOMIC_ACQUIRE);
        stopClipLocked();
        // (no error and no samples: nothing of that file reached the output)
        if (*error == 0)
            return -5;
        // the output still taken (a tone just ending): once more, a little later
        if (tried >= START_RETRY_MS)
            return -5;
        ls.time->sleep_ms(50);
    }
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
        if (error == 0)
            livescriptPrint("playSound: %s: no samples reached the output\r\n", name);
        else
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

// The volume of the file playing, now (0..100): 0, or -1 when no file plays
// or the firmware cannot change it while it plays.
static int scriptSoundVolume(int volume)
{
    livescriptStopIfRequested();
    if (volume < 0)
        volume = 0;
    if (volume > 100)
        volume = 100;
    if (!HAS(routes, set_volume) || !lockClips())
        return -1;
    int result = -1;
    if (worker != NULL && __atomic_load_n(&clipPlaying, __ATOMIC_ACQUIRE) &&
        __atomic_load_n(&clipStarted, __ATOMIC_ACQUIRE) && clipDevice[0] != 0 &&
        routes->set_volume(clipDevice, (uint8_t)volume) == 0)
    {
        volumeChanged = true;
        result = 0;
    }
    unlockClips();
    return result;
}

void livescriptClipsBind()
{
    bindFunction((char *)"int", (char *)"playSound", (char *)"char*,int", (void *)scriptPlaySound);
    bindFunction((char *)"void", (char *)"stopSound", NULL, (void *)scriptStopSound);
    bindFunction((char *)"int", (char *)"soundPlaying", NULL, (void *)scriptSoundPlaying);
    bindFunction((char *)"int", (char *)"soundVolume", (char *)"int", (void *)scriptSoundVolume);
}

void livescriptClipsBegin(const void *audioApi, const void *routesApi)
{
    audio = (const solar_os_native_audio_api_v1_t *)audioApi;
    routes = (const solar_os_native_audio_routes_api_v1_t *)routesApi;
    clipDevice[0] = 0;
    volumeChanged = false;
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
    // the device whose volume soundVolume() changed: back to the board's own
    if (volumeChanged && HAS(routes, set_volume) && HAS(routes, get_volume) && clipDevice[0] != 0)
        (void)routes->set_volume(clipDevice, routes->get_volume());
    volumeChanged = false;
    clipPaused = false;
}

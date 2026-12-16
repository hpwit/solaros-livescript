// The script's tasks and network on SolarOS (the compiler's script_tasks.h
// and script_net.h):
//
// - tasks: the thread service's joinable workers. They cannot be killed: a
//   task asked to stop (stopTask(), the end of main(), Ctrl+C) ends at its
//   next call of a host function, through livescriptStopIfRequested()
//   (platform.cpp). Which thread is which task: a thread-local key. The
//   worker's stack is 2048 to 16384 bytes (the service's range).
// - network: the net service, one context for the run. Its calls are
//   serialized (one context is one caller at a time); a netRecv() that waits
//   does so in slices of 20 ms, so that the other tasks' calls go through
//   and Ctrl+C stops the wait. No TCP server: the service has none
//   (netListen() gives -1).
#include "livescript.h"
#include "script_tasks.h"
#include "script_net.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

#define HAS(api, field) \
    ((api) != NULL && (api)->struct_size >= offsetof(__typeof__(*(api)), field) + sizeof((api)->field) && \
     (api)->field != NULL)

void livescriptStopIfRequested();

// ---- tasks ----

static uint32_t taskKey = 0;
static bool taskKeyMade = false;

namespace
{
struct Job
{
    void (*entry)(void *);
    void *arg;
    void *worker;
};
} // namespace

static void jobEntry(void *param)
{
    Job *job = (Job *)param;
    (void)ls.thread->key_set(taskKey, job->arg);
    job->entry(job->arg);
    (void)ls.thread->key_set(taskKey, NULL); // the service asks: cleared before return
}

static void *taskStart(void (*entry)(void *), void *arg, uint32_t stackBytes, int priority, int core)
{
    (void)priority; // the service's workers have one
    if (!taskKeyMade || !HAS(ls.thread, worker_start))
    {
        printf("startTask: this firmware has no workers for tasks\r\n");
        return NULL;
    }
    Job *job = (Job *)malloc(sizeof(Job));
    if (job == NULL)
        return NULL;
    job->entry = entry;
    job->arg = arg;
    job->worker = NULL;
    if (stackBytes < 2048)
        stackBytes = 2048;
    if (stackBytes > 16384)
        stackBytes = 16384;
    // any core: 1, where the display and USB keep least
    const uint32_t onCore = core == 0 ? 0U : 1U;
    if (ls.thread->worker_start(&job->worker, jobEntry, job, stackBytes, onCore) != 0)
    {
        free(job);
        return NULL;
    }
    return job;
}

static void taskJoin(void *thread)
{
    Job *job = (Job *)thread;
    (void)ls.thread->worker_join(job->worker);
    free(job);
}

static void *taskCurrent() { return taskKeyMade ? ls.thread->key_get(taskKey) : NULL; }

static void taskSleep(uint32_t ms) { ls.time->sleep_ms(ms); }

// The task table's words are used atomically: on the ESP32-S3 that needs
// internal RAM, and the module's heap is PSRAM.
static void *taskAllocShared(size_t bytes)
{
    return HAS(ls.memory, alloc_internal) ? ls.memory->alloc_internal(bytes) : NULL;
}

static void taskFreeShared(void *p) { ls.memory->free(p); }

// lock(n): the thread service's mutexes, which carry the barriers between
// the cores that the script's globals (in PSRAM) need
static void *taskMutexCreate()
{
    void *m = NULL;
    return HAS(ls.thread, mutex_create) && ls.thread->mutex_create(&m, 0) == 0 ? m : NULL;
}

static void taskMutexLock(void *m) { (void)ls.thread->mutex_lock(m); }
static void taskMutexUnlock(void *m) { (void)ls.thread->mutex_unlock(m); }
static void taskMutexDestroy(void *m) { (void)ls.thread->mutex_destroy(m); }

static const ScriptTaskPort taskPort = {taskStart,       taskJoin,        taskCurrent,     taskSleep,
                                        taskAllocShared, taskFreeShared,  taskMutexCreate, taskMutexLock,
                                        taskMutexUnlock, taskMutexDestroy};

// waitTask() and lock() waiting: main() stops on Ctrl+C there, a task when
// it is asked to
static void waitHook(executable *ex)
{
    (void)ex;
    livescriptStopIfRequested();
}

// ---- network ----

static solar_os_native_handle_t netContext = 0;
// the service's mutex (its memory: an atomic word in the module's PSRAM
// would not do on the ESP32-S3)
static void *netMutex = NULL;

static void netLock()
{
    if (netMutex != NULL)
        (void)ls.thread->mutex_lock(netMutex);
}

static void netUnlock()
{
    if (netMutex != NULL)
        (void)ls.thread->mutex_unlock(netMutex);
}

// each open channel's type (TCP, TLS or UDP): the service's calls name it
static struct
{
    int channel;
    uint32_t type;
} channels[SCRIPT_NET_MAX * 2];

static void noteChannel(int channel, uint32_t type)
{
    for (unsigned i = 0; i < sizeof(channels) / sizeof(channels[0]); i++)
        if (channels[i].type == 0)
        {
            channels[i].channel = channel;
            channels[i].type = type;
            return;
        }
}

static uint32_t typeOf(int channel)
{
    for (unsigned i = 0; i < sizeof(channels) / sizeof(channels[0]); i++)
        if (channels[i].type != 0 && channels[i].channel == channel)
            return channels[i].type;
    return 0;
}

static void forgetChannel(int channel)
{
    for (unsigned i = 0; i < sizeof(channels) / sizeof(channels[0]); i++)
        if (channels[i].type != 0 && channels[i].channel == channel)
            channels[i].type = 0;
}

static bool netUsable(const char *what)
{
    if (ls.net != NULL && netContext != 0)
        return true;
    printf("net: %s: this firmware has no network service\r\n", what);
    return false;
}

static int netConnect(const char *host, int port, int tls, char *peer, int peerSize)
{
    if (!netUsable(host))
        return -1;
    uint32_t channel = 0;
    netLock();
    int r = tls ? (HAS(ls.net, tls_connect) ? ls.net->tls_connect(netContext, host, (uint16_t)port,
                                                                   SCRIPT_NET_TLS_TIMEOUT_MS, &channel)
                                            : -1)
                : ls.net->tcp_connect(netContext, host, (uint16_t)port, SCRIPT_NET_CONNECT_TIMEOUT_MS, &channel);
    // the peer: its address (TLS: its name, as on the ESP32)
    if (r == 0 && (tls || ls.net->resolve(host, peer, (size_t)peerSize) != 0))
    {
        strncpy(peer, host, (size_t)peerSize - 1);
        peer[peerSize - 1] = 0;
    }
    netUnlock();
    if (r != 0)
    {
        printf("net: %s:%d: no %sconnection (%d)\r\n", host, port, tls ? "TLS " : "", r);
        return -1;
    }
    noteChannel((int)channel, tls ? SOLAR_OS_NATIVE_NET_TLS : SOLAR_OS_NATIVE_NET_TCP);
    return (int)channel;
}

static int netUdp(int localPort)
{
    if (!netUsable("UDP"))
        return -1;
    uint32_t channel = 0;
    netLock();
    int r = ls.net->udp_open(netContext, (uint16_t)localPort, &channel);
    netUnlock();
    if (r != 0)
    {
        printf("net: cannot open UDP port %d (%d)\r\n", localPort, r);
        return -1;
    }
    noteChannel((int)channel, SOLAR_OS_NATIVE_NET_UDP);
    return (int)channel;
}

static int netSend(int conn, int tls, const char *data, int len)
{
    (void)tls;
    netLock();
    int r = ls.net->send(netContext, (uint32_t)conn, typeOf(conn), NULL, 0, data, (size_t)len, false,
                         SCRIPT_NET_CONNECT_TIMEOUT_MS);
    netUnlock();
    return r == 0 ? len : -1;
}

static int netRecv(int conn, int tls, char *buf, int max, int timeoutMs, char *peer, int peerSize, int *peerPort)
{
    (void)tls;
    const uint32_t type = typeOf(conn);
    const int64_t deadline = (int64_t)ls.time->now_us() + (int64_t)timeoutMs * 1000;
    for (;;)
    {
        const int64_t now = (int64_t)ls.time->now_us();
        uint32_t slice = now >= deadline ? 0U : (uint32_t)((deadline - now + 999) / 1000);
        if (slice > 20)
            slice = 20;
        solar_os_native_net_receive_v1_t result;
        netLock();
        int r = ls.net->receive(netContext, (uint32_t)conn, type, buf, (size_t)max, slice, &result);
        netUnlock();
        if (r != 0)
            return -1;
        const bool timedOut = (result.flags & SOLAR_OS_NATIVE_NET_TIMED_OUT) != 0;
        if (result.bytes > 0 || (type == SOLAR_OS_NATIVE_NET_UDP && !timedOut))
        {
            if (type == SOLAR_OS_NATIVE_NET_UDP)
            {
                strncpy(peer, result.address, (size_t)peerSize - 1);
                peer[peerSize - 1] = 0;
                *peerPort = (int)result.port;
            }
            return (int)result.bytes;
        }
        if ((result.flags & SOLAR_OS_NATIVE_NET_CLOSED) != 0)
            return -1;
        if ((int64_t)ls.time->now_us() >= deadline)
            return 0;
        livescriptStopIfRequested(); // Ctrl+C, or this task asked to stop
    }
}

static int netSendTo(int conn, const char *host, int port, const char *data, int len)
{
    netLock();
    int r = ls.net->send(netContext, (uint32_t)conn, SOLAR_OS_NATIVE_NET_UDP, host, (uint16_t)port, data, (size_t)len,
                         false, SCRIPT_NET_CONNECT_TIMEOUT_MS);
    netUnlock();
    return r == 0 ? len : -1;
}

static void netClose(int conn)
{
    netLock();
    (void)ls.net->channel_close(netContext, (uint32_t)conn);
    netUnlock();
    forgetChannel(conn);
}

static int netPing(const char *host, int timeoutMs)
{
    if (!netUsable(host) || (ls.net->capabilities & SOLAR_OS_NATIVE_NET_PING) == 0)
        return -1;
    solar_os_native_ping_options_v1_t options;
    memset(&options, 0, sizeof(options));
    options.count = 1;
    options.timeout_ms = (uint32_t)timeoutMs;
    solar_os_native_ping_result_v1_t result;
    memset(&result, 0, sizeof(result));
    netLock();
    int r = ls.net->ping(netContext, host, &options, NULL, NULL, &result);
    netUnlock();
    return r == 0 && result.received > 0 ? (int)result.average_ms : -1;
}

static bool wifiAddress(char *out, int size)
{
    out[0] = 0;
    if (!HAS(ls.wifi, status))
        return false;
    solar_os_native_wifi_status_v1_t status;
    memset(&status, 0, sizeof(status));
    if (ls.wifi->status(&status) != 0 || status.ip[0] == 0 || strcmp(status.ip, "0.0.0.0") == 0)
        return false;
    strncpy(out, status.ip, (size_t)size - 1);
    out[size - 1] = 0;
    return true;
}

static int netReady()
{
    char ip[16];
    return wifiAddress(ip, sizeof(ip)) ? 1 : 0;
}

static void netLocalIP(char *out, int size) { (void)wifiAddress(out, size); }

static const ScriptNetPort netPort = {
    netConnect, NULL, NULL, netUdp, netSend, netRecv, netSendTo, netClose, netPing, netReady, netLocalIP,
};

// a task's last sleep, by task (taskCurrent())
static struct
{
    void *task;
    int64_t lastUs;
} cooperation[SCRIPT_TASKS_MAX];

void livescriptTaskCooperate()
{
    void *me = taskCurrent();
    if (me == NULL)
        return;
    const int64_t now = (int64_t)ls.time->now_us();
    int slot = -1;
    for (int i = 0; i < SCRIPT_TASKS_MAX && slot < 0; i++)
        if (cooperation[i].task == me)
            slot = i;
    for (int i = 0; i < SCRIPT_TASKS_MAX && slot < 0; i++)
        if (cooperation[i].task == NULL || now - cooperation[i].lastUs > 1000000)
        {
            slot = i;
            cooperation[i].task = me;
            cooperation[i].lastUs = now;
        }
    if (slot < 0 || now - cooperation[slot].lastUs < 50000)
        return;
    ls.time->sleep_ms(1);
    cooperation[slot].lastUs = (int64_t)ls.time->now_us();
}

// ---- installation ----

void livescriptPortsInstall()
{
    scriptSetTaskPort(&taskPort);
    scriptTaskWaitHook = waitHook;
    scriptSetNetPort(&netPort);
}

void livescriptPortsBegin()
{
    if (HAS(ls.thread, key_create) && !taskKeyMade)
        taskKeyMade = ls.thread->key_create(&taskKey, NULL) == 0;
    memset(channels, 0, sizeof(channels));
    memset(cooperation, 0, sizeof(cooperation));
    if (netMutex == NULL && HAS(ls.thread, mutex_create) && ls.thread->mutex_create(&netMutex, 0) != 0)
        netMutex = NULL;
    if (ls.net != NULL && netContext == 0 && ls.net->create("livescript", &netContext) != 0)
        netContext = 0;
}

void livescriptPortsEnd()
{
    if (ls.net != NULL && netContext != 0)
    {
        (void)ls.net->close_all(netContext);
        (void)ls.net->close(netContext);
        netContext = 0;
    }
    if (taskKeyMade)
    {
        (void)ls.thread->key_delete(taskKey);
        taskKeyMade = false;
    }
    if (netMutex != NULL)
    {
        (void)ls.thread->mutex_destroy(netMutex);
        netMutex = NULL;
    }
}

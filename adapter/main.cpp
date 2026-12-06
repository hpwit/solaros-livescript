// livescript: ESPLiveScript 2 on SolarOS.
//
//   livescript run FILE.sc     compile the script and run its main()
//   livescript check FILE.sc   compile it only, and report its errors
//
// A synchronous native command (lifecycle ABI 1): it runs in the shell that
// started it, display or serial, and everything it allocated is given back
// before it returns. The compile and the script run on a worker of the
// thread service when there is one, for the compiler's deep recursion.
#include "livescript.h"

#include <stdlib.h>
#include <string.h>

#include "binding.h"
#include "script_executable.h"
#include "asm_execute.h"

#define LIVESCRIPT_VERSION "0.1.0"
#define WORKER_STACK 16384 // the thread service's largest

// ---- what a script can call, besides the compiler's built-ins (printf,
// printfln, alloc, free...). Each one that waits or is called often is a
// place where Ctrl+C ends the script.

static uint32_t scriptMillis()
{
    livescriptStopIfRequested();
    return (uint32_t)(ls.time->now_us() / 1000);
}

static uint32_t scriptMicros()
{
    livescriptStopIfRequested();
    return (uint32_t)ls.time->now_us();
}

static void scriptDelay(uint32_t ms)
{
    // in slices, so that a long delay can be cut short
    while (ms > 0)
    {
        livescriptStopIfRequested();
        uint32_t slice = ms > 50 ? 50 : ms;
        ls.time->sleep_ms(slice);
        ms -= slice;
    }
    livescriptStopIfRequested();
}

static uint32_t randomState = 1;

static uint32_t scriptRand(uint32_t n)
{
    randomState = randomState * 1103515245u + 12345u;
    uint32_t r = randomState >> 8;
    return n ? r % n : r;
}

static void bindDefaults()
{
    bindFunction((char *)"uint32_t", (char *)"millis", NULL, (void *)scriptMillis);
    bindFunction((char *)"uint32_t", (char *)"micros", NULL, (void *)scriptMicros);
    bindFunction((char *)"void", (char *)"delay", (char *)"uint32_t", (void *)scriptDelay);
    bindFunction((char *)"uint32_t", (char *)"rand", (char *)"uint32_t", (void *)scriptRand);
}

// ---- the script's text ----

static char *readScript(const char *name)
{
    char path[SOLAR_OS_NATIVE_STORAGE_PATH_MAX];
    void *ctx = ls.storage->context;
    if (ls.storage->resolve_path(ctx, name, path, sizeof(path)) != 0)
    {
        livescriptPrint("livescript: %s: no such path\n", name);
        return NULL;
    }
    uint32_t size = 0;
    if (ls.storage->file_size(ctx, path, &size) != 0)
    {
        livescriptPrint("livescript: %s: cannot read it\n", path);
        return NULL;
    }
    char *text = (char *)malloc((size_t)size + 1);
    if (text == NULL)
    {
        livescriptPrint("livescript: %s: no memory for %u bytes\n", path, (unsigned)size);
        return NULL;
    }
    uint32_t done = 0;
    while (done < size)
    {
        size_t want = size - done;
        if (want > SOLAR_OS_NATIVE_STORAGE_READ_MAX)
            want = SOLAR_OS_NATIVE_STORAGE_READ_MAX;
        size_t got = 0;
        if (ls.storage->read_file(ctx, path, done, text + done, want, &got) != 0 || got == 0)
        {
            livescriptPrint("livescript: %s: read failed at byte %u\n", path, (unsigned)done);
            free(text);
            return NULL;
        }
        done += (uint32_t)got;
    }
    text[size] = 0;
    return text;
}

// ---- the work, on the worker ----

struct Job
{
    bool run; // run, or only check
    const char *name;
    int status;
    volatile bool done;
};

static void work(Job *job);

static void workOnWorker(void *arg)
{
    Job *job = (Job *)arg;
    work(job);
    job->done = true;
}

static void work(Job *job)
{
    job->status = 1;
    char *text = readScript(job->name);
    if (text == NULL)
        return;
    bindDefaults();
    if (!job->run)
    {
        uint64_t t0 = ls.time->now_us();
        bool ok = checkScript(text);
        if (ok)
            livescriptPrint("%s: no errors (%u ms)\n", job->name, (unsigned)((ls.time->now_us() - t0) / 1000));
        job->status = ok ? 0 : 1;
        free(text);
        return;
    }
    // scripts' code in PSRAM, run through its instruction alias (the code
    // service makes it visible to instruction fetch)
    setScriptCodeMemory(SCRIPT_CODE_PSRAM);
    uint64_t t0 = ls.time->now_us();
    ScriptExecutable exec = parseScript(text);
    free(text);
    if (!exec.isExeExists())
        return; // the compiler has said why
    livescriptPrint("%s: %u bytes of code, compiled in %u ms\n", job->name, (unsigned)exec.exe.binary_size,
                    (unsigned)((ls.time->now_us() - t0) / 1000));
    livescriptSetRunning(&exec.exe);
    bool completed = exec.execute("main");
    livescriptSetRunning(NULL);
    exec.free();
    job->status = completed ? 0 : 1;
}

static void usage()
{
    livescriptPrint("livescript " LIVESCRIPT_VERSION " (ESPLiveScript 2)\n"
                    "  livescript run FILE.sc     compile and run main()\n"
                    "  livescript check FILE.sc   compile only, report errors\n");
    if (ls.code == NULL)
        livescriptPrint("This firmware has no 'code' service: scripts can be checked, not run.\n");
}

int main(int argc, char **argv)
{
    if (!livescriptConnect())
        return 1;
    if (argc < 3 || (strcmp(argv[1], "run") != 0 && strcmp(argv[1], "check") != 0))
    {
        usage();
        return argc < 2 ? 0 : 2;
    }
    Job job = {strcmp(argv[1], "run") == 0, argv[2], 1, false};
    if (job.run && ls.code == NULL)
    {
        livescriptPrint("livescript: this firmware cannot run compiled code yet (no 'code' service); "
                        "'livescript check %s' compiles it\n",
                        argv[2]);
        return 1;
    }
    livescriptConstruct();
    void *worker = NULL;
    livescriptCapture(true);
    if (ls.thread != NULL && ls.thread->worker_start(&worker, workOnWorker, &job, WORKER_STACK, 1) == 0)
    {
        // the worker's text reaches the shell from this task
        while (!job.done)
            if (!livescriptDrain())
                ls.time->sleep_ms(10);
        ls.thread->worker_join(worker);
        livescriptCapture(false);
        livescriptDrain();
    }
    else
    {
        livescriptCapture(false);
        work(&job); // on the shell's own task
    }
    livescriptRelease();
    return job.status;
}

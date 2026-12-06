// The SolarOS side of livescript: the service tables the compiler and the
// running script go through (platform.cpp), and what main.cpp needs of it.
#pragma once
#include <stddef.h>
#include <stdint.h>

#include "solar_os_native_abi.h"
#include "solar_os_native_app_abi.h"
#include "solar_os_native_gfx_abi.h"
#include "solar_os_native_libc_abi.h"
#include "solar_os_native_service_abi.h"
#include "solar_os_native_code_abi.h"

struct LiveScriptHost
{
    const solar_os_native_host_api_v1_t *host;
    const solar_os_native_foreground_api_v1_t *app; // files, time, stop, the screen
    const solar_os_native_memory_api_v1_t *memory;
    const solar_os_native_libc_api_v1_t *libc;
    const solar_os_native_gfx_api_v1_t *gfx;   // optional: graphics
    const solar_os_native_code_api_v1_t *code; // optional (proposed): running compiled code
};

extern LiveScriptHost ls;

// Looks the services up; false (with a message written) when a required one
// is missing.
bool livescriptConnect();

// Text to the session's terminal.
void livescriptWrite(const char *text, size_t length);
void livescriptPrint(const char *format, ...) __attribute__((format(printf, 1, 2)));

// True once Ctrl+C, Ctrl+] or closing the session asked the app to stop.
bool livescriptStopRequested();

// The compiler's global objects: constructed before it is used, destroyed
// and every block it still holds given back before the command returns
// (a synchronous command's code and data are unloaded then).
void livescriptConstruct();
void livescriptRelease();

// The running script, for the bindings that end it when a stop is asked
// (the compiler's own unwind, as a failed safe_mode check does).
struct executable;
void livescriptSetRunning(executable *ex);
void livescriptStopIfRequested();
// Ends the running script now (after a message saying why).
void livescriptAbort();

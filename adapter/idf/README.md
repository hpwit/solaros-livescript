# ESP-IDF names for the compiler, on SolarOS's public SDK

The compiler (`../../compiler/src`, unchanged) is written for ESP-IDF and
Arduino. A SolarOS native module cannot reach ESP-IDF: it imports only
`solar_os_native_host_v1()` and works through the service tables. These
headers give the compiler the few ESP-IDF names it uses, implemented in
`../platform.cpp` on the services:

| Header | What the compiler uses | Here |
|---|---|---|
| `sdkconfig.h`, `esp_idf_version.h`, `soc/soc.h` | the target (ESP32-S3 with PSRAM), the cache line, the PSRAM data/instruction windows | constants |
| `esp_heap_caps.h` | memory for its tables and the scripts' code | `memory` service (PSRAM) |
| `esp_cache.h`, `xtensa/hal.h` | making written code visible to instruction fetch | the host's `publish_code` (see `../../docs/host-hooks.md`) |
| `esp_timer.h` | microseconds | `time` service |
| `freertos/*.h` | a task for the shader translator, a script run as a task | no tasks: the compiler then works on the calling task |

/* PROPOSED host service, not yet in SolarOS: see docs/host-hooks.md.
 *
 * Machine code written at run time into a PSRAM buffer, made runnable. On the
 * ESP32-S3 the data and instruction buses share one MMU table, so PSRAM seen
 * as data at SOC_DROM_LOW + n is fetched as instructions at SOC_IROM_LOW + n;
 * SolarOS's ELF loader already runs every module's code that way. What a
 * module cannot do is the cache maintenance in between: write the data cache
 * back, then invalidate the instruction cache for the alias (esp_cache_msync()
 * twice, as esp_elf_adapter.c does). */
#pragma once
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SOLAR_OS_NATIVE_CODE_SERVICE "code"
#define SOLAR_OS_NATIVE_CODE_ABI 1U

typedef struct {
    uint32_t abi_version, struct_size;
    /* `bytes` of machine code just written at `buffer`, a block from the
     * memory service's alloc()/alloc_class() (PSRAM): the data cache is written
     * back and the instruction cache invalidated for its instruction-bus
     * alias. Returns the address to call it at, or NULL when the buffer has no
     * instruction alias (internal RAM, or outside the mapped PSRAM window).
     * Call it again after changing the code. The buffer stays the caller's:
     * freed with the memory service once nothing runs from it. */
    void *(*publish)(void *buffer, size_t bytes);
} solar_os_native_code_api_v1_t;

#ifdef __cplusplus
}
#endif

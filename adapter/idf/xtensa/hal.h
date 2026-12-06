#pragma once
#ifdef __cplusplus
extern "C" {
#endif
void xthal_dcache_region_writeback(void *addr, unsigned size);
void xthal_icache_region_invalidate(void *addr, unsigned size);
#ifdef __cplusplus
}
#endif

#pragma once
// ESP32-S3: PSRAM mapped for data at SOC_DROM_LOW + n is mapped for
// instructions at SOC_IROM_LOW + n (one MMU table for both buses).
#define SOC_DROM_LOW 0x3C000000
#define SOC_DROM_HIGH 0x3E000000
#define SOC_IROM_LOW 0x42000000
#define SOC_IROM_HIGH 0x44000000
// Internal RAM seen as instructions and as data (ESP32-S3).
#define SOC_DIRAM_IRAM_LOW 0x40378000
#define SOC_DIRAM_IRAM_HIGH 0x403E0000
#define SOC_I_D_OFFSET 0x6F0000
#define MAP_IRAM_TO_DRAM(addr) ((addr) - SOC_I_D_OFFSET)

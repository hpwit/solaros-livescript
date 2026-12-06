#pragma once
#define ESP_IDF_VERSION_VAL(major, minor, patch) (((major) << 16) | ((minor) << 8) | (patch))
// The cache API below is ESP-IDF 5.2's, which SolarOS's host uses.
#define ESP_IDF_VERSION ESP_IDF_VERSION_VAL(5, 5, 0)

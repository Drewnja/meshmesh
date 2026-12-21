#pragma once
#include <stdint.h>

enum sdcard_type_t { CARD_NONE, CARD_SDHC };
sdcard_type_t sdcard_type(uint8_t slot);
uint32_t sdcard_num_sectors(uint8_t slot);

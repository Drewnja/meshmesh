#pragma once
#include <dirent.h>
#include <stdint.h>

#define FF_VOLUMES 2
#define FF_STR_VOLUME_ID 0
#define AM_HID 0x02
#define AM_SYS 0x04
#define AM_DIR 0x10

struct FF_DIR {
  DIR* dir;
  char path[4096];
};
struct FILINFO {
  uint32_t fsize;
  uint8_t fattrib;
  char fname[256];
};
enum FRESULT { FR_OK, FR_DISK_ERR };
FRESULT f_opendir(FF_DIR*,const char*);
FRESULT f_readdir(FF_DIR*,FILINFO*);
FRESULT f_closedir(FF_DIR*);

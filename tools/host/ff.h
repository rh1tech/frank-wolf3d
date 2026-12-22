/* frank-wolf3d — tools/host_render: FatFs on stdio, rooted at $SD (default .) */
#pragma once
#include <stdio.h>
#include <stdint.h>
typedef unsigned int UINT;
typedef uint32_t FSIZE_t;
typedef enum { FR_OK = 0, FR_NO_FILE = 4 } FRESULT;
typedef struct { FILE *fp; } FIL;
typedef struct { FSIZE_t fsize; } FILINFO;
#define FA_READ 1
FRESULT f_open(FIL *f, const char *path, int mode);
FRESULT f_read(FIL *f, void *buf, UINT n, UINT *got);
FRESULT f_lseek(FIL *f, FSIZE_t pos);
FRESULT f_close(FIL *f);
FRESULT f_stat(const char *path, FILINFO *fi);

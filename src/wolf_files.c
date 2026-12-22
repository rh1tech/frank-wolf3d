/*
 * frank-wolf3d — the C library's files on the SD card: open, read, stat and
 * so fopen work on FatFs (frank-sdk), for the engine as it is.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "ff.h"
#include "frank/platform.h"
#include "pico/stdio.h"

#define FIRST 3
#define FILES 8
static FIL files[FILES];
static bool used[FILES];

static FIL *file_of(int fd) {
    if (fd >= FIRST && fd < FIRST + FILES && used[fd - FIRST]) return &files[fd - FIRST];
    errno = EBADF;
    return NULL;
}
static int fail(FRESULT r) {
    errno = r == FR_NO_FILE || r == FR_NO_PATH ? ENOENT : r == FR_EXIST ? EEXIST : EIO;
    return -1;
}

int _open(const char *path, int flags, ...) {
    int k = 0;
    while (k < FILES && used[k]) k++;
    if (k == FILES) return errno = EMFILE, -1;
    const int acc = flags & O_ACCMODE;
    BYTE m = acc == O_RDONLY ? FA_READ : acc == O_WRONLY ? FA_WRITE : FA_READ | FA_WRITE;
    if (flags & O_CREAT) m |= flags & O_TRUNC ? FA_CREATE_ALWAYS : FA_OPEN_ALWAYS;
    const FRESULT r = f_open(&files[k], path, m);
    if (r != FR_OK) return fail(r);
    if (flags & O_APPEND) f_lseek(&files[k], f_size(&files[k]));
    used[k] = true;
    return FIRST + k;
}

int _close(int fd) {
    FIL *f = file_of(fd);
    if (!f) return -1;
    used[fd - FIRST] = false;
    const FRESULT r = f_close(f);
    return r == FR_OK ? 0 : fail(r);
}

int _read(int fd, char *buf, int n) {
    if (fd == 0) return 0;
    FIL *f = file_of(fd);
    if (!f) return -1;
    UINT got;
    frank_watchdog_feed();
    const FRESULT r = f_read(f, buf, (UINT)n, &got);
    return r == FR_OK ? (int)got : fail(r);
}

int _write(int fd, char *buf, int n) {
    if (fd == 1 || fd == 2) {
        stdio_put_string(buf, n, false, true);
        return n;
    }
    FIL *f = file_of(fd);
    if (!f) return -1;
    UINT put;
    const FRESULT r = f_write(f, buf, (UINT)n, &put);
    return r == FR_OK ? (int)put : fail(r);
}

off_t _lseek(int fd, off_t pos, int whence) {
    FIL *f = file_of(fd);
    if (!f) return -1;
    if (whence == SEEK_CUR) pos += (off_t)f_tell(f);
    if (whence == SEEK_END) pos += (off_t)f_size(f);
    const FRESULT r = f_lseek(f, (FSIZE_t)pos);
    return r == FR_OK ? pos : fail(r);
}

int _fstat(int fd, struct stat *st) {
    memset(st, 0, sizeof *st);
    if (fd < FIRST) return st->st_mode = S_IFCHR, 0;
    FIL *f = file_of(fd);
    if (!f) return -1;
    st->st_mode = S_IFREG;
    st->st_size = (off_t)f_size(f);
    st->st_blksize = 512;
    return 0;
}

int _stat(const char *path, struct stat *st) {
    FILINFO fi;
    memset(st, 0, sizeof *st);
    const FRESULT r = f_stat(path, &fi);
    if (r != FR_OK) return fail(r);
    st->st_mode = fi.fattrib & AM_DIR ? S_IFDIR : S_IFREG;
    st->st_size = (off_t)fi.fsize;
    return 0;
}

int _isatty(int fd) { return fd < FIRST; }

int mkdir(const char *path, mode_t mode) {
    (void)mode;
    const FRESULT r = f_mkdir(path);
    return r == FR_OK ? 0 : fail(r);
}

int _unlink(const char *path) {
    const FRESULT r = f_unlink(path);
    return r == FR_OK ? 0 : fail(r);
}

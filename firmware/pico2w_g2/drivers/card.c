#include "card.h"
#include <stdio.h>
#include "ff.h"
#include "sd_spi.h"

static FATFS fs;
static FIL media;
static bool mounted, media_open;

bool card_mount(void) {
    card_close();
    mounted = false;
    f_mount(NULL, "", 0);
    FRESULT r = f_mount(&fs, "", 1);
    mounted = r == FR_OK;
    if (mounted) printf("[CARD] mounted: %s\n", fs.fs_type == FS_EXFAT ? "exFAT" : fs.fs_type == FS_FAT32 ? "FAT32" : "FAT12/16");
    else printf("[CARD] not mounted (FatFs %d)\n", (int)r);
    return mounted;
}

bool card_ready(void) { return mounted; }

bool card_open(const char *path) {
    card_close();
    if (!mounted || !path) return false;
    FRESULT r = f_open(&media, path, FA_READ);
    if (r == FR_DISK_ERR || r == FR_NOT_READY) {          // the card failed a read: initialise it again, once
        printf("[CARD] error %d opening a file: mounting again\n", (int)r);
        if (card_mount()) r = f_open(&media, path, FA_READ);
    }
    media_open = r == FR_OK;
    return media_open;
}

void card_close(void) {
    if (media_open) f_close(&media);
    media_open = false;
}

size_t card_read(void *dst, size_t count) {
    UINT got = 0;
    if (!media_open || f_read(&media, dst, (UINT)count, &got) != FR_OK) return 0;
    return got;
}

bool card_seek(uint32_t offset) { return media_open && f_lseek(&media, offset) == FR_OK; }
uint32_t card_size(void) { return media_open ? (uint32_t)f_size(&media) : 0; }
uint32_t card_tell(void) { return media_open ? (uint32_t)f_tell(&media) : 0; }

bool card_exists(const char *path) {
    FILINFO fi;
    return mounted && path && f_stat(path, &fi) == FR_OK && !(fi.fattrib & AM_DIR);
}

const char *card_fs_name(void) {
    if (!mounted) return NULL;
    return fs.fs_type == FS_EXFAT ? "exFAT" : fs.fs_type == FS_FAT32 ? "FAT32" : fs.fs_type == FS_FAT16 ? "FAT16" : "FAT12";
}

uint32_t card_size_mb(void) {
    if (!mounted) return 0;
    return (uint32_t)((uint64_t)(fs.n_fatent - 2u) * fs.csize / 2048u);   // clusters x sectors of 512 bytes
}

#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// The G2 microSD card through FatFs (0.7.0): long names in UTF-8, nested folders, FAT32 and exFAT,
// read-only. Paths are relative to the card root, for example "PI2CLOCK/sounds/chimes/strike01.wav".
// One "media" file is open for playback at a time (the player); card_exists() works beside it.
bool card_mount(void);                  // (re)initialise the card and mount; false without a card
bool card_ready(void);
bool card_open(const char *path);       // the media file
void card_close(void);
size_t card_read(void *dst, size_t count);
bool card_seek(uint32_t offset);
uint32_t card_size(void);
uint32_t card_tell(void);               // read position in the media file
bool card_exists(const char *path);     // a file (not a folder)
const char *card_fs_name(void);         // "FAT32", "exFAT", ... or NULL without a card (0.8.4 check)
uint32_t card_size_mb(void);            // volume size in MB

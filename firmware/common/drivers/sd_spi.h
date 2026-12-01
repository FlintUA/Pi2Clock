#pragma once
#include <stdbool.h>
#include <stdint.h>

// Experimental, read-only SD SPI1 bring-up: GP8 RX, GP9 CS, GP10 SCK, GP11 TX.
// All public functions run synchronously from USB commands (not audio callback).
typedef struct {
    bool ready;
    bool high_capacity;
    uint8_t card_type;
    uint32_t first_sector;
    uint32_t sector_count;
    uint8_t fat_type;
} sd_spi_info_t;

bool sd_spi_init_card(void);
bool sd_spi_read_sector(uint32_t lba, uint8_t *sector512);
const sd_spi_info_t *sd_spi_info(void);
bool sd_spi_probe_fat(void);
// Boot/playback preparation: initialize + FAT32 probe on demand.
// Reuses an already ready card; failed attempts are rate-limited (30 s).
// Safe only from the cooperative main loop, never an A2DP callback.
bool sd_spi_ensure_fat32(void);
// FAT32 on the SPI card is initialized and usable now (no I/O).
bool sd_spi_card_ready(void);
// Lift the 30 s retry pause once, for an explicit user request (PLAY).
void sd_spi_allow_retry(void);

// Data clock used after every initialisation (default 4 MHz; G2 prototype 2 MHz).
void sd_spi_set_data_hz(uint32_t hz);
// Sector reads check the data CRC16 and retry; damaged transfers counted since start.
uint32_t sd_spi_crc_errors(void);
uint16_t sd_spi_crc16(const uint8_t *data, unsigned count);   // CRC16-CCITT as used by SD data blocks

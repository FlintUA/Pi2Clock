// FatFs disk layer for the G2 card: SPI1 through the shared sd_spi driver (data CRC checked, retried).
#include "ff.h"
#include "diskio.h"
#include "sd_spi.h"

static DSTATUS status = STA_NOINIT;

DSTATUS disk_status(BYTE drv) { return drv ? STA_NOINIT : status; }

DSTATUS disk_initialize(BYTE drv) {
    if (drv) return STA_NOINIT;
    status = sd_spi_init_card() ? STA_PROTECT : STA_NOINIT;   // read-only use
    return status;
}

DRESULT disk_read(BYTE drv, BYTE *buff, LBA_t sector, UINT count) {
    if (drv || (status & STA_NOINIT)) return RES_NOTRDY;
    for (UINT i = 0; i < count; ++i)
        if (!sd_spi_read_sector((uint32_t)sector + i, buff + 512u * i)) { status = STA_NOINIT; return RES_ERROR; }
    return RES_OK;
}

DRESULT disk_ioctl(BYTE drv, BYTE cmd, void *buff) {
    if (drv) return RES_PARERR;
    if (cmd == CTRL_SYNC) return RES_OK;
    if (cmd == GET_SECTOR_SIZE) { *(WORD *)buff = 512; return RES_OK; }
    if (cmd == GET_BLOCK_SIZE) { *(DWORD *)buff = 1; return RES_OK; }
    return RES_PARERR;
}

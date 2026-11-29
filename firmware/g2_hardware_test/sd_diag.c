// Step-by-step SD card diagnosis on SPI1 (G2: MISO GP8, CS GP9, SCK GP10, MOSI GP11).
// Independent of the G1 driver: every command prints its raw response, so the failing
// stage (line level, CMD0 idle, CMD8 voltage, ACMD41 start-up, OCR, sector 0, file system)
// is visible. Read-only: no write command is ever sent.
#include "sd_diag.h"
#include <stdio.h>
#include "pico/stdlib.h"
#include "hardware/gpio.h"
#include "hardware/spi.h"

#define SPI spi1
#define PIN_MISO 8
#define PIN_CS 9
#define PIN_SCK 10
#define PIN_MOSI 11
#define PIN_OLED_CS 7

static uint8_t xfer(uint8_t b) { uint8_t r = 0xFF; spi_write_read_blocking(SPI, &b, &r, 1); return r; }
static void cs(bool low) { gpio_put(PIN_CS, !low); }

static uint8_t send(uint8_t cmd, uint32_t arg, uint8_t crc, unsigned *wait_bytes) {
    cs(false); xfer(0xFF); cs(true); xfer(0xFF);           // fresh select with one idle byte
    unsigned busy = 0;
    while (xfer(0xFF) != 0xFF && busy < 5000) ++busy;     // card must release MISO (0xFF)
    uint8_t frame[6] = {(uint8_t)(0x40 | cmd), (uint8_t)(arg >> 24), (uint8_t)(arg >> 16),
                        (uint8_t)(arg >> 8), (uint8_t)arg, crc};
    for (unsigned i = 0; i < 6; ++i) xfer(frame[i]);
    uint8_t r = 0xFF;
    unsigned n = 0;
    for (; n < 16; ++n) { r = xfer(0xFF); if (!(r & 0x80)) break; }
    if (wait_bytes) *wait_bytes = busy;
    return r;
}

static void line_levels(void) {
    // With CS high the card must leave MISO undriven (or a buffer drives it high).
    gpio_set_function(PIN_MISO, GPIO_FUNC_SIO); gpio_set_dir(PIN_MISO, false);
    gpio_pull_up(PIN_MISO); sleep_us(200); bool up = gpio_get(PIN_MISO);
    gpio_pull_down(PIN_MISO); sleep_us(200); bool down = gpio_get(PIN_MISO);
    gpio_disable_pulls(PIN_MISO);
    printf("[SD-DIAG] 1 MISO with CS high: pull-up reads %d, pull-down reads %d -> %s\n", up, down,
           up && !down ? "floating (normal for a bare card socket)" :
           up && down ? "driven HIGH (normal for modules with a 74LVC125 buffer)" :
           !up && !down ? "driven LOW: short to GND, wrong pin or a buffer stuck low" : "inverted? check wiring");
    gpio_set_function(PIN_MISO, GPIO_FUNC_SPI);
    gpio_pull_up(PIN_MISO); // a weak pull-up helps a floating MISO between responses
}

void sd_diag_run(unsigned khz) {
    if (khz < 50 || khz > 25000) khz = 400;
    printf("\n[SD-DIAG] start, init clock %u kHz; OLED CS GP7 held high\n", khz);
    gpio_put(PIN_OLED_CS, 1);
    gpio_init(PIN_CS); gpio_set_dir(PIN_CS, GPIO_OUT); gpio_put(PIN_CS, 1);
    line_levels();
    spi_init(SPI, khz * 1000u);
    gpio_set_function(PIN_SCK, GPIO_FUNC_SPI); gpio_set_function(PIN_MOSI, GPIO_FUNC_SPI);
    printf("[SD-DIAG]   actual SPI clock %lu Hz\n", (unsigned long)spi_get_baudrate(SPI));

    // 2: power-up clocks with CS high, then sample MISO with CS low and no command.
    for (int i = 0; i < 20; ++i) xfer(0xFF);
    cs(true);
    printf("[SD-DIAG] 2 idle bytes with CS low (expect FF):");
    for (int i = 0; i < 8; ++i) printf(" %02X", xfer(0xFF));
    cs(false); xfer(0xFF); puts("");

    // 3: CMD0 -> R1 0x01 (idle). 0xFF = no answer at all, 0x00 = MISO stuck low.
    uint8_t r = 0xFF;
    unsigned wait = 0, tries = 0;
    for (; tries < 10; ++tries) {
        r = send(0, 0, 0x95, &wait);
        printf("[SD-DIAG] 3 CMD0 try %u: R1=%02X (busy bytes before %u)\n", tries + 1, r, wait);
        if (r == 0x01) break;
        sleep_ms(10);
    }
    if (r != 0x01) { puts("[SD-DIAG] FAIL at CMD0: no SPI response. Power (3.3/5 V at the card), CS, SCK, MOSI, MISO."); cs(false); return; }

    // 4: CMD8 (v2 card check). R1 0x01 + 00 00 01 AA = SDHC/SDXC capable; R1 0x05 = old v1 card.
    r = send(8, 0x1AA, 0x87, NULL);
    uint8_t r7[4];
    for (int i = 0; i < 4; ++i) r7[i] = xfer(0xFF);
    printf("[SD-DIAG] 4 CMD8: R1=%02X R7=%02X %02X %02X %02X\n", r, r7[0], r7[1], r7[2], r7[3]);
    bool v2 = r == 0x01 && r7[2] == 0x01 && r7[3] == 0xAA;
    if (r == 0xFF) { puts("[SD-DIAG] FAIL at CMD8: card answered CMD0 but stopped answering -> unstable supply (voltage drop at start-up current), bad contact or too long wires"); cs(false); return; }
    if (!v2 && r != 0x05) { puts("[SD-DIAG] FAIL at CMD8: unexpected answer"); cs(false); return; }
    printf("[SD-DIAG]   card is %s\n", v2 ? "SD v2 (SDHC/SDXC capable)" : "SD v1 (old SDSC)");

    // 5: ACMD41 until ready (R1 0x00); report every response type and the time taken.
    absolute_time_t start = get_absolute_time();
    unsigned loops = 0, no_answer = 0, idle = 0;
    uint8_t r55 = 0xFF, r41 = 0xFF;
    while (absolute_time_diff_us(start, get_absolute_time()) < 2000000) {
        r55 = send(55, 0, 0x65, NULL);
        r41 = send(41, v2 ? 0x40000000u : 0, 0x77, NULL);
        ++loops;
        if (r55 == 0xFF || r41 == 0xFF) ++no_answer;
        if (r41 == 0x01) ++idle;
        if (loops <= 3 || r41 == 0x00 || (r41 != 0x01 && r41 != 0xFF))
            printf("[SD-DIAG] 5 ACMD41 #%u: CMD55 R1=%02X ACMD41 R1=%02X\n", loops, r55, r41);
        if (r41 == 0x00) break;
        sleep_ms(5);
    }
    unsigned ms = (unsigned)(absolute_time_diff_us(start, get_absolute_time()) / 1000);
    printf("[SD-DIAG]   %u loops in %u ms: idle %u, no answer %u, last CMD55=%02X ACMD41=%02X\n",
           loops, ms, idle, no_answer, r55, r41);
    if (r41 != 0x00) {
        puts(no_answer ? "[SD-DIAG] FAIL at ACMD41: the card stops answering while it powers up its controller "
                         "-> supply too weak (module regulator fed with 3.3 V instead of 5 V, long GND), or contact"
                       : "[SD-DIAG] FAIL at ACMD41: card stays idle -> card defective or not SD (MMC?)");
        cs(false); return;
    }

    // 6: OCR -> capacity type.
    r = send(58, 0, 0xFD, NULL);
    uint8_t ocr[4];
    for (int i = 0; i < 4; ++i) ocr[i] = xfer(0xFF);
    bool hc = v2 && (ocr[0] & 0x40);
    printf("[SD-DIAG] 6 CMD58: R1=%02X OCR=%02X %02X %02X %02X -> %s\n", r, ocr[0], ocr[1], ocr[2], ocr[3],
           hc ? "SDHC/SDXC (block addressing)" : "SDSC (byte addressing)");
    if (!hc) { r = send(16, 512, 0x15, NULL); printf("[SD-DIAG]   CMD16 512: R1=%02X\n", r); }

    // 7: read LBA 0 at 4 MHz (the clock speed the drivers use).
    spi_set_baudrate(SPI, 4000000);
    static uint8_t sec[512];
    r = send(17, 0, 0x01, NULL);
    uint8_t token = 0xFF;
    for (unsigned i = 0; i < 100000 && token == 0xFF; ++i) token = xfer(0xFF);
    if (r != 0x00 || token != 0xFE) {
        printf("[SD-DIAG] FAIL at sector read: CMD17 R1=%02X token=%02X (at 4 MHz; try sd-diag 100 and check wire length)\n", r, token);
        cs(false); return;
    }
    for (int i = 0; i < 512; ++i) sec[i] = xfer(0xFF);
    xfer(0xFF); xfer(0xFF); cs(false); xfer(0xFF);
    printf("[SD-DIAG] 7 LBA0 read OK, signature %02X %02X\n", sec[510], sec[511]);

    // 8: file system type (the G1/G2 drivers need FAT32).
    uint8_t ptype = sec[450];
    bool boot_sector = sec[11] == 0x00 && sec[12] == 0x02 && sec[13] != 0; // 512 bytes/sector, no MBR
    if (boot_sector) printf("[SD-DIAG] 8 no partition table; volume label type \"%.8s\"\n", (const char *)&sec[82]);
    else printf("[SD-DIAG] 8 partition 1 type 0x%02X = %s\n", ptype,
                ptype == 0x0B || ptype == 0x0C ? "FAT32 (OK)" : ptype == 0x06 || ptype == 0x0E || ptype == 0x04 ? "FAT16 -> format as FAT32" :
                ptype == 0x07 ? "exFAT/NTFS -> format as FAT32" : ptype == 0x00 ? "empty" : "other -> format as FAT32");
    puts("[SD-DIAG] card answers; if \"sd\" still fails, the file system is the cause");
}

// Read the same sectors at several SPI clocks and compare with a slow reference read.
// A one-bit shift (55 AA read as AB 55) means MISO arrives too late for the sampling edge:
// long or loaded wires, resistor dividers on a 5 V module, or a too high clock.
#include <string.h>
#include "sd_spi.h"
#define STRESS_SECTORS 16
void sd_stress_run(void) {
    static uint8_t ref[STRESS_SECTORS][512], buf[512];
    if (!sd_spi_init_card()) { puts("[SD-STRESS] card init failed; run sd-diag"); return; }
    spi_set_baudrate(SPI, 400000);
    for (unsigned s = 0; s < STRESS_SECTORS; ++s)
        if (!sd_spi_read_sector(s, ref[s])) { printf("[SD-STRESS] reference read of LBA %u failed at 400 kHz\n", s); return; }
    printf("[SD-STRESS] reference: LBA 0..%u at 400 kHz, LBA0 signature %02X %02X\n", STRESS_SECTORS - 1, ref[0][510], ref[0][511]);
    static const unsigned khz[] = {1000, 2000, 4000, 8000, 12000};
    for (unsigned k = 0; k < sizeof khz / sizeof khz[0]; ++k) {
        spi_set_baudrate(SPI, khz[k] * 1000u);
        unsigned reads = 0, failed = 0, wrong = 0, bad_bits = 0;
        for (unsigned pass = 0; pass < 20; ++pass)
            for (unsigned s = 0; s < STRESS_SECTORS; ++s) {
                ++reads;
                if (!sd_spi_read_sector(s, buf)) {
                    ++failed;
                    if (!sd_spi_init_card()) { printf("[SD-STRESS] %5u kHz: card lost; stop\n", khz[k]); return; }
                    spi_set_baudrate(SPI, khz[k] * 1000u);
                    continue;
                }
                if (memcmp(buf, ref[s], 512)) {
                    ++wrong;
                    for (int i = 0; i < 512; ++i) bad_bits += (unsigned)__builtin_popcount(buf[i] ^ ref[s][i]);
                }
            }
        printf("[SD-STRESS] %5lu Hz: %u reads, %u failed, %u with wrong data (%u bits)%s\n",
               (unsigned long)spi_get_baudrate(SPI), reads, failed, wrong, bad_bits,
               failed || wrong ? "  <- unreliable" : "  OK");
    }
    spi_set_baudrate(SPI, 4000000);
    puts("[SD-STRESS] done; the drivers use 4 MHz");
}

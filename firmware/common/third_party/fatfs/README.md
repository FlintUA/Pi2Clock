# FatFs R0.16

Generic FAT/exFAT file system module by ChaN, <http://elm-chan.org/fsw/ff/>, taken unchanged from the
release R0.16 (`ff.c`, `ff.h`, `ffunicode.c`, `diskio.h`; licence in `LICENSE.txt`, a 1-clause BSD-style
licence). Used by the G2 firmware for the microSD card (long file names in UTF-8, FAT32 and exFAT,
read-only). The configuration `ffconf.h` and the disk layer `diskio.c` belong to the firmware:
`firmware/pico2w_g2/drivers/`.

#pragma once
// Step-by-step, read-only SD card diagnosis with raw responses (USB command sd-diag [kHz]).
void sd_diag_run(unsigned khz);
// Repeated reads of LBA 0..15 at 1/2/4/8/12 MHz compared with a 400 kHz reference (sd-stress).
void sd_stress_run(void);

# Bluetooth A2DP source (shared by G1 and G2)

Moved here from `experiments/bluetooth_a2dp_nest/nest_autotest/` on 2026-12-02 so that G2 can use the
Bluetooth speaker support of G1 (G1 behaviour unchanged). `patch_a2dp_source.cmake` turns the BTstack
example `a2dp_source_demo.c` of the installed Pico SDK into the clock's A2DP source at configure time; the
upstream file is not redistributed. The clock side is declared in `clock_a2dp_control.h`; the PCM ring the
sender reads is `firmware/common/audio/pcm_ring.*`. History and measurements: [doc/BT_AUDIO_CHAIN.md](../../../doc/generations/g1/BT_AUDIO_CHAIN.md).
The standalone experiment in `experiments/bluetooth_a2dp_nest/nest_autotest/` builds from these files too.

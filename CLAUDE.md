# Pi2Clock — instructions for Claude Code
@AGENTS.md

- Single working copy: C:\Users\Flint123\projects\Pi2Clock, synced with https://github.com/FlintUA/Pi2Clock. Start with `git pull --ff-only`, finish with commit and push.
- Current generation is G2 (firmware/pico2w_g2, shared modules in firmware/common). G1 (firmware/pico2w_c) is finished and maintained. G0 in generations/g0-micropython is archived and read-only. Documents: G2 in doc/generations/g2/, G1 in doc/generations/g1/, index in doc/README.md.
- Never flash a clock (USB or OTA) without explicit approval for that specific build.
- G2: work on branch codex/g2-firmware; merge into main and tag only with the user's approval. Build with build-g2.ps1 (C:\pico_clock_compile\g2-firmware\pi2clock_g2.uf2). The G2 prototype is on COM7; never flash COM8 (the G1 clock) with G2 firmware. Host tests: cmake -S firmware/pico2w_g2/tests -B build/g2-host-tests; cmake --build build/g2-host-tests --config Debug; ctest --test-dir build/g2-host-tests -C Debug.
- G1: build with build-clock-bt.ps1 into short ASCII paths under C:\pico_clock_compile\. After installing: verify version/build ID and settings over COM8, release COM8 and stop for user testing. Host tests: cmake -S firmware/pico2w_c/tests -B build/host-tests; cmake --build build/host-tests --config Debug; ctest --test-dir build/host-tests -C Debug.
- Helix decoder for both: third_party\Helix-MP3-Decoder (gitignored, pinned commit e4f5ada).
- Never write Wi-Fi SSIDs or passwords into files, logs or reports.

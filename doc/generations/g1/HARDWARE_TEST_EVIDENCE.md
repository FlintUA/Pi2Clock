# Confirmed hardware test evidence

This summary covers the assembled Pico 2 W clock on COM8. Each section identifies its evidence source: direct COM8 verification, user tests or reconstructed historical project records. Software-only results and remaining physical checks are stated separately.

## November 13 extended overview installation

The user separately approved installation of substage 1. The reviewed UF2 was 1,757,696 bytes, SHA-256 `1CEBED741FD86D248A0ABDAF7A6D38412AF64F4141AC443B4131A5A48FD78E95`. COM8 startup/build verification passed with `697c062da090-dirty-bt-mp3-wifi-phone`; image end was `0x100d67f4`. The identical dirty identity of earlier candidates makes the hash and new overview fields important for identification. The user subsequently reported that the overview was generally working correctly and asked about Bluetooth connection from the browser. This is broad acceptance, not individual confirmation of every ringing/snooze/network combination; browser Bluetooth management remains planned.

Flash guard remained OK; v12 slots retained valid sequences 152/153. Pre/post checksums matched for five alarms, fifteen birthdays and volume/language/output/light preferences. Wi-Fi returned in HOME mode and NTP synchronized. Read-only HTTP verified all new page IDs and overview data: 2026-11-13/Friday, sound ON, no active/deferred/snoozed alarm, next slot 4 at 15:00, Bluetooth OFF with no name, home network ready and a successfully applied NTP reference at UTC+1. No timer, audio, settings or alarm action was issued during these checks. COM8 was released. User phone rendering, physical state transitions and actual ringing/snooze display remain pending; no four-client/audio test is claimed.

## November 13 About installation

With separate user approval on November 13, the reviewed About UF2 was installed through COM8. SHA-256: `1F2A16509C308BB9FB9881D03C0E5CD2496E0FB0256E7C482F9018CC502551D6`, 1,742,848 bytes. USB reported `1.0.0+23.g697c062.dirty`, build `697c062da090-dirty-bt-mp3-wifi-phone`. The pre-install firmware shared that dirty identity, so the UF2 hash and newly served About metadata distinguish this installation. Image end changed from `0x100d457c` to `0x100d4afc`.

The updater verified startup and Flash guard OK. v12 A/B sequences 150/151 remained valid and unchanged. Home Wi-Fi and NTP recovered. Pre/post HTTP checksums matched for all five alarms, fifteen birthdays and the ten volume/language/output/light preferences. `/status.json` returned Speaking Clock, Pico 2 W board identity, FlintUA and the version/build matching USB. The served page contained the About disclosure and its metadata fields. These were read-only checks; no setting, timer or playback command was sent. COM8 was released. The user subsequently confirmed About worked on the phone. This accepts About, not the later expanded overview candidate.

## November 13 expansion user report

On 2026-11-13, the user reported that several recent improvements had been completed, tested and worked correctly, and requested documentation reconciliation and next-step planning. The inspected working tree is based on `697c062` with uncommitted firmware, tests, interface and documentation changes. No exact installed build ID or detailed test log accompanied that report, and no COM8 capture or new installation was performed during this documentation review.

The corresponding source contains fifteen birthdays, a 1..86,399-second countdown, three scrolling timer wheels with continuous digit scaling/fading, row-based Previous/Play-Pause/Next plus Stop, and alarm-track Test/Stop. The latest row layout is specified in WEB_CONTROL_SPEC.md and supersedes the earlier circular proposal. Record the user's report as broad functional acceptance; do not assign an invented clean build ID or claim that every listed feature was individually tested.

Separate checks remain for slot 15 persistence and timed delivery, v14 on real Flash after save/restart, optional-year persistence, a full-length countdown, both audio outputs, priority guards, audition completion/Stop after pause, and four simultaneous browsers in home/direct modes. Existing stable-release persistence evidence does not automatically close these new scenarios.

Software verification on this date: a clean MSVC Debug rebuild passed all seventeen registered CTest checks, including the production-script slider/audition and timer-wheel checks. The initial incremental run stalled in the timer-controls executable; it was stopped and the suite rebuilt cleanly before recording the passing result. This follows the existing warning about stale header-dependent objects. No firmware source was changed for this documentation task. This test run is not a real four-client HTTP or Bluetooth audio test.

## Phone-control acceptance through build 499e78c

Documentation reconciled on 2026-11-12. These results belong to the experimental `codex/phone-control` branch, not stable v1.0.0.

| Build | Evidence |
| --- | --- |
| `10c22e15f5e9-bt-mp3-wifi-phone` | User confirmed home access without repeated pairing and direct reconnection without re-entering the Wi-Fi password. |
| `b37ec35760a0-bt-mp3-wifi-phone` | User accepted the LCD progress indication when returning from direct to home mode. Exact transition duration was not measured. |
| `44ca0814caac-bt-mp3-wifi-phone` | User accepted browser player transport controls without observed problems. |
| `aa20a9cc4962-bt-mp3-wifi-phone` | User accepted browser settings. |
| `3d87e9900de5-bt-mp3-wifi-phone` | User accepted the general five-alarm/five-birthday editors and requested a single birthday date field. |
| `d51dd7adf5b8-bt-mp3-wifi-phone` | User found revised dates/mobile fields generally satisfactory, then requested volume/brightness sliders. This does not individually confirm known-year Flash persistence. |
| `499e78c94a0c-bt-mp3-wifi-phone` | User reported that everything worked after the four live sliders were installed. This is broad functional acceptance. |

For the last installation, the candidate UF2 was 1,722,880 bytes with SHA-256 `55A42206341DDD2B1E72ED8F94FA31A22B39BAE42A02BD5FF8F65B6D6F49F8AF`. The updater verified `1.0.0+22.g499e78c` and the exact build ID on COM8. SD/FAT32 and LCD initialized. Post-install diagnostics reported Flash guard OK, valid v12 A/B sequences 134/135, timer/alarm/player idle, no pending save, home network address present and NTP synchronized in Europe/Berlin. Bluetooth was inactive during this automated verification; it is not a BT playback test.

Pre/post serial checksums matched for all five alarm and five birthday rows. No browser setting command was sent during the automated check. Read-only HTTP returned four range inputs and saved levels LOCAL 12, BT 11, day 100%, night 100%. This confirms the served UI and unchanged existing configuration, not persistence of a newly edited birth year or slider value through another power cycle.

All sixteen host checks passed with Node.js available, and both web and ordinary profiles built. The production-script slider regression covers network/retry/conflict cases in simulation; a real mobile-width browser preview had no horizontal overflow. Remaining device acceptance includes two browsers/revocation, same-record conflicts, optional-year save/restart, sliders after save/restart and the explicit direct/home by LOCAL/BT combinations. See the [remaining checklist](../../../experiments/phone_control_ap/README.md#remaining-web-release-acceptance). Router outage, full AUTO light transitions and the intermittent Bluetooth double sound remain deferred.

## External LCD illumination acceptance

Build ab06727 (1.0.0-rc.1+25.gab06727) was installed with separate approval. On first boot with the existing v10 records, COM8 reported `mode=OFF day=100% night=20% applied=0%`. Pre/post snapshots matched for all five alarms, all five birthdays, audio output preferences, both volume levels and the Bluetooth catalog and selected speaker. The Flash guard was OK, Portable resumed A2DP and NTP synchronized.

The user confirmed that illumination switched on and off, brightness adjustment worked, and there was no audible interference during the test. In a separate restart test, the user confirmed that the chosen brightness returned and the alarms, birthdays, speaker and audio settings were retained. This is user-reported persistence on the v11-capable firmware. The Flash slot version was not read again after this restart. AUTO transitions at 07:00 and 22:00 are deferred.

## November 9 Bluetooth recovery, saved Nest selection and periodic NTP sync

On build 7378aa1 (1.0.0-rc.1+22.g7378aa1), the user turned JBL Link Portable off and back on while the clock remained powered. The user reported that Portable reconnected automatically in about one second after switch-on and played the clock's audio. The timing is a user estimate from this test.

In a separate user test, the clock was restarted with Google Nest Audio selected and the speaker left powered. The user reported immediate automatic reconnection and successful audio playback. This confirms that the preferred Nest selection survived a clock restart.

In a separate passive COM8 capture on the same build, NTP reported a successful RTC synchronization at 15:21:46 CET, before Portable connected. This confirms a periodic refresh under normal network conditions. Wi-Fi outage recovery and periodic synchronization during active Bluetooth playback remain unverified.

## November 9 additional Bluetooth audio devices

These are short user-reported checks on build 7378aa1.

| Device | Observed behavior |
| --- | --- |
| SilverCrest SSTB 10 C2 | Music played normally. The clock's volume control had no audible effect, while the speaker's own buttons worked. The user estimated that the first quarter-second of time and date announcements was clipped. |
| Logitech PRO X 2 | Playback worked, announcement beginnings were audible, and the clock's volume control worked. |

Absolute Volume support and the cause of the clipped speech on the SSTB 10 C2 remain unverified.

## November 9 timer completion at the hourly boundary

In the user-supplied COM8 log, the timer finished at 16:59:59 RTC and started two MP3 segments over Bluetooth. At 17:00:00 RTC, the scheduled announcement logged `skipped=TIMER_PRIORITY`. Both timer segments reported zero underruns and playback completed at about 17:00:10 RTC. The user heard the timer announcement only. This verifies timer priority at an hourly boundary. An idle hourly announcement and a scheduled alarm were not observed in this excerpt.

In a separate daytime test with Portable connected, the user confirmed normal hourly speech at 18:00 and a scheduled Daily alarm at 18:02. This result is user-reported and has no accompanying COM8 transcript.

## November 8 explicit Bluetooth disconnect acceptance

Build 7378aa1 (1.0.0-rc.1+22.g7378aa1) was installed with separate approval. Pre/post read-only COM8 snapshots confirmed identical five alarm configurations, five birthday entries, four output preferences, independent volume levels and both known speakers with paired=YES. Flash v10 A/B sequences 88/89 and the legacy record were retained; Flash guard was OK. Portable returned to A2DP ACTIVE at 44100 Hz under the previously enabled policy, and NTP reported configured=YES/synced=YES after reboot. COM8 was released.

The user first confirmed connecting and disconnecting work. They then reported disconnecting power, powering the clock again and performing a scan, with no automatic reconnection. This confirms persistent OFF across a power cycle and no automatic return in that tested post-reboot scan scenario. The report did not separately cover scan cancellation/timeout, speaker-initiated reconnect rejection, or later recovery after an accidental link loss. Those remain targeted checks in TESTING.md. The cause of the intermittent double speaker sound remains unconfirmed.

## November 8 Wi-Fi/NTP and Bluetooth coexistence

After local provisioning with configure-wifi.ps1 on build 7964939, a direct read-only COM8 check reported configured=YES, radio=READY and synced=YES for Europe/Berlin, with offset=3600 and last_sync_age=16s. RTC output continued. Portable remained A2DP ACTIVE at 44100 Hz. Flash guard was OK, both A/B records were valid v10 (sequences 88/87), and autosave was IDLE. Credentials were neither read back nor included in the diagnostic output. COM8 was released afterward.

The user then confirmed Bluetooth playback works with Wi-Fi enabled. This establishes initial NTP synchronization and basic audio coexistence, not an overnight run, hourly resynchronization, network-outage recovery, reboot persistence of provisioning, DST on hardware or a measured offline drift rate. The sanitized local transcript is build/diagnostics/wifi-first-status.log (ignored by Git).

## User acceptance before the three-minute snooze change

The user confirmed weekday alarm setup/firing and the delayed repeat work on the five-minute version. They then requested a shorter three-minute delay. After build 91d2fc7 was installed with separate approval, the user reported that it works correctly. This is user acceptance rather than a supplied timed measurement or complete serial transcript.

## November 8 LCD cursor acceptance

Build a0d5a9e (1.0.0-rc.1+11.ga0d5a9e, BT/MP3/Wi-Fi) was installed with separate approval. COM8 verification confirmed the exact build, Flash guard, unchanged five alarm entries, separate LOCAL/BT volumes, both known speakers and Portable A2DP ACTIVE at 44100 Hz. The user confirmed that steady underline focus works, then requested a more visible blinking cursor and selected hardware character-cell blinking. Build 755f55b (1.0.0-rc.1+12.g755f55b) was then installed with separate approval. COM8 confirmed the expected version, unchanged five alarm entries and output volumes, both saved speakers, and Portable A2DP ACTIVE. The user confirmed that hardware blinking is more visible. Build 4bad974 (1.0.0-rc.1+13.g4bad974) subsequently removed the redundant Volume menu item. It was installed with separate approval; COM8 confirmed its version, the same five alarms, separate volume levels, both saved speakers and Portable A2DP ACTIVE. The user then confirmed the updated menu works. Build 38182d4 (1.0.0-rc.1+15.g38182d4) added position-preserving player pause and the sleep timer. It was installed with separate approval; COM8 confirmed the version, unchanged five alarm entries, separate LOCAL/BT volume levels, both known speakers and Portable A2DP ACTIVE. The user reported that pause and sleep-time selection work and noted the blank sleep field at OFF. This report does not establish separate LOCAL/BT coverage or full 15-minute expiry. Build fa38eaf (1.0.0-rc.1+16.gfa38eaf) then added explicit OFF display and was installed with separate approval. COM8 verified its version, the same five alarms, LOCAL=16/BT=13, both known speakers and Portable A2DP ACTIVE. The user confirmed OFF is now clear. Full sleep expiry and output-specific pause coverage remain unconfirmed. Build 02b4a51 (1.0.0-rc.1+17.g02b4a51) then added spoken date, nearest-alarm information and the startup LCD/version splash. It was installed with separate approval; COM8 confirmed its version, the unchanged five alarms, both known speakers and Portable A2DP ACTIVE. The user reported that the new functionality works. This is broad user acceptance, not a supplied transcript covering every language/output, snooze forecast or missing-file fallback case.

## November 8 birthday firmware acceptance

Build 7964939 (1.0.0-rc.1+19.g7964939, BT/MP3/Wi-Fi) was installed with separate approval. The guarded updater confirmed the exact build, Flash guard and all five alarms. The subsequent user report was that the functionality works; a read-only COM8 snapshot also confirmed four user-enabled dates and one disabled slot, a valid v10 record (sequence 87) alongside the previous v9 fallback (sequence 86), unchanged alarm schedules/masks and audio preferences/levels, both saved speakers and Portable A2DP ACTIVE at 44100 Hz. Personal birthday dates are not reproduced here.

This confirms installation, UI configuration and a v10 save on hardware, plus broad user acceptance. It does not establish a separate timed birthday firing, yearly-repeat suppression across reboot, full 30-minute expiry, or audible LOCAL/BT melody coverage. Those remain focused coverage checks in TESTING.md. COM8 was released after the read-only check. Wi-Fi/NTP remained unconfigured; network synchronization and an offline drift rate have not yet been measured on this board.

## November 8 weekday/snooze firmware smoke test

Build 7119b5e (1.0.0-rc.1+7.g7119b5e, BT/MP3/Wi-Fi) was installed through the guarded updater. The exact build ID, Flash guard and alarm status were verified on COM8. All five pre-update enabled/time/sound/track fields were compared with the post-update snapshot and matched. Every old alarm loaded as Daily, mask 0x7f. LOCAL volume 16, BT volume 15, all four BT output preferences and both paired speakers remained present; Portable reconnected with A2DP ACTIVE at 44100 Hz.

A RAM-only test submitted alarm-audio-test 1 followed immediately by alarm-snooze. The log recorded BT alarm TEST start, STOP reason=SNOOZE_5_MIN, one sleeping snooze with remaining=300s, then successful alarm-snooze-cancel with count=0. Final audio-health showed no active timer, alarm, playback or pending occurrence. Saved schedules were unchanged. Flash A/B records remained v8 sequences 68/69, demonstrating that boot and snooze alone did not migrate/write settings.

This validates installation, v8 loading with daily defaults and USB snooze scheduling/cancellation. It does not validate physical GP28 operation, waiting the full five minutes, LCD custom-day editing, weekday firing on real dates, or v9 save/reboot on the board. Those acceptance steps remain in TESTING.md. Local transcripts: build/diagnostics/before-weekday-update.log, weekday-update.log and weekday-snooze-smoke.log (ignored by Git).

## November 8 passive COM8 Bluetooth capture

A direct, read-only 1800-second capture ran from 10:52:37 to 11:22:37 UTC (11:52:37-12:22:37 Europe/Berlin). The installed firmware reported 1.0.0-rc.1+4.g6d8beba.dirty, with Portable selected and A2DP ACTIVE at 44100 Hz. Manual/hourly/timer/alarm outputs all preferred BT; Wi-Fi was unconfigured. The speaker was connected to power, as confirmed by the user.

No stream pause/start/release, signaling release, reconnect, AVRCP disconnect or TONE event was recorded during this window. The 12:00 RTC hourly announcement ran at 11:01:19 UTC, completed with underruns=0, and returned to silence without restarting A2DP. A read-only status query after capture still showed A2DP ACTIVE/SILENCE, no music/timer/alarm and no pending save.

The user asked specifically about a possible double sound around 12:15. Neither the PC 12:14-12:16 CET interval nor the RTC 12:14-12:16 interval contains a non-RTC event. This is a text capture, not an acoustic recording: it cannot confirm whether the sound occurred or identify its source. Absence of logged profile transitions does not exclude speaker-local sounds or lower-level audio/controller issues. The cause remains unresolved.

The raw local capture is stored under build/diagnostics/bt-before-minus.log and is ignored by Git. This capture predates the additional MINUS-hold exit firmware; it does not validate that physical gesture.

## November 8 timer controls and output routing

The user log covering 11:23:45-11:26:50 confirms accelerated TIMER selection with 1/5/10-minute steps, reset to one-minute steps on reversal, a 60-second LOCAL countdown with start/finish audio, cancellation audio, GP28 editor entry and MINUS exit from its first field. It does not confirm the complete HOUR/MIN/SEC path or muting during music.

Portable connected and played folder 08 track 012 with underruns=0. Timer audio remained LOCAL because its output preference is independent. The user subsequently changed the timer output and confirmed it works on the external speaker. The new extended player and BT labels were implemented after this log and are not hardware-validated by it.

## About screen

The user confirmed the two-page About menu works after commit d8f2c57: Speaking Clock / Pico 2 W and firmware version / by FlintUA. This confirms the existing screen and controls; the later Git-tag version generator still requires a rebuilt-firmware check on the device.

## Encoders and buttons

The [November 6 audit](../../history/C_MIGRATION_AUDIT_2026-11-06.md#fat32-directory--file-read-diagnostics-implemented-2026-11-06) explicitly records user confirmation that the timer encoder works after relocation to GP12/GP13. Volume button GP20 was verified through sound ON/OFF in serial logs and on the LCD; no firmware change was required for that button.

The rotation signals moved from DT/CLK GP11/GP10 to GP12/GP13. Encoder buttons remain GP20 (volume) and GP19 (timer). The November 7 user log includes encoder TIMER CW/CCW and button TIMER PRESS/RELEASE with Bluetooth menu navigation and confirmation.

## SPI microSD

[Commit 85369eb](https://github.com/FlintUA/Pi2Clock/commit/85369ebe2af2bbf4994ca601ce5b201ccf30d3ee) recorded a successful test on November 6, 2026 at 21:28:

```text
[SD] SPI1 initialized: SDHC/SDXC, bus=3947368 Hz, read-only
[SD] FAT32 detected at LBA 128, 7741440 sectors, sectors/cluster=8
[SD] PASS: SPI sector read + FAT32 boot sector
```

Wiring: GP8 MISO, GP9 CS, GP10 SCK, GP11 MOSI. The connected module is rated for 3.3 V, and the 4 GB FAT32 card contains copies of the DFPlayer files. See [HARDWARE_PICO2W.md](HARDWARE_PICO2W.md) for signal and module power connections.

At 21:39, the same [audit](../../history/C_MIGRATION_AUDIT_2026-11-06.md#full-sd-fat32-directory-and-file-lookup-verified-conservative-jbl-level-2026-11-06-2139) recorded 27 root directory entries, files in folder 07 and successful access to 07/001.mp3: 53103 bytes, first cluster 1476, ID3 header. The RTC kept running and A2DP was ACTIVE at 44100 Hz.

## MP3 and Bluetooth

The same audit records a November 7 test at 07:43 confirming MP3 reads from SPI/FAT32 and Helix decoding: 4096 PCM frames, 48000 Hz, 192000 bits/s.

In the [Pico2W clock chat](chatgpt-conversation://6aedc619-12a0-83eb-8dfe-f136af0ced90), the user supplied sd-list 08 output containing MP3 files and confirmed audible music on Nest, followed by successful connection and music on Portable.

The attached log in the [Pico2W clock, part 2 chat](chatgpt-conversation://6aef4851-6a7c-83eb-b02c-62756a5107b1) shows completed playback of /01/016.mp3 and /02/044.mp3, conversion from 48000 to 44100 Hz and underruns=0. It also records rotation of both encoders and button presses.

## Known devices v7 and reconnection: November 7 hardware test

The user identified two speakers: JBL Link Portable (name Portable, MAC 04:21:44:FA:A9:0E) and Google Nest Audio (name Nest).

The 19:25-19:27 log confirms discovery, Portable selection, A2DP/SBC at 44100 Hz, AVRCP, device acceptance after Stream ACTIVE and subsequent autosave=OK. The bt-devices command shows one known entry named Portable with paired=YES.

The user confirmed power disconnection and successful automatic reconnection. In the 19:30 log, COM8 disconnects and returns; the connection to 04:21:44:FA:A9:0E is restored, A2DP starts at 44100 Hz and AVRCP opens. The supplied excerpt contains no scan commands.

After reconnection, a manual 19:30 announcement successfully plays /01/019.mp3 and /02/030.mp3. Both segments are converted from 48000 to 44100 Hz and finish with underruns=0; the final result is BT-SPEECH COMPLETE, all segments delivered. The RTC continues running.

Discovery, connection, saving the selected Portable and reconnection after power loss are therefore hardware confirmed. Power disconnection is user confirmed; the log shows restored connectivity and subsequent audio.

## Deletion test and remaining checks

The user tested bt-forget 1 on November 7 at 19:40. Before deletion there was one Portable entry with paired=YES. The command printed Forgotten, A2DP and AVRCP disconnected, and routing switched to LOCAL. Five seconds later, autosave=OK appeared. A subsequent bt-known showed count=0 and an empty preferred target. The user confirmed successful deletion. This excerpt does not test whether deletion remains effective after another power cycle.

The current menu can show Portable twice: once as a known device and once as a scan result with the same MAC. This is duplicate presentation, not a second speaker.

## Two saved speakers: switching without scanning (November 7, 19:46-19:47)

The user confirmed switching between saved Portable and Nest without scanning. The supplied log shows Portable -> Nest, then Nest -> Portable: selection of entries 2 and 3 in the Bluetooth menu, direct MAC connection and successful A2DP/SBC at 44100 Hz plus AVRCP in both directions. No BT-SCAN starts in this excerpt.

Each switch is followed by a complete manual time announcement: 19:46 on Nest and 19:47 on Portable, two MP3 segments each, underruns=0. Nest has a recorded autosave=OK. At the end of the excerpt, saving the subsequent Portable selection is still pending, so this excerpt does not confirm persistence of that final selection.

For both switches, the first direct connection attempt immediately after release of the previous channel returned 0x56. In the installed BTstack, this is BTSTACK_MEMORY_ALLOC_FAILED. The automatic retry after 5000 ms returned 0x00 and restored the connection. A possible relationship to incomplete resource release from the previous channel needs separate investigation; the log does not establish the cause. The clock continued running during the wait.

The user separately confirmed that the LCD displays speaker names without MAC addresses. Remaining checks are persistence of deletion after power loss and booting with Nest selected. Portable reconnection after power loss is already verified.

## Quick controls: approved installation, November 13, 2026

After explicit user approval, the integrated phone/BT/MP3/Wi-Fi profile was installed through COM8. The reviewed UF2 was 1,766,912 bytes, SHA256 `EA6990E10B989BA309D00BEDE2D89F71970EAAAAD0A5B2B5E3F386AB23A0AC7F`, built from commit `38a8743a6cea3b2382570dafe93b4293cf18ae9a`.

Post-install USB and HTTP reported version `1.0.0+24.g38a8743` and build `38a8743a6cea-bt-mp3-wifi-phone`, without a dirty suffix. Both Flash slots remained valid with sequences 162/161 and schema v12; the image guard was OK. Home Wi-Fi returned at `192.168.2.116`, NTP reported synchronized Europe/Berlin time, and Bluetooth recovered an ACTIVE 44100 Hz stream. No timer, alarm, MP3 or speech was active during verification.

Read-only HTTP checks confirmed the overview and all five quick-control element IDs. Five alarms, fifteen birthday records and ten persistent preference fields produced the same pre/post SHA256: `E25CFB7A3D7C26410D9DD8FFD51DECD420D762A80F7E1602B8765D63001A75A0`. The idle, unsaved timer selection reset from 540 to 60 seconds on reboot; this was not an active countdown or a persistent preference.

No HTTP control actions or audible test commands were sent during post-install verification. COM8 was closed and released. User acceptance of sound on/off and time/date/nearest-alarm speech is pending, as are the separately listed four-client/audio-load cases. Stable main and the v1.0.0 release were not changed.

### Quick-control user acceptance and deferred wording

After installation, the user reported that everything works. This is general acceptance of the tested quick controls, not individual evidence for every route, language, failure case or four-client load. The user specifically confirmed that Speak next alarm refers to the upcoming alarm, but reported a fired-alarm introduction before its date and time. The user deferred phrase replacement until functional development is complete and audio assets are refreshed. No firmware or audio change, rebuild or installation was performed for this feedback.

## Live alarm controls: approved installation, November 13, 2026

After explicit user approval, the integrated phone/BT/MP3/Wi-Fi UF2 from commit `97fd95185e3f26cb010e03e30336738b36456d24` was installed through COM8. Artifact: 1,774,592 bytes; SHA256 `40E22B5221059E507C6D4C49518C316537D8F7273C8072F57F47B13C79E60AE5`. The updater reported SUCCESS. USB and HTTP identify clean version `1.0.0+25.g97fd951`, build `97fd95185e3f-bt-mp3-wifi-phone`.

Startup verified SD/FAT32, LCD, RTC and inputs. Flash guard was OK with image_end `0x100d883c`; settings slots remained valid at sequences 162/161, schema v12. Five alarms, fifteen birthdays and ten persistent preferences have identical pre/post checksum `E25CFB7A3D7C26410D9DD8FFD51DECD420D762A80F7E1602B8765D63001A75A0`. Home HTTP returned at `192.168.2.116`; NTP was synchronized for Europe/Berlin and the Bluetooth stream was ACTIVE at 44100 Hz after restart.

Read-only HTTP confirmed the three new alarm actions and runtime IDs: no active alarm, active_id=0, no snoozes, snooze_revision=1. No control action or audible command was sent and no schedule was edited during verification. COM8 was closed/released. Physical stop, three-minute repeat and cancellation behavior remain for user acceptance; four-client/audio-load evidence remains separate. The final clean-identity serializer fixture used 3,644 bytes of its 4,096-byte HTTP buffer (452 bytes free).

### Clarification after live alarm installation

The user reported inactive alarm-action buttons while a short countdown completion announcement was playing, and an apparent page refresh/jump. On clarification, the tested event was a countdown timer, not a scheduled alarm. This does not validate or invalidate the separately installed scheduled-alarm Stop/Snooze actions, which remain pending physical acceptance. Inspection confirmed that the existing web Cancel timer did nothing after countdown.running became false. The page polls JSON and has no full-page reload operation; the cause of the apparent jump is not established. A separate completion-audio Stop fix is prepared but has not been installed. No device schedules were changed and no audible device commands were sent during this investigation.

## Scheduled-alarm snooze/cancellation acceptance and timer fix installation

On November 13, the user confirmed the scheduled alarm repeated after three minutes and that cancellation worked. This is user acceptance of those reported actions on the preceding installed `1.0.0+25.g97fd951`, not individual evidence for every output, concurrency case or stale-request scenario.

With separate explicit approval, the countdown completion-audio fix from commit `3717033d06c48c6a82381372d03bc06f76f33847` was installed through COM8. Reviewed UF2: 1,777,664 bytes, SHA256 `DC4B326319887B1BC98C23AADEEA29505B0748707C43B178644B493F3024A5EC`. The updater reported SUCCESS; USB and HTTP identify clean version `1.0.0+26.g3717033`, build `3717033d06c4-bt-mp3-wifi-phone`. Flash guard was OK, image_end `0x100d8ea4`, and the two settings slots remained valid at sequences 170/171, schema v12.

Five alarms, fifteen birthday records and ten persistent preferences match their immediately pre-install checksum `B418CC407F1AC737DDCB0129194A78C2A94E9212B847ECF6AAEBABAC65387BC4`. This checksum differs from earlier installations because the user changed settings during testing; it is not an installation-induced difference. The idle unsaved timer selection reset from five seconds to the default sixty seconds on restart. Home HTTP returned at `192.168.2.116` and Europe/Berlin NTP synchronized. Bluetooth remained OFF under the saved explicit-connect policy; no connection was initiated by the verification.

Read-only HTTP confirmed Stop timer sound and timer_sound_id=0, with no active alarm or pending snoozes. No web control or audible test command was sent. COM8 was closed/released. User testing of the timer completion stop, observed latency and reported page jump remains pending.

### Countdown completion stop: user acceptance

After installation of `1.0.0+26.g3717033` and the requested countdown-stop check, the user confirmed that it works correctly. This closes general acceptance of the separate Stop timer sound fix. The report does not include measured response latency, individual LOCAL/Bluetooth runs, stale-request/concurrent-client testing or a separately isolated cause for the earlier page jump. Scheduled-alarm three-minute repeat and cancellation were separately accepted in the preceding report.

## Independent timer completion choices: approved installation, November 13

After explicit approval, the integrated web/BT/MP3/Wi-Fi image from commit `e5593d11ac93d5aca3ada52fe1fd44ba42f85824` was installed through COM8. Reviewed UF2: 1,786,368 bytes, SHA256 `8E0F2CF1D00353C5DCDE9F8E1C5882A2F663D29523B2CEB950AC99BD5B928A0E`. The updater reported SUCCESS. USB and HTTP identify clean version `1.0.0+27.ge5593d1`, build `e5593d11ac93-bt-mp3-wifi-phone`.

Startup checked SD/FAT32, LCD, RTC, radio and inputs. Flash guard was OK with image_end `0x100d9f04`. Both settings slots remain valid at sequences 172/173, schema v12: merely loading this build did not migrate or save them. Five alarms, fifteen birthday records and ten existing persistent preferences match their immediately pre-install checksum `B418CC407F1AC737DDCB0129194A78C2A94E9212B847ECF6AAEBABAC65387BC4`. The unsaved idle timer selection reset from five to sixty seconds on reboot.

Read-only HTTP verified the new checkbox/select/track controls and defaults timer_voice=1, timer_sound=0, timer_track=1. Home HTTP returned at `192.168.2.116`, Europe/Berlin NTP synchronized, and Bluetooth remained OFF under the saved policy. No connection, timer, audio or settings command was sent during verification. COM8 was closed/released. Actual combinations, selected-card music, physical menu edits, Stop timer sound and v15 persistence remain for user testing. The final clean-identity serializer fixture used 3,722 bytes of the 4,096-byte HTTP buffer (374 bytes free).

## Random event music: approved installation, November 13

After explicit user approval, the integrated phone/BT/MP3/Wi-Fi image from commit `36286e9c23276c1f0a83814d9e4b267ee8014858` was installed through COM8. Reviewed UF2: 1,792,512 bytes, SHA256 `8DAE8BE21EDB1C87BE5B3608DEB390A190F81A3CCB6D13CF123A25BFE6F77914`. The updater reported SUCCESS. USB and HTTP identify clean version `1.0.0+28.g36286e9`, build `36286e9c2327-bt-mp3-wifi-phone`.

Startup cached 78 numeric folder-08 music files from the SPI FAT32 card before radio startup. This verifies discovery/catalog availability on that card, not equality with the DFPlayer card or decoding of every file. LCD, RTC, radio and inputs initialized. Flash guard was OK with image_end `0x100dab64`; settings slots remained valid at sequences 174/173, schema v12. Installing/loading did not migrate records or enable random mode.

Five alarm records (enabled/time/days/sound/fixed track), fifteen birthdays and thirteen previous persistent preferences match their pre-install checksum `685E629D03B0B2D2E34A95ECBB3D1D13044505060DF2BFEEE5C9D3F6C8DB0449`. The checksum excludes alarm API revision tokens because their lossless bit allocation changed to represent RANDOM without collisions. New timer_random defaulted to 0; timer_voice=1, timer_sound=0 and timer_track=1 were retained. Home HTTP returned at `192.168.2.116`, Europe/Berlin NTP synchronized and Bluetooth remained OFF under the saved policy.

Read-only HTTP confirmed timer_random controls and random alarm selection. No connection, timer, alarm or settings action was sent; COM8 was closed/released. Actual random playback, per-occurrence selection, same-track snooze, LOCAL/BT output and v16 save/power-cycle persistence remain for user testing. The final clean-identity full-status fixture used 3,739 bytes of 4,096 (357 free).

### Random-music feedback and pre-warning asset confirmation

After the random-music installation the user reported correct operation. This is general acceptance, without individual per-slot, output or persistence transcripts. The user later confirmed that both cards are identical and music numbering is contiguous. Sparse numeric catalog support is retained. For the proposed five-second warning, the user identified beep_01.mp3 as a short single beep and beep_02.mp3 as the half-hour double beep. The supplied screenshot shows the original beep_01.mp3 at 11,612 bytes. The repository's mapped 19/001.mp3 has the same size and local ffprobe duration 0.197333 seconds (48 kHz mono). No audio asset was edited, no settings/audio command was sent to the device, and the new warning has not yet been installed or accepted on hardware.

## Five-second warning: approved installation, November 13

After explicit user approval, the integrated phone/BT/MP3/Wi-Fi UF2 from commit `90b047a2edfb6af16bbad06acf6a1cea1d5280b1` was installed through COM8. Reviewed artifact: 1,804,288 bytes, SHA256 `1DCC4CC0C0906903256D1550EDDCD519F570A4395D57F86BF19F68E0CB3C0914`. The updater reported SUCCESS; USB and HTTP identify clean version `1.0.0+29.g90b047a`, build `90b047a2edfb-bt-mp3-wifi-phone`.

Startup checked SD/FAT32 and cached 78 music files, then initialized radio, LCD, RTC and inputs. Flash guard was OK with image_end `0x100dc2a4`; slots remained valid at sequences 176 (v15) and 175 (v12). Merely loading the new firmware did not migrate/save the records. Five alarm records, fifteen birthdays and fourteen existing persistent preferences match their pre/post checksum `D2EA149537142527DF2E7F87CDF909B247AC28DCFD6915F29D0185B2C53AAA29`. As in the previous check, alarm revision tokens are excluded from the semantic record comparison. The idle unsaved timer selection reset from four to sixty seconds on restart.

Read-only HTTP confirmed timer_warning=0 and its checkbox. Existing timer_voice=1, timer_sound=2 (no extra completion sound), timer_track=1 and timer_random=0 were preserved. Home HTTP returned at `192.168.2.116`, Europe/Berlin NTP synchronized, and Bluetooth stayed OFF under its saved policy. No control/settings/connection or audible test command was sent. COM8 was closed/released. Hardware cadence, cancellation, mute, zero priority and v17 save/power-cycle persistence remain for user testing. The final clean-identity full-status fixture used 3,757 bytes of 4,096 (339 free).

### Pre-warning feedback: mobile checkbox and quiet LOCAL beep

After installation of 1.0.0+29.g90b047a, the user reported that physical warning selection works but the beep is very quiet relative to completion speech. The supplied phone screenshot shows the warning checkbox collapsed to a dot and excessive per-field Apply buttons. This is partial physical acceptance, not confirmation of cadence or audibility. Read-only HTTP showed warning=1, Bluetooth OFF and Bluetooth-preferred timer routing (LOCAL fallback), idle audio, LOCAL volume 16 and BT volume 23. No settings/playback command was sent. The layout and LOCAL startup-bound fixes are prepared; installation and a fresh phone/audio test are pending.

## Scalar settings: approved installation and short-beep investigation, November 13

With explicit approval, commit `31ba195b16b8d1de58be7ed1eab391e72b307138` was installed as `1.0.0+30.g31ba195`, build `31ba195b16b8-bt-mp3-wifi-phone`. Reviewed UF2 was 1,804,800 bytes, SHA256 `67F08965860ACF6FCAB96A8ABAB11AD0F1AC161597010FCE213B31B2CC94AB30`. Startup, Flash guard (actual image_end `0x100dc3a4`), HOME HTTP and Europe/Berlin NTP passed. Five alarms, fifteen birthdays and fifteen scalar preferences matched pre/post checksum `37E40F639C5AC7038A94D24D851BD189E7A9D4FBAFD433939FC5740FB7736504`. Both Flash slots remained v17. COM8 was released. This establishes installation/preservation, not phone acceptance or improved sound.

The user reported very quiet partial clicks after installation. User-started timer capture and separate ordinary beep playback do not establish a software cutoff; see [measurements and pending audio test](WEB_SCALAR_SETTINGS.md#subsequent-device-evidence). Audio investigation is deferred at the user request. Browser player mode/sleep follows as a separately reviewed, uninstalled stage.

## Browser player options: approved installation, November 13, and November 14 feedback

Commit `798da44b089e7fa7d4d3ba60a7b19f63e52b9abf` was installed after explicit approval as `1.0.0+31.g798da44`, build `798da44b089e-bt-mp3-wifi-phone`. Reviewed UF2: 1,811,968 bytes, SHA256 `19B3EDC87F5E6C17AA79A5092C1AC6803ACEE85396CBDBA6E29020851AFEE41D`. Updater SUCCESS; image_end `0x100dd1ec`, Flash guard OK, both v17 slots valid. Five alarms, fifteen birthdays and fifteen existing preferences retained pre/post checksum `4D4F75424412ABB2A3228AB66318A5BB08EDF01B55024417DF0FBA41E43B03DA`. HTTP showed mode/sleep controls and closed-player zero sleep state; HOME/NTP were ready. No music or signals were started during verification; COM8 was released. The clean-version maximum serializer fixture used 3,810/4,096 bytes.

On November 14 the user reported everything working. This is general acceptance of the installed player controls; no distinct full 15-minute expiry, paused expiry or four-client transcript was supplied. Automatic-announcement/quiet controls follow as an uninstalled candidate.

## Browser announcement options: approved installation and feedback, November 14

Commit `08b93c56e07faec5edaf5aa7f5cfe08b2f808e80` was installed after separate approval as `1.0.0+32.g08b93c5`, build `08b93c56e07f-bt-mp3-wifi-phone`. Reviewed UF2 was 1,821,184 bytes, SHA256 `E732812F6B69FD39CCC25E1F291B27C380C50F9E75DFA4C3C7BE3FA8DD2F3B9C`. Updater SUCCESS; image_end `0x100de374`, Flash guard OK and both v17 slots valid. Five alarms, fifteen birthdays and fifteen previous preferences matched pre/post checksum `9BFA57C16EE24B46D823151F69E2E49970EB27C06E528241CA46C769C52D9467`. HTTP exposed all seven controls with auto ON, VOICE, half-hour OFF, exact OFF and quiet ON 22-06, matching startup-loaded state. HOME/NTP were ready, and the saved speaker reconnected with active A2DP. No sound/settings commands were sent during verification; COM8 was released. The user then reported that the options were present and working. Record general acceptance; actual boundary, reboot and output cases remain separately tracked.

## Browser clock: approved installation and isolated audio probes, November 14

After COM8 became available, the previously approved commit `c2dbec4516311c1a8ccda1b74ea69759d68e5786` was installed as `1.0.0+33.gc2dbec4`, build `c2dbec451631-bt-mp3-wifi-phone`. Reviewed UF2: 1,838,080 bytes, SHA256 `CC1F00F38049333D7D5101523D3AE109B38FA37873D72D89A6C8CDAC54AB766E`. Updater SUCCESS, image_end `0x100e04f4`, Flash guard OK and both v17 slots valid. Five alarms, fifteen birthdays and twenty-one scalar preferences matched pre/post checksum `D97FAE074077D7E8DBE132BB88D1280BBBA4F4D18CB08BCA151550D102C6A835`. HTTP confirmed clock_control=true, HOME, synchronized NTP without latest-request failure and connected Portable. No RTC-changing command was sent. Functional clock-control acceptance remains pending.

At the user request, the old 19/001 was played separately through DFPlayer and Portable without changing either 18/30 level. The BT decoder consumed 8,467 output frames at 44.1 kHz with EOF and zero underruns; this proves digital delivery, not audibility. The user reported no audible cue. Audio returned idle and COM8 was released. The user subsequently selected a single pulse from the working 07/015 double beep as a temporary replacement. The repository asset is prepared; neither card replacement nor hardware acceptance of that new cue has been established. See TIMER_PREWARNING.md.

## Browser Bluetooth: approved installation and page report, November 14

After explicit approval, commit `5c09045631b021b039c3c6d96304d94770f10f37` was installed as `1.0.0+35.g5c09045`, build `5c09045631b0-bt-mp3-wifi-phone`. Reviewed UF2 was 1,859,584 bytes, SHA256 `BE37CB0C4D869A2791787D455A2846FB87D1BDDD6A196C2C7CBA37257927FCBF`. Updater SUCCESS; actual image_end `0x100e2e94`, guard OK and v17 slots valid. Five alarms, fifteen birthdays and twenty-one scalar preferences matched pre/post checksum `B7D7009483DABFB174FD7B9434D0B95DCE6F621BC4506CD5F2BA6AC0319F80AB`. Portable, Nest, SSTB 10 C2 and PRO X 2 remained saved and paired. Manual OFF/empty preferred target was retained. HTTP confirmed matching epoch and four named entries with all five actions; HOME/NTP were ready. No speaker changes or sound tests were sent during verification, and COM8 was released.

The user then reported that selection worked but the entire browser page appeared to reload. A fixture reproduced status-failure panel collapse/scroll reset without a new document request; see WEB_RECONNECT.md. User-phone actual navigation versus a collapse remains unmeasured. A layout fix is prepared separately and is not installed by this record.

## Reconnect layout: approved installation and user acceptance, November 14

After explicit approval, commit `e21b1393954ae1c62cd83907795b289ddf6d387b` was installed as `1.0.0+36.ge21b139`, build `e21b1393954a-bt-mp3-wifi-phone`. Reviewed UF2: 1,861,632 bytes, SHA256 `0A94A090AD8B779A7C738F44B5AE7A28FC5E23F96A68F425E1A76C7BE6AD775C`. Updater SUCCESS; actual image_end `0x100e3214`, guard OK and valid v15 settings slots. Five alarms, fifteen birthdays and twenty-one scalar preferences matched checksum `FE5B4CE90AEBDAE7C9F3C019F1FE35AAA76587C2C9C770343E241061103D917C`. Four named saved speakers and Portable target were retained; Portable reconnected, NTP synchronized and the served page included the reconnect fix. COM8 was released; verification sent no speaker/network-mode/sound command. The user then confirmed that changing speakers no longer refreshed the page. This accepts the reported workflow, independently of the fixture distinction between navigation and layout collapse. Network mode stage 1 follows as an uninstalled candidate.

## Browser network modes: installation November 14 and feedback November 15

After explicit approval, commit `a1f576b40b2a2b2a892ebb50b52e810ea63bbba5` was installed as `1.0.0+37.ga1f576b`, build `a1f576b40b2a-bt-mp3-wifi-phone`. Reviewed UF2: 1,880,576 bytes, SHA256 `97F05E1EEAC5C1DF50BE1DB1A4EC54D756BB3925ABD09E1157E61377999D33EA`. Updater SUCCESS; actual image_end `0x100e57f4`, Flash guard OK, valid v15 slots sequence 208/207. Read-only pre/post comparison retained 22 scalar preferences, five alarms, fifteen birthdays, four saved speakers and the Portable preferred target. HOME HTTP and the new network snapshot became ready after join; NTP synchronized and Portable A2DP was ACTIVE. COM8 was released. No mode/sound/settings command was sent during verification. On November 15 the user confirmed successful Direct and home transitions. Explicit cancellation, busy cancellation, four-client/resource coverage and long-run recovery are not established by that feedback.

## Normal LCD audio indicators: installation and feedback November 15

After explicit approval, commit `2c8d5bc1c6f7756c8f2516b8b464bd8782d59e2a` was installed as `1.0.0+38.g2c8d5bc`, build `2c8d5bc1c6f7-bt-mp3-wifi-phone`. Reviewed UF2: 1,881,088 bytes, SHA256 `2FF40FC6AFD580065DE85BF504B88D01412F4B1AFC847B8D58096A5AD333D610`. Updater SUCCESS; actual image_end `0x100e5814`, guard OK, valid v15 slots sequence 212/211. Read-only pre/post comparison retained 22 scalar preferences, five alarms, fifteen birthdays, four saved speakers and the Portable preferred target. HOME HTTP/NTP and Portable A2DP recovered; COM8 was released. The user confirmed clear/correct indication, then requested SPK instead of LOC for the built-in speaker. That label-only refinement is prepared separately and not installed by this record. No separate physical mute/output command was sent during installation verification.

## SPK label: installation and acceptance November 15

After separate approval, commit `42cc4953aae024f310666a7e4206f3edb8332904` was installed as `1.0.0+39.g42cc495`, build `42cc4953aae0-bt-mp3-wifi-phone`. Reviewed UF2: 1,881,088 bytes, SHA256 `21EA7FDB498EEDC88B687A96D7BC34CA051FBB8CA59D733C89EE7171F0C722EF`. Updater SUCCESS; actual image_end `0x100e5814`, guard OK, valid v15 slots sequence 214/213. Read-only comparison retained 22 scalar preferences, five alarms, fifteen birthdays and four saved speakers. Manual Bluetooth OFF/empty target remained OFF. HOME HTTP/NTP recovered and COM8 was released. The user confirmed the SPK indication was clear. Browser permission administration follows as an uninstalled candidate.

## Browser permissions: installation and picker report November 15

After explicit approval, commit `9b20f8b782103c724fd32539ab3771ccb15dcddb` was installed as `1.0.0+40.g9b20f8b`, build `9b20f8b78210-bt-mp3-wifi-phone`. Reviewed UF2: 1,893,888 bytes, SHA256 `72DF0D117487344D9B9CF922C18B2ADDAAE9EC3593485A5365BEB1B437A4353D`. Updater SUCCESS; actual image_end `0x100e71b4`, guard OK and valid v15 slots sequence 214/213. Read-only comparison retained 22 scalar preferences, five alarms, fifteen birthdays and four saved speakers; manual Bluetooth OFF/empty target stayed OFF. HOME HTTP/NTP recovered. The new registry showed slot 1 Home and slot 2 Direct, home trust ON; no permission/sound/settings action was sent, and COM8 was released. The user reported general function but constant flickering while the native permission picker was open. This does not establish all revocation/persistence permutations. A focused-select DOM regression and fix are recorded in WEB_BROWSER_ACCESS.md; that fix is not installed by this record.

## First picker fix: installation and remaining flicker November 15

After approval, commit `9fd19ab06c8539db876ca693124c63ff80c2d0f6` was installed as `1.0.0+41.g9fd19ab`, build `9fd19ab06c85-bt-mp3-wifi-phone`. Reviewed UF2: 1,895,424 bytes, SHA256 `DE3F83C588CDE1FF4C9009AFAD05F0A800B6D508241CF9174EF9875CA61E3B75`. Updater SUCCESS; actual image_end `0x100e7414`, guard OK and valid v15 slots sequence 216/215. Read-only pre/post comparison retained 22 scalar preferences, five alarms, fifteen birthdays, four saved speakers, browser slot 1 Home/slot 2 Direct and home trust ON. Manual Bluetooth OFF remained OFF. HOME HTTP/NTP and the served option-signature/focus guard were verified; COM8 was released. No permission/audio/mode/settings command was sent. The user reported continued roughly once-per-second flicker while selection itself worked. This fix therefore did not pass Android visual acceptance. The broader background-render candidate is described in WEB_BROWSER_ACCESS.md and remains uninstalled by this record.

## Background-render hold: installation and acceptance November 15

After approval, commit `95c7ca50f0d1694de8bb2424e86e13d242dce50a` was installed as `1.0.0+42.g95c7ca5`, build `95c7ca50f0d1-bt-mp3-wifi-phone`. Reviewed UF2: 1,896,448 bytes, SHA256 `C1C7A35F3A5B51FBCF329225A00C119DED576465B86C9821311683C80DAFABC4`. Updater SUCCESS; actual image_end `0x100e76d4`, guard OK and valid v15 slots sequence 216/215. Read-only pre/post comparison retained 22 scalar preferences, five alarms, fifteen birthdays, four saved speakers, both Home/Direct permission entries and home trust ON. Manual Bluetooth OFF remained OFF. HOME HTTP/NTP and the served background hold were verified; COM8 was released. No permission/audio/mode/settings change was sent. The user then confirmed that the picker behaved correctly. Wi-Fi credential test/rollback follows as a separately reviewed, uninstalled candidate.


## OTA foundation - 2026-11-16

See [OTA foundation evidence](OTA_FOUNDATION.md). Separate approvals covered the first table/A migration, deliberately rejected B trial and corrected B trial. A complete private 4 MiB backup was verified before migration. Rejected B refused acceptance/writes and ROM returned to A about 24 seconds after the trial request. Corrected B was accepted and remained active. Serial/HTTP comparisons preserved saved configuration. The user reported normal operation after every stage, including after the requested power-cycle check; subsequent serial inspection confirmed active=B trial=NO accepted=YES writes=YES, guard=OK, Home connectivity and NTP. Installed version: 1.0.0+47.gb7adb18, build b7adb188bc4d-bt-mp3-wifi-phone-ota2-trial.

The browser uploader candidate has not been installed. Home/Direct uploads, interrupted writes, opposite-direction rollback and peak live resources are not covered by these foundation results.


## First Home HTTP firmware update - 2026-11-16

After separate approval, receiver build edc486e394bf-bt-mp3-wifi-phone-ota4-trial was installed into inactive A by USB, explicitly accepted and compared with the previous B. The user confirmed operation after the requested power-cycle test; serial/HTTP then confirmed accepted A and the uploader. A separately approved Home HTTP test transferred 1000588 payload bytes to B in 87.191 seconds, passed complete device-side validation and requested apply over HTTP. Serial confirmed accepted B running edc486e394bf-bt-mp3-wifi-phone-ota5-trial beyond 30 seconds. The display version remains 1.0.0+48.gedc486e for both builds.

The user supplied the physical pairing code for the test client. Comparisons were made after that authorized entry had saved. Alarm/birthday/speaker/Wi-Fi/browser data and other preferences matched. Local volume changed from 15 to 13 after boot, with a new autosave record; startup had loaded 15, and the user explicitly confirmed the subsequent encoder adjustment. Bluetooth volume remained 15. Home HTTP and NTP recovered; the user reported web access restored about ten seconds after boot. COM8 was released.

This exercised production HTTP endpoints from a PC client, not the phone file-picker/progress UI. Direct OTA, interrupted/cancelled/corrupt transfers, browser rollback feedback, concurrency and peak RAM remain pending. See [detailed transport evidence](OTA_WEB_UPDATE.md). No credentials or private backups are published.


After the requested sequence-5 power-cycle and sound/timer checks, the user reported all functions working. Read-only serial/HTTP verification confirmed edc486e394bf-bt-mp3-wifi-phone-ota5-trial, layout=OK active=B trial=NO accepted=YES writes=YES upload=WEB, guard=OK, Home connectivity/NTP and idle OTA sequence 5. COM8 was released. The Home transport and subsequent functional/power-restart gate are accepted; pending cases above remain separate.


## Phone Direct OTA - 2026-11-19

The user downloaded clock-ota6.clockota to the phone SD card, opened the clock at 192.168.4.1 through SpeakingClock Direct Wi-Fi, uploaded the file and performed Install and restart. The user reported success. Serial/HTTP confirmed version 1.0.0+51.gc3440d9, build c3440d9cb6d1-bt-mp3-wifi-phone-ota6-trial, accepted A sequence 6, guard=OK and idle OTA. Home networking and NTP returned. COM8 was released.

Alarm/birthday records, two Wi-Fi profiles and browser entries matched the older November 16 snapshot. Volume values differed from that older snapshot; without an immediate pre-test preferences capture, exact volume preservation is not claimed. The user subsequently confirmed the requested restart, sound and timer checks; failure cases remain pending. See [Direct workflow evidence](OTA_WEB_UPDATE.md).


### Sequence-6 user acceptance and network expectation

On 2026-11-19 the user confirmed the requested sequence-6 checks, explicitly including sound and timer operation, and observed that the clock returned to Home after the Direct update. This matches installed behavior: every restart starts Home, including an OTA restart. The user requested explicit documentation and agreed to a new candidate that restores the originating network mode after a supporting browser OTA while retaining Home for ordinary power-on. The candidate is not installed or device-accepted.


## Network-return bootstrap ota7 - 2026-11-19

The separately approved Home upload/apply installed b1dd2c31fc0d-bt-mp3-wifi-phone-ota7-trial in B as 1.0.0+53.gb1dd2c3. Device validation reached ready in 67.248 seconds. Serial confirmed accepted B beyond 30 seconds; Home attempt 1 and NTP recovered. All immediate pre/post scalar preferences, five alarms, fifteen birthdays, saved speaker rows, both Wi-Fi profiles, browser policy/entries and Flash settings sequences matched. HTTP confirmed idle sequence 7 with mode_restore=true and restart_mode=home, and served the new network hint. COM8 was released. The old sequence-6 sender cannot provide Direct context, so Home was expected. User functional/power-restart acceptance and actual sequence-8 Direct restoration remain pending.


After the requested ota7 power-restart, sound and short-timer checks on 2026-11-19, the user reported all functions working. Read-only serial/HTTP verified b1dd2c31fc0d-bt-mp3-wifi-phone-ota7-trial, accepted B sequence 7, guard=OK and idle Home mode. COM8 was released. The supporting-sender gate is accepted; actual sequence-8 Direct restoration remains pending.


## Sequence-8 phone update and later power cycle - 2026-11-19

The user reported a Direct phone upload/install of ota8, successful operation and a subsequent power cycle. Read-only serial then confirmed accepted A sequence 8, build b1dd2c31fc0d-bt-mp3-wifi-phone-ota8-trial, guard=OK and Home/NTP. This confirms installation and the expected Home startup after power cycling. Immediate Direct restoration before that power cycle was not independently observed and remains open. COM8 was released. The user reported ambiguous waiting/repeated Upload during the browser flow; a feedback/duplicate-action fix is a new uninstalled candidate, not accepted hardware behavior.

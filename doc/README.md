# Documentation index

Documentation for Pi2Clock, written in English ([conventions](DOCUMENTATION.md)). The current generation is **G2** (current release [g2-v1.2.0](releases/g2-v1.2.0.md), 2026-12-19; first release [g2-v1.0.0](releases/g2-v1.0.0.md)). The previous generation G1 keeps its complete documentation in [generations/g1](generations/g1/README.md).

## G2 — current

| Document | Content |
| --- | --- |
| [Project README](../README.md) | What G2 does, hardware in brief, building and flashing |
| [generations/G2.md](generations/G2.md) | Overview, decisions and what changes from G1 |
| [g2/UI_CONCEPT.md](generations/g2/UI_CONCEPT.md) | Keys, encoders, screens, settings menu, timers, alarms, birthdays, quiet mode, light signals, phone page |
| [g2/CONTROLS_REWORK.md](generations/g2/CONTROLS_REWORK.md) | New key and knob meanings, approved 2027-01-02; tasks in [CONTROLS_REWORK_TASKS.md](generations/g2/CONTROLS_REWORK_TASKS.md) |
| [g2/HARDWARE.md](generations/g2/HARDWARE.md) | Modules (Base and Full), pin map, wiring, power, checks before soldering |
| [g2/enclosure/](generations/g2/enclosure/README.md) | Enclosure input: module geometry from hardware spec R02 ([modules.yaml](generations/g2/enclosure/modules.yaml)), concept proposals, open questions |
| [g2/SD_LAYOUT.md](generations/g2/SD_LAYOUT.md) | The `PI2CLOCK/` card: music collections, sounds, voice packs |
| [g2/VOICE.md](generations/g2/VOICE.md) | Speech: events, phrases, recording lists ([recording/](generations/g2/recording/)), voice packs, audio format |
| [g2/FIRMWARE_PLAN.md](generations/g2/FIRMWARE_PLAN.md) | Firmware structure and plan |
| [g2/MICROPHONE.md](generations/g2/MICROPHONE.md) | INMP441: capture test first, later ideas |
| [../firmware/pico2w_g2/README.md](../firmware/pico2w_g2/README.md) | Source layout and USB commands |
| [../CHANGELOG.md](../CHANGELOG.md) | Every G2 version with what was tested on the prototype |

## Common

| Document | Content |
| --- | --- |
| [generations/README.md](generations/README.md) | G0, G1 and G2 side by side; repository layout by generation |
| [FIRMWARE_IDENTITY.md](FIRMWARE_IDENTITY.md) | Generation, version tags, build IDs, OTA targets |
| [DOCUMENTATION.md](DOCUMENTATION.md) | Documentation conventions |
| [releases/](releases/) | Release notes |
| [history/](history/README.md) | G0 → G1 migration, development logs, earlier READMEs |

## Earlier generations

- **G1** (finished, release [g1-v1.1.0](releases/g1-v1.1.0.md)): [README](generations/g1/README.md), [overview](generations/G1.md), [controls and modes](generations/g1/CONTROLS_AND_MODES.md), [phone page](generations/g1/WEB_UI.md), [network and time](generations/g1/NETWORK_TIME.md), [OTA web update](generations/g1/OTA_WEB_UPDATE.md), [feature status](generations/g1/FEATURE_STATUS.md), [SD cards](generations/g1/SD_CARD.md), [pin map](generations/g1/HARDWARE_PICO2W.md), [testing](generations/g1/TESTING.md), [roadmap](generations/g1/ROADMAP.md), [hardware test evidence](generations/g1/HARDWARE_TEST_EVIDENCE.md). Feature notes: [browser](generations/g1/WEB_ANNOUNCEMENTS.md), [Bluetooth](generations/g1/WEB_BLUETOOTH.md), [browser access](generations/g1/WEB_BROWSER_ACCESS.md), [date and time](generations/g1/WEB_CLOCK.md), [network modes](generations/g1/WEB_NETWORK_MODES.md), [player options](generations/g1/WEB_PLAYER_OPTIONS.md), [reconnect](generations/g1/WEB_RECONNECT.md), [scalar settings](generations/g1/WEB_SCALAR_SETTINGS.md), [Wi-Fi setup](generations/g1/WEB_WIFI_SETUP.md), [timer warning](generations/g1/TIMER_PREWARNING.md), [random music](generations/g1/RANDOM_EVENT_MUSIC.md), [Bluetooth music interruption](generations/g1/BT_MUSIC_INTERRUPTION.md), [Bluetooth audio chain](generations/g1/BT_AUDIO_CHAIN.md), [OTA feasibility](generations/g1/OTA_FEASIBILITY.md), [OTA foundation](generations/g1/OTA_FOUNDATION.md), [web control spec](generations/g1/WEB_CONTROL_SPEC.md), [web UI redesign spec](generations/g1/WEB_UI_REDESIGN_SPEC.md).
- **G0** (archived): [overview](generations/G0.md), code in [generations/g0-micropython](../generations/g0-micropython/).

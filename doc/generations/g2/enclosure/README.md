# G2 enclosure: input data and proposals

> **Status (2026-12-27): input collection, no enclosure design yet.** Built from the owner's document `Pi2Clock_G2_hardware_R02.pdf` (revision R02, 2026-12-27, internal, not for manufacturing; not stored in the repository). Module geometry is in [modules.yaml](modules.yaml). Only the text and numbers of the PDF were read; its drawings and photos were not viewed.

## 1. What R02 fixes for the enclosure

- One carrier PCB (2-layer, 1.6 mm). Most modules sit in one plane on it, and the BME280 sits under it. Standoffs are 10 mm (preliminary).
- Mounted separately from the PCB: the OLED, USB-C, battery and speaker. The encoders and both microphones are expected to be separate as well.
- **Replaceable upper part per display** (SSD1322 3.12″ main, SSD1309 2.42″ alternative) on **one common stable base**.
- Five TTP223 keys on the carrier PCB at its front edge: 25 mm pitch, 100 mm between the outer centres. They must sit flush against a 0.8–1.2 mm panel wall (to be tested).
- Nine WS2812: group A has four information LEDs (front panel, place not chosen); group B has five, one above each key, with light chambers and milky diffusers. A 4–5 mm light gap is to be tested.
- Two INMP441 microphones, left and right, 100–130 mm apart, with short acoustic channels and elastic gaskets, away from the speaker.
- Battery: LiPo 103450 (53 × 34 × 10) in its own compartment (proposal 56 × 37 × 12 plus wires). The charger/power-path module (M19) is not chosen yet.
- Layout check 145 × 95; the 130 × 85 target is not proven.

## 2. Differences from [HARDWARE.md](../HARDWARE.md)

R02 is newer than HARDWARE.md (2026-11). The two documents differ here:

| Topic | HARDWARE.md | R02 |
| --- | --- | --- |
| Speaker | 8 Ω, 3 W | 4 Ω, power not confirmed |
| MCP23017 | Full variant only | part of the design (keys on the expander, GP21 = INTA) |
| WS2812 | 4 | 9 (4 information + 5 key LEDs) |
| INMP441 | 1, wired, no function | 2 planned (1 available) |
| DS3231 | part of Base | optional module |
| Display | SSD1322 only | SSD1322 main, SSD1309 alternative |
| Battery | Full variant option | LiPo 103450 compartment planned |
| GP5 alert socket (rear) | yes | not mentioned |

## 3. Proposed enclosure concept

**Two printed main parts plus small inserts (FDM):**

1. **Base (tray):**
   - holds the carrier PCB on 10 mm standoffs with M2.5/M3 heat-set inserts;
   - has a front key deck: the TTP223 sense through a locally thinned top wall (1.0 mm), with the five light chambers and diffusers just behind the keys;
   - has a bottom vent with a separate chamber for the BME280, closed off from the amplifier, regulators and battery;
   - has a battery compartment with a removable cover and no pressure on the cell;
   - has a speaker chamber, sealed, with its own grille;
   - rear wall: USB-C (pocket 20.4 × 7.4, slot 10.1 × 4, two M2), microSD slot with finger travel, alert socket and a service opening for the Pico USB/BOOTSEL.
2. **Display hood (replaceable):**
   - one variant each for the SSD1322 and the SSD1309. The display is screwed to the inside of the hood front (standoffs to the four holes) and is tilted back about 10–15°;
   - the window is cut to the visible area with a chamfer;
   - the hood holds the four information LEDs and the two microphone ports at left and right;
   - it is fixed to the base with 4 screws into inserts, and the display cable plugs into the carrier, so swapping displays needs no soldering.
3. **Small inserts:**
   - key and LED diffusers, printed in natural/white PETG 0.6–0.8 mm or as one strip;
   - the light-chamber walls are printed in black so neighbouring keys do not bleed light;
   - optional rubber feet.

**Encoders:** at both ends of the key row on the front deck. The 145 mm width leaves about 22 mm per side next to the 100 mm key span, and the encoder board is 19 mm wide. Alternative: on the top of the hood. Panel hole Ø7.2, wall ≤ 3 mm so the nut still grips (the thread is 7 mm long).

**Material and print:**
- PETG (the amplifier and battery get warm, and PLA creeps);
- walls 2 mm, 1.0 mm over the keys;
- no supports on the visible front: the window and the key deck are printed face down;
- every module size is a parameter, so measured values can be entered later.

## 4. Measurements and decisions needed before CAD

1. Speaker: diameter, depth, mounting holes, terminals (blocks the speaker chamber and possibly the width).
2. SSD1322: position of the visible window (U, V) on the board and the free space for the mating connector.
3. Form and use: desk or bedside clock, display tilt, maximum size.
4. Encoder position (key deck ends or hood top); knob diameter and height.
5. Place of the four information LEDs.
6. Microphones: front panel or side walls.
7. Battery in the first enclosure version, or only a reserved space until M19 is chosen.
8. Carrier PCB for the first enclosure: a real PCB or a prototype perfboard (determines the standoff pattern).
9. Printer model, nozzle, filament.
10. Is the rear GP5 alert socket still needed?

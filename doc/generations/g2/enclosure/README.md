# G2 enclosure: input data and proposals

> **Status (2026-12-28): input collection, no enclosure design yet.** Built from the owner's documents `Pi2Clock_G2_hardware_R02.pdf` (2026-12-27) and `Pi2Clock_G2_addendum_R03.pdf` (2026-12-28: encoder knobs, speaker, surface exciter; R03 takes priority over open R02 entries). Both are internal, not for manufacturing, and not stored in the repository. Module geometry is in [modules.yaml](modules.yaml). Only the text and numbers of the PDFs were read; their drawings and photos were not viewed.

## 1. What R02 fixes for the enclosure

- One carrier PCB (2-layer, 1.6 mm). Most modules sit in one plane on it, and the BME280 sits under it. Standoffs are 10 mm (preliminary).
- Mounted separately from the PCB: the OLED, USB-C, battery and speaker. The encoders and both microphones are expected to be separate as well.
- **Replaceable upper part per display** (SSD1322 3.12″ main, SSD1309 2.42″ alternative) on **one common stable base**.
- Five TTP223 keys on the carrier PCB at its front edge: 25 mm pitch, 100 mm between the outer centres. They must sit flush against a 0.8–1.2 mm panel wall (to be tested).
- Nine WS2812: group A has four information LEDs (front panel, place not chosen); group B has five, one above each key, with light chambers and milky diffusers. A 4–5 mm light gap is to be tested.
- Two INMP441 microphones, left and right, 100–130 mm apart, with short acoustic channels and elastic gaskets, away from the speaker.
- Battery: LiPo 103450 (53 × 34 × 10) in its own compartment (proposal 56 × 37 × 12 plus wires). The charger/power-path module (M19) is not chosen yet.
- Layout check 145 × 95; the 130 × 85 target is not proven.

**Added in R03 (candidates, not in stock, sizes from seller listings, not measured):**

- **Encoder knobs M07-K / M08-K:** Ø30 × 17, 6 mm splined bore. The proposed panel pocket is Ø32 with the knob recessed 3–5 mm. **Risk:** the encoder shaft is a 6 mm D-flat, so a splined knob may not fit. Check insertion depth, grip, the 0.4 mm push travel and that nothing rubs.
- **Speaker M14-A (VISATON, exact model not confirmed):**
  - frame 66.5 × 66.5, depth 31, magnet Ø60;
  - 4 slots 4.5 × 6 on a 53 mm square (Ø75 bolt circle);
  - 4 Ω preferred, still to be checked; power, frequency response and sensitivity are unknown;
  - mounted independently from the carrier PCB, with a gasket, room for the terminals, free cone travel and isolation from the microphones.
- **Surface exciter M14-B (experiment, future):**
  - Ø40.5 body, Ø34 × 2 contact pad, height 24;
  - seller rating: 15 W, 4 or 8 Ω;
  - meant for experiments with vibrating an enclosure panel or the table, vibration notifications for hard-of-hearing users and effects. It is not a replacement for the speaker;
  - not part of the required mounting volume or power budget;
  - needs its own amplifier or switching: never two 4 Ω drivers in parallel on the MAX98357A.
  
  The existing plan already has a separate path for deaf users: the GP5 alert socket for a 5 V bed shaker ([HARDWARE.md 4.10](../HARDWARE.md#410-external-alert-output-on-gp5)).
- The PCB does not need to grow for the new parts.

## 2. Differences from [HARDWARE.md](../HARDWARE.md)

R02 is newer than HARDWARE.md (2026-11). The two documents differ here:

| Topic | HARDWARE.md | R02 |
| --- | --- | --- |
| Speaker | 8 Ω, 3 W | 4 Ω, power not confirmed; R03 candidate VISATON 66.5 × 66.5 × 31 |
| Vibration | bed shaker on the GP5 socket | additionally a surface exciter M14-B as a future experiment |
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

**Encoders (revised after R03):** the Ø30 knobs do not fit at the ends of the key row in a 145 mm width, which leaves only about 22 mm per side. Options:

- (a) on top of the hood, left and right, knobs recessed in Ø32 pockets;
- (b) on the side walls of the base, with horizontal shafts;
- (c) widen the front to about 190 mm so the knobs flank the keys.

Panel hole Ø7.2, wall ≤ 3 mm so the nut still grips (the thread is 7 mm long).

**Speaker (after R03):** the 66.5 mm square frame does not fit beside the 100.5 mm OLED in a 145 mm front (100.5 + 66.5 = 167). Options:

- (a) firing upward through a top grille behind the display, in the hood or at the back of the base;
- (b) firing downward into a gap under the base, raised on feet;
- (c) firing forward below the key deck, which needs a base at least about 72 mm tall.

The chamber needs ≥ 31 mm depth plus terminals and a gasket, and the microphones stay at the far ends from it.

**Surface exciter:** no space reserved. Optionally, a flat inner panel area at least Ø45 could be left free for a later experiment.

**Material and print:**
- PETG (the amplifier and battery get warm, and PLA creeps);
- walls 2 mm, 1.0 mm over the keys;
- no supports on the visible front: the window and the key deck are printed face down;
- every module size is a parameter, so measured values can be entered later.

## 4. Measurements and decisions needed before CAD

1. Speaker: candidate sizes known from R03; confirm on the real part (model, impedance, terminals) and choose the firing direction (section 3).
2. Knobs: whether the splined Ø30 knob fits the D-flat shaft; choose the encoder position (section 3).
3. SSD1322: position of the visible window (U, V) on the board and the free space for the mating connector.
4. Form and use: desk or bedside clock, display tilt, maximum size.
5. Place of the four information LEDs.
6. Microphones: front panel or side walls.
7. Battery in the first enclosure version, or only a reserved space until M19 is chosen.
8. Carrier PCB for the first enclosure: a real PCB or a prototype perfboard (determines the standoff pattern).
9. Printer model, nozzle, filament.
10. Is the rear GP5 alert socket still needed, and should an area be kept free for the surface exciter?

# Teensy 4.1 — `teensy_chaos`: Secret

**Secret**, the chaotic-attractor oscillator, on the Teensy Chaos hardware: Teensy 4.1,
Teensy Audio Shield (SGTL5000), a 128×64 SSD1306 OLED on SPI, four CV inputs through an
ADS1115 and two CV outputs from an MCP4822. 10 HP.

The DSP is the same as Secret's on the Hermetic Modular Alchemy Lab
([`eurorack_daisy_patch_init/daisy_chaos`](https://github.com/Eight4aWish/eurorack_daisy_patch_init/tree/main/daisy_chaos)):
twenty-four RK4 models in a `chaos_core::Voice`, played by pitch in Hz, so V/OCT plays notes and
TAME runs from free chaos to a locked tone. [`libs/chaos_core/`](../libs/chaos_core/) is a
copy of that library; its README says which commit and how to update it. What Secret is
and how TAME works is in
[`docs/SECRET.md`](https://github.com/Eight4aWish/eurorack_daisy_patch_init/blob/main/docs/SECRET.md).

It replaced the **Chaos** firmware on 2026-11-11. Chaos had six of these models, played
by a simulated-time rate rather than a note, and its source and this file's old contents
are at tag `teensy-chaos-final`.

## Panel

From the top the pots read **TUNE, CHAOS, CHAR, TAME**, the Alchemy Lab's order, and the
jacks read **CHAOS, TAME, V/OCT, GATE**: the Alchemy Lab's four inputs (David, 2026-12-10).
Until then the top two pots were the other way round, as Chaos had them, and the second
jack down was a second pitch input (TUNE CV), which is gone. V/OCT, GATE and CHAOS CV are
on the jacks they always were. **Flashed to the module on 2026-12-10** (built at `ed0c70d`; the port came back
after the upload); not yet played with the new layout, and the module still wears the
Chaos panel. The table runs bottom to top. Its first and third columns are the names in the
wiring and the code, which are also what the panel printed for Chaos reads (GATE, V/OCT, ASGN
and CHAOS on the jacks; DEPTH, CHAR, RATE and CHAOS on the pots: David's clips of
2026-11-12). A panel lettered for Secret is in build123d (`panels/teensy_secret.py`), with
STLs to print in its `exports/panels/`:

| Jack | Job | Pot | Job |
| --- | --- | --- | --- |
| RST | GATE | DEPTH | TAME, none (0) to full (1) |
| CLK | V/OCT | CHAR | the secondary parameter |
| ASGN | TAME CV, ±5 V sweeps the knob from its centre to either end | RATE | CHAOS, the bifurcation parameter |
| MOD | CHAOS CV, ±5 V sweeps the knob from its centre to either end | CHAOS | TUNE, a fine tune: two semitones either side of C3 at its centre, unquantised |

**TUNE is a fine tune, flashed to the module on 2026-12-13** (built at `af6b0f9`; the port
came back after the upload; not yet played here, and played on the Alchemy Lab the same
day: "that works"). Two semitones either
side of the pot's centre, even in cents and unquantised: a count of the pot is 0.4 cents.
The centre is C3 (130.81 Hz) with 0 V on V/OCT, and V/OCT sets the note and the octave.
While the pot is being turned the bottom row of the screen reads the trim in cents
(`TUNE +23c`) where TAME is, and goes back to TAME a second and a half after it stops.
David, after playing the three-octave knob described next: "the tuning is quantised but
usually off pitch by 20-40 cents", by an amount that "depends on the model", and "the
tuning knob needs to be fine tuning up and down say one whole note. If I want to move up
or down further than that I would mess with the thing which is creating the 1v/oct pitch
information." The record is `eurorack_daisy_patch_init`'s `docs/SECRET.md`, "Tuning by
the knob".

**Also from that play (David, 2026-12-13), open:** "the teensy version banks are actually
a pain to navigate to and having the selection between gated and drone type behaviour is
fiddly too", and "I perceive some noise issues associated with using the envelope on the
teensy version that I don't see on the alchemy lab version". Nothing is changed for
either yet. On the noise, what is measured: this board's output sits at −85.5 dB(A) with
the screen off and about 11 dB worse with it on, a 5.7 kHz line (below, "Screen"), and
the envelope is a digital VCA ahead of the codec, so between gated notes that floor is
all there is to hear. Whether that is what he hears is not yet known.

**The three-octave TUNE of 2026-12-12, superseded: flashed to the module that day** (built at `f5bee8f`; the port came back after
the upload): three octaves where it ran five (27.5–880 Hz). While the knob turns the
pitch follows it; a quarter of a second after it stops, the pitch glides onto the nearest
semitone and stays there. V/OCT adds to it unquantised and reaches the octaves above and
below. David's decision, after finding the five-octave knob hard to tune by: a count of this
10-bit pot was 6 cents. The law is `chaos_core/TuneKnob.h`, the Alchemy Lab's too; the
measurement of which models hold a note is in `eurorack_daisy_patch_init`'s `docs/SECRET.md`
("Tuning by the knob").

- **BTN, short press**: the next of the six models in the bank that is playing. Each bank
  keeps its place.
- **BTN, long press**: the main menu, which appears while the button is still held. **CHAOS
  moves the highlight** through the four banks and SETTINGS; a short press opens the one
  highlighted, and a long press goes back with nothing changed. The menu opens on the bank
  that is playing, and CHAOS does not move the highlight until it has been turned.
- **A bank** opens straight onto the play screen, at the model it was left on. The banks
  are the four families of Secret's twenty-four models (`kFamily` in `chaos_core`):

  | Bank | Models |
  | --- | --- |
  | **A LOOPS** | Rossler, Coupled Rossler, Sprott K, Colpitts, Van der Pol, Moore-Spiegel |
  | **B DRIVEN** | Duffing, Ueda, Pendulum, Brusselator, Aizawa, Thomas |
  | **C BUTTERFLIES** | Lorenz, Lorenz-Lu-Chen, Shimizu-Morioka, Rikitake, Chua, Arneodo |
  | **D WILD** | Genesio-Tesi, Sprott P, Sprott G, Sprott H, Dadras, Hindmarsh-Rose |

  A and B are the twelve on the Alchemy Lab's B1, C and D the twelve on its B2.
- **SETTINGS** holds the envelope. There CHAOS chooses **Drone** (below 45% of its travel)
  or **Gated** (above 55%), once it has been moved; CHAR sets attack + decay and TAME's pot
  sustain + release. Any press goes back to the play screen.
- TUNE stays TUNE on every page, and the sound carries on. After a page change the other
  three pots wait to be turned past their stored value before they take over (pickup).

The menu, the banks and the second twelve models were written on 2026-12-09, David's
design, and flashed to his module the same day after the bench below. Played by David on 2026-12-10:
"teensy menu works fine". (The
firmware of 2026-11-11 had twelve models: short press for the next, long press for the
envelope page.)
- **X, Y**: the attractor's raw state as CV, ±5 V. **Audio L and R** carry X and Y,
  through the soft limiter, at the eurorack ±5 V level (line out 13).
- **Audio in**: not used yet.

In **Drone** (the default) the VCA is open and GATE is ignored. In **Gated** a rising edge
on GATE starts a note: each channel's attack waits for its next zero crossing, and the
attractor is re-seeded only from silence, so a gate during a release retriggers without a
jump. Gate thresholds: on at about +1.0 V, off at about +0.7 V.

The four CV inputs are the Alchemy Lab's four: V/OCT, GATE, CHAOS CV and TAME CV (its J3 to
J6). TAME CV is on ASGN, which until 2026-12-10 was a second V/OCT input summed with CLK.

## Screen

- Top half: the phase-space plot (X against Y), the bank and the place in it top left
  (`B3` is DRIVEN's third), and the peak
  audio-update load since the last model change top right. `!` before the load figure
  means the governor (below) is holding the pitch down.
- Below it, the model name (`GATE` at the right when Gated), CHAOS and CHAR in the model's
  own units, the pitch playing, and TAME. The pitch is the one actually playing, so it
  reads lower than the note asked for when a model's step cap holds it.
- The settings page shows the envelope's mode, attack, decay, sustain and release.
- The menu takes the whole screen: five rows, the highlighted one inverted, each bank
  with the number of the model it is on, and `*` by the bank that is playing.
- After 20 s with no knob or button moved, the screen goes fully off, display and charge
  pump, and the first touch wakes it. The noise test
  (`eurorack_electronics/docs/noise_test.md`) measured the panel, when powered, at about
  +11 dB on the output noise, a 5.7 kHz line at −76 dB; screen off, the output is at
  −85.5 dB(A).

## Step caps and the governor

Pitch above what a model's safe step reaches is bought with more RK4 steps per sample,
up to a per-model cap (`maxStepsPerSecond`), measured on the Alchemy Lab at 480 MHz. The
bench build runs each model at its cap before audio starts and prints the load over USB
serial:

```sh
pio run -e teensy_chaos_bench -t upload   # in the foreground; reflash teensy_chaos after
```

On 2026-11-11, at 600 MHz, 44.1 kHz and 128-sample blocks:

| Model | Steps/sample at the cap | Cycles/step | Load, TAME 0 | Load, TAME 1 |
| --- | ---: | ---: | ---: | ---: |
| Rossler | 18.4 | 241 | 33% | 49% |
| Van der Pol | 19.0 | 181 | 25% | 43% |
| Lorenz | 25.9 | 251 | 48% | 48% |
| Chua | 22.2 | 279 | 46% | 46% |
| Duffing | 9.3 | 590 | 40% | 49% |
| Coupled Rossler | 12.0 | 429 | 38% | 49% |
| Pendulum | 4.1 | 1404 | 42% | 50% |
| Lorenz-Lu-Chen | 17.0 | 399 | 50% | 50% |
| Moore-Spiegel | 12.2 | 427 | 38% | 50% |
| Brusselator | 6.1 | 912 | 41% | 47% |
| Colpitts | 5.9 | 970 | 42% | 48% |
| Hindmarsh-Rose | 11.6 | 472 | 40% | 51% |

Cycles per step are within a few percent of the Alchemy Lab's, and the Teensy has 25% more
cycles, so every model at the shared cap takes at most about half a block. (Lorenz, Chua
and Lorenz-Lu-Chen have no TAME gain, so TAME costs them nothing.)

**Since 2026-12-09 the Teensy spends about 80% of a block**, at David's direction: use the
headroom. `setup()` multiplies every cap by 0.80 / 0.51 (`CAP_SCALE`, through
`chaos_core`'s `scaleStepCaps()`), so every model's top note is about eight semitones
above what the table's caps gave, and about four above the Alchemy Lab's, which went from
65% to 80% the same day. The table above is at the shared caps, before the scale, and has
only the first twelve models.

**Measured at the new share on 2026-12-09**, all twenty-four at their scaled caps (the bench
build also prints the cap that would land each model exactly on the share):

| Model | Steps/sample at the cap | Cycles/step | Load, TAME 0 | Load, TAME 1 | Worst block |
| --- | ---: | ---: | ---: | ---: | ---: |
| Rossler | 28.8 | 230 | 49% | 75% | 75% |
| Van der Pol | 29.9 | 171 | 38% | 65% | 65% |
| Lorenz | 40.5 | 243 | 72% | 72% | 72% |
| Chua | 34.9 | 270 | 69% | 69% | 72% |
| Duffing | 14.6 | 567 | 61% | 74% | 74% |
| Coupled Rossler | 18.9 | 410 | 57% | 75% | 75% |
| Pendulum | 6.4 | 1368 | 64% | 81% | 82% |
| Lorenz-Lu-Chen | 26.7 | 389 | 76% | 76% | 76% |
| Moore-Spiegel | 19.2 | 413 | 58% | 76% | 76% |
| Brusselator | 9.6 | 889 | 63% | 73% | 73% |
| Colpitts | 9.2 | 939 | 64% | 73% | 73% |
| Hindmarsh-Rose | 18.1 | 458 | 61% | 78% | 78% |
| Rikitake | 26.0 | 371 | 71% | 71% | 71% |
| Shimizu-Morioka | 27.4 | 364 | 73% | 73% | 74% |
| Genesio-Tesi | 19.6 | 402 | 58% | 76% | 76% |
| Arneodo | 26.0 | 381 | 73% | 73% | 73% |
| Ueda | 10.3 | 872 | 66% | 76% | 76% |
| Sprott K | 20.6 | 388 | 59% | 78% | 78% |
| Sprott G | 21.3 | 366 | 57% | 77% | 77% |
| Thomas | 5.0 | 1885 | 69% | 69% | 69% |
| Dadras | 18.9 | 429 | 59% | 77% | 77% |
| Aizawa | 17.8 | 463 | 60% | 77% | 77% |
| Sprott P | 21.3 | 367 | 58% | 77% | 77% |
| Sprott H | 27.4 | 360 | 72% | 72% | 72% |

The worst block of any model is 65% (Van der Pol) to 82% (the pendulum) of its time, so the
scale stays as it is.

The governor stays as a backstop. The audio update runs in an interrupt that preempts the
control loop, so a block that overran would starve the loop for good: dead panel, stuck
CV. The update times itself, and above 92% of a block it runs fewer steps (the pitch goes
flat), giving them back only under 70%: at a cap that means once the pitch has come down,
because letting go sooner would catch again at once and the pitch would wobble. (75% and
50% until 2026-12-09.)

## Build and upload

```sh
pio run -e teensy_chaos
pio run -e teensy_chaos -t upload   # in the foreground
```

The env uses the Teensy Loader app (`teensy-gui`) and PlatformIO's arm64 GCC
(`scripts/arm64_toolchain.py`), since the Teensy platform's own loader and compiler are
x86_64 only.

## Calibration

In `src/teensy_chaos/main.cpp`, measured 2026-04-07. The CV front end inverts, so a higher
voltage reads as a lower ADS1115 code.

| Input | 0 V code | Codes per volt |
| --- | ---: | ---: |
| MOD | 13236 | 2414 |
| ASGN | 13240 | 2424 |
| CLK | 13241 | 2421 |

GATE (RST) goes high below code 10820 and low above 11600. The MCP4822 outputs follow
`Vout = code × 0.002431 − 4.972`.

## Hardware notes

- Pin assignments are in [`include/teensy_chaos/pins.h`](../include/teensy_chaos/pins.h).
- Pin 10 is the OLED's chip select and the Audio Shield's SD card's too; the SD card is held
  off in `setup()`.
- The ADS1115 is on Wire1 (SDA 17, SCL 16); the codec on Wire (SDA 18, SCL 19). A failed
  I²C read holds the last good value, so one bus hiccup is not a 5 V spike on every input.

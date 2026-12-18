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
after the upload) and played since. The module wears a panel lettered for Secret (David,
2026-12-18). The table runs bottom to top. Its first and third columns are the names in the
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
came back after the upload). David, that day, of both modules: "the tuning work really
well". Two semitones either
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

**Also from that play (David, 2026-12-13):** the menu, which is gone (below), and, still
open, "I perceive some noise issues associated with using the envelope on the teensy
version that I don't see on the alchemy lab version". Nothing is changed for the noise
yet. What is measured: this board's output sits at −85.5 dB(A) with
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

**One button, three lengths of press** (David, 2026-12-13; flashed that day and played,
see "Played, and the review" below). Each acts when the button is
let go, so a longer hold never does the shorter one's job on the way, and from half a second
the screen says what letting go will do (`LET GO FOR` and `WILD`, `PITCHED`, `ENVELOPE` or
`PLAY`).

| Press | On the play screen | On the envelope page |
| --- | --- | --- |
| Tap | the next of the twelve models in the list that is playing | Drone or Gated |
| Hold, half a second | the other list, at the model it was left on | back to the play screen |
| Longer hold, a second and a half | the envelope page | back to the play screen |

- **The two lists are the Alchemy Lab's two buttons**, in its order (`kPanel` in
  `chaos_core`):

  | List | Models |
  | --- | --- |
  | **PITCHED** | Rossler, Van der Pol, Sprott K, Ueda, Duffing, Coupled Rossler, Pendulum, Aizawa, Moore-Spiegel, Brusselator, Colpitts, Thomas |
  | **WILD** | Genesio-Tesi, Sprott P, Lorenz, Chua, Sprott G, Shimizu-Morioka, Rikitake, Lorenz-Lu-Chen, Arneodo, Dadras, Sprott H, Hindmarsh-Rose |

- **The envelope page**: a tap switches between **Drone** and **Gated**, and the page's
  top line says so (`DRONE  TAP FOR GATED`); CHAR sets attack + decay and TAME's pot
  sustain + release.
- **A press while the screen is dark only wakes it**, whatever its length: no model, list
  or page changes (David, 2026-12-13: "I need to be able to press the button to get the
  screen back on without advancing to the next model"). Turning a knob wakes it too.
- TUNE and CHAOS are themselves on both pages, and the sound carries on. After a page
  change CHAR and TAME's pot wait to be turned past their stored value before they take
  over (pickup). While one waits, an arrow after its value shows which way to turn it
  (`>` clockwise, `<` back).

Why: the main menu of 2026-12-09 (long press, CHAOS moving a highlight through four banks
of six and SETTINGS, David's design, "works fine" on 2026-12-10) did not survive playing.
David, 2026-12-13: "the teensy version banks are actually a pain to navigate to and having
the selection between gated and drone type behaviour is fiddly too"; then "I would like to
scrap the patch menu. I want the same two banks of twelve that we have on the alchemy lab.
I want a long press to toggle into and out of the mode which allows me to select the
gate/drone and set the AD and SR", with tap, hold and longer hold his proposal for the
three jobs. Double taps were ruled out (stepping fast through twelve models is rapid
tapping), as were waiting for a gate (no way back to a drone) and the button as a shift
with a knob (two hands, and it fights timed holds). The two hold times are first guesses
(`BTN_HOLD_MS`, `BTN_LONG_MS`). The menu firmware is `aa7b2da` and before.

**Played, and the review (2026-12-13).** David, after playing `f9ccf62`: "in envelope mode
the pot labelled chaos is still changing the chaos setting when I thought it was the pot
which selects between envelope and drone. I tried for a long time to switch from drone to
gate. And then I did something and it did switch. Sometimes the menu button seems to get
ignored for a while and then it starts working again", and asked for a review of the code.
What it found, and what changed (`70ff7d9`, flashed 2026-12-13 at 22:03; its serial report came back, so it is running):

| Found | What it did | Change |
| --- | --- | --- |
| The envelope page never said how to switch | The old settings page chose Drone or Gated with the CHAOS pot; the new one takes a tap, and nothing on the screen said so. CHAOS staying CHAOS there is as designed | The page's top line reads `DRONE  TAP FOR GATED` or `GATED  TAP FOR DRONE` |
| The button was read once per pass of `loop()` | A pass waits on four conversions from the CV converter: about 6 ms when the I2C bus answers, up to 50 ms for each transfer that fails, four channels a pass. A tap that starts and ends inside a slow pass is never seen. **Whether passes do run slow on this module is not measured** | A timer reads the pin every millisecond, above the audio's priority, and queues each release with its length (`include/teensy_chaos/button.h`). `loop()` may act late; it cannot miss a press |
| A failed transfer was retried on every channel | Up to four timeouts in one pass, a fifth of a second with the panel, the screen, CV and GATE all stopped | The pass ends at the first failure and the next one starts at the following channel |
| Nothing recorded a failure | No way to tell a stalled loop from a missed press | The screen shows `I2C` and a count, top centre, once there has been one; an open serial monitor gets a line a second: the slowest pass, the failures, the presses seen, the page |
| Contact bounce on a dark screen | Read at the wrong moment, a bouncing press counted as two: the first woke the screen, the second stepped the model | A level must hold 5 ms to count, and the dark-screen rule goes by the press's number |
| A pot waiting for pickup looked dead | After a page change CHAR and TAME's pot do nothing until turned past their stored value, with no sign of it | The arrow |

The button code has a host test, `tools/teensy_chaos/button_test.cpp` (the command is in
its header): taps, slow taps, both holds, bounce, the dark screen, and a `loop()` that
comes round every 1, 7, 30 and 250 ms or stalls for 300 ms. All pass. The old
once-a-pass reading, put through the same presses, loses a 60 ms tap at a 250 ms pass
and inside the 300 ms stall, and at a 1 ms pass lets a bouncing press on a dark screen
through as a tap.

At rest after the flash (nothing patched in, P1, Drone, 13 seconds of reports): the slowest
pass of `loop()` in each second was 7.4 to 7.8 ms and no transfer failed. A loop that steady
would not have lost a tap under the old reading either, so the stall is still a suspicion
and not a finding; it needs the report from the module while it is being played.

Left as they are, and worth knowing: a press of half a second or more is a hold, so on
the envelope page a slow press leaves the page where a tap would have switched (the
screen says `LET GO FOR PLAY` first); GATE is read with the other CV inputs, once a
pass, so a trigger shorter than a pass (about 7 ms) can be missed and a note's start
moves by up to a pass; and nothing is stored, so every power-on is P1, Drone and the
default envelope.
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

- Top half: the phase-space plot (X against Y), the list and the place in it top left
  (`P3` is PITCHED's third, `W12` WILD's last), and the peak
  audio-update load since the last model change top right. `!` before the load figure
  means the governor (below) is holding the pitch down.
- Below it, the model name (`GATE` at the right when Gated), CHAOS and CHAR in the model's
  own units, the pitch playing, and TAME (`TAME --` on the eight models it has no hold on: P12, W3, W4, W6 to W9 and
  W11; flashed 2026-12-17, built at `d31dcb2`). Played by David on 2026-12-18 with the
  reviewed button firmware of 2026-12-13: "the teensy secret seems fine".
  The pitch is the one actually playing, so it reads lower than the note asked for when a
  model's step cap holds it.
- The envelope page shows the envelope's mode, attack, decay, sustain and release.
- While the button is held past half a second, the rows under the plot read `LET GO FOR`
  and, large, what letting go will do.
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

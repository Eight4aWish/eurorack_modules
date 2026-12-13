# chaos_core (copy)

The chaotic-attractor DSP behind **Secret**: twenty-four RK4 models, `Voice` (pitch in
Hz, TAME, the gated envelope, DC blocking, the limiter) and the registry, with its panel
orders: two lists of twelve, one to a button on the Alchemy Lab and the two lists here since 2026-12-13, and four families of six (this firmware's banks until then). Its
only dependency is `<math.h>`.

This is a copy. The library is developed in
[`eurorack_daisy_patch_init/common/chaos_core`](https://github.com/Eight4aWish/eurorack_daisy_patch_init/tree/main/common/chaos_core),
with Secret on the Alchemy Lab, and its README there is the documentation: the models,
the step caps, TAME, the divergence guard and the host tools that measure them.

Copied on 2026-12-09 from that repo's commit `10c7df8` (*Secret: 80% of a block at the
step cap, and the four families in the registry*), and first on 2026-11-11 from `f1e8ca8`;
`TuneKnob.h` (the TUNE pot's law) came on 2026-12-12 from `84a5074` and again on
2026-12-13, as the fine tune; the other files are unchanged since `10c7df8`,
for Secret on the Teensy Chaos hardware
([`src/teensy_chaos/`](../../src/teensy_chaos/main.cpp)). Only what the firmware
compiles came across: `include/chaos_core/` without `Candidates.h` and its tables, and
`src/Registry.cpp`. The host tools stay in the canonical copy.

To bring it up to date, copy the same files again and change the commit above:

```sh
SRC=../eurorack_daisy_patch_init/common/chaos_core
for f in Attractors.h Bank2.h SecondTwelve.h ChaosBase.h OdeModel.h PitchTables.h PitchTablesBank2.h \
         PitchTablesSecondTwelve.h Registry.h TuneKnob.h Voice.h; do
  cp "$SRC/include/chaos_core/$f" libs/chaos_core/include/chaos_core/
done
cp "$SRC/src/Registry.cpp" libs/chaos_core/src/
```

The step caps (`maxStepsPerSecond`) were measured on the Alchemy Lab at 480 MHz, each for
about 65% of its block, and a cap is per chip. The Teensy's bench build
(`pio run -e teensy_chaos_bench`) ran the first twelve models at those caps on 2026-11-11:
43–51% of a 128-sample block at TAME 1, the worst case, with cycles per step within a few
percent of the Alchemy Lab's. Since 2026-12-09 the firmware scales every cap at start-up
(`CAP_SCALE` in `src/teensy_chaos/main.cpp`, through `scaleStepCaps()`) to spend about 80%
of a block here. The scale lives in the firmware, not in this copy; run the bench again
after any copy that changes the caps.

# Statistical tests

This folder repeats the tests behind [Engine quality](../../docs/engine-quality.md). It feeds the output of every engine in the library to three test suites: PractRand, SmokeRand and TestU01. It also runs generators that are known to be bad, because a test setup that can't catch those proves nothing.

You need Python 3.9 or later, CMake 3.21 or later, Git, and a C++17 compiler. There is nothing to configure. The first run downloads the three suites into `build/`, which Git ignores.

## Quick mode

```
python tests/statistical/run.py quick
```

This takes a minute or two, plus the first build. It runs every kind of test in miniature:

- **PractRand** to 2<sup>28</sup> bytes, on one long sequence, on first draws, and on 256 generators taking turns.
- **SmokeRand**'s `express` battery.
- **TestU01**'s SmallCrush.

All engines should pass, and the known-bad generators should fail. The script says `ok` when a test ended as expected, and `UNEXPECTED` when it didn't. Quick mode finds broken engines, broken seeding and a broken setup. It says little about quality, since even the bad `SmallFast8` passes several of these tests.

## Full mode

```
python tests/statistical/run.py full
```

This takes about three days on a computer with 16 threads, and SmokeRand's `full` battery needs several GB of memory. You can stop it with Ctrl+C at any time. Run the same command to continue. Tests that finished are kept, and those that were running start over. If an engine's output has changed since the last time, its tests run again.

| Tests | What they do | Section in the article |
|---|---|---|
| `seeds-first`, `seeds-turns` | PractRand to 2<sup>36</sup> bytes on neighboring seeds, and on neighboring streams for `PCG32` | Neighboring seeds |
| `practrand` | PractRand to 2<sup>40</sup> or 2<sup>42</sup> bytes on one long sequence, and to 2<sup>43</sup> for `Mwc8` | PractRand |
| `smokerand-*` | The batteries `express`, `brief`, `default` and `full` | SmokeRand |
| `bigcrush` | TestU01's BigCrush. Odd results run again with two new seeds | BigCrush |
| `rrc-mixer-*` | Seed mixers alone, on 256 input patterns to 2<sup>32</sup> bytes each | The seed mixer |
| `rrc-pattern-*` | The first draw of each engine, on seeds from the same 256 patterns | Neighboring seeds |

You can also run a part of it:

```
python tests/statistical/run.py full --only=bigcrush/Mwc8
python tests/statistical/run.py full --list
python tests/statistical/run.py full --status
```

Three kinds of failure are expected, besides those of the known-bad generators: `SmallFast16` fails PractRand at 2<sup>35</sup> bytes, `Mwc8` with seed 1 fails at 2<sup>43</sup>, and the mixers from MurmurHash3, SplitMix64 and its variant 13 fail the RRC patterns. The script counts these as `ok`. `measured` means that there is no single expected result: `Xoshiro256SS` fails 21 of its 256 patterns.

## Results

The results end up in `build/results/`, with one log per test and a `summary.md`. The first line of each log shows the exact command, so you can also run a test by hand.

My own logs are in [`logs/`](logs/summary.md). Those for `Mwc8`, `Mx3`, `PCG32` and `Sirius64` come from the scripts here. The others were made with earlier scripts, and I have checked that the feeder here gives the same bytes for those engines. I trimmed the SmokeRand and BigCrush logs to their reports, because the rest described my computer. `logs/` leaves out the 256 logs per mixer, but the summary has their results. The library's own mixer passed all 256 patterns to 2<sup>32</sup> bytes, and MurmurHash3's mixer failed all 256 at 2<sup>14</sup> to 2<sup>19</sup> bytes.

The article also mentions versions of `Mwc8` with 4 and 5 bytes of state. Those were experiments that never became part of the library, so you can't repeat them here.

## Versions, seeds and settings

| Suite | Version | Fixed by |
|---|---|---|
| [PractRand](https://pracrand.sourceforge.net/) | 0.96 | SHA-256 `e4caf7fda98b2c597bbda3b576753cf5a0f6047aab837c82be370ab798a672e1` |
| [SmokeRand](https://github.com/alvoskov/SmokeRand) | 0.53 | commit `25397ac7e070104b39f070e8fcc3122d88d0b8f1` |
| [TestU01](https://github.com/umontreal-simul/TestU01-2009) | 1.2.3 | commit `57e98bf33880daedc930739c81e39b89a8d24dba` |
| [TestU01-threads](https://github.com/alvoskov/TestU01-threads) | | commit `ede40f6516c121af30c193613ae2dbc606c82f28` |

- **PractRand** uses seeds 1 and 2, and only seed 1 for `Mx3`. `SmallFast16` gets 10 seeds and `SmallFast8` 20, all listed in `run.py`. The settings are the standard ones, except that the RRC tests use `-tf 2`, as Pelle Evensen did.
- **SmokeRand** uses a fixed seed per battery, such as `full-1`. My earlier runs used random seeds, so your exact numbers will differ from the logs that say so.
- **BigCrush** uses the seed `BigCrush-1`, and 2 and 3 for the reruns. It always runs on 6 threads, because the number of threads decides which test gets which part of the output.
- **Narrow engines:** SmokeRand and TestU01 read at least 32 bits at a time, so the draws of 8-bit and 16-bit engines are packed together, first draw lowest. TestU01 reads 64-bit engines as two halves.
- **Mixers** are Evensen's [RRC test](https://mostlymangling.blogspot.com/2019/01/better-stronger-mixer-and-test-procedure.html): a counter, optionally reversed, rotated by 0 to 63 bits, and optionally inverted. `RomuDuoJr` and `Konadare192` mix the seed in their own constructors, so I test each word of the state they start from.

TestU01 needs two small workarounds to build with Visual Studio, both in `CMakeLists.txt`. The downloaded files themselves are never changed.

## The known-bad generators

- **`SmallFast8`** was the library's 8-bit engine until December 2026. It has too little state for a long sequence, but its seeding is fine.
- **`WeakSeeding`** uses the seed as it is, so neighboring seeds give related sequences.

I need both, since `SmallFast8` passes the tests of neighboring seeds.

## Testing your own engine

Add it to `engines.hpp`, and add its name to `ENGINES` in both `CMakeLists.txt` and `run.py`. It needs a `result_type`, a constructor that takes a 64-bit seed, and `next()`.

## Platforms

I have only run this on Windows, with Visual Studio 2026. The code is written for Linux too, but I haven't tested it there yet.

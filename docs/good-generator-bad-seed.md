# Good generator, bad seed

One of the rather useful properties of a pseudorandom number generator (PRNG) is that we can make randomness local to a particular part of a game.

Say we're procedurally generating a large world. Rather than have one PRNG determine the contents of the entire world, we can give each region its own generator:

```cpp
rnd::Random<rnd::RomuDuoJr> rng{region_id};
```

Now we can generate a region whenever the player needs it. We don't have to generate the regions in any particular order, and the contents of a region don't depend on how many random numbers we've drawn elsewhere in the game.

This makes a rather interesting demand of the PRNG. We might not particularly care about the quality of the billionth number from any of these generators, but we care a great deal about the first few numbers from thousands of generators with very similar seeds.

In my recent round of [statistical testing](engine-quality.md), I discovered that I hadn't done a particularly good job of accommodating this use case.

## Testing the seeding routine

A PRNG keeps a few numbers in memory (its *state*). The seeding routine turns the seed you provide into an initial state, and the engine produces a sequence of numbers from that state. Given the same state, you get the same sequence.

When people test a PRNG, they typically give a test suite such as [PractRand](https://pracrand.sourceforge.net/) a very long sequence of numbers from one generator. PractRand looks for statistical patterns until it finds a problem or you decide it's had enough data. A tebibyte (TiB) is approximately 137 billion 64-bit draws, or almost nine months of continuous play for [my rather silly example game](engine-quality.md#how-much-randomness-does-a-game-need) that draws 6,000 numbers a second.

But that tells me precious little about how the generators in our procedural world behave in relation to one another. For that I tried two different tests:

- **First draws:** create a generator with seed 0, draw one number, and throw the generator away. Repeat with seeds 1, 2, 3 and so on.
- **Interleaved draws:** create 256 generators with seeds 0 through 255. Draw one number from each in order, then go back to the first generator and do it again.

Both tests feed their results to PractRand as one sequence. The first is particularly interesting if we're creating lots of short-lived generators.

Two of my engines, `PCG32` and `Sirius64`, had passed a TiB of ordinary testing but failed both of these tests within 1 MiB. The problem was in my seeding routines: I was putting the seeds into the initial state with too little mixing.

The usual remedy is to pass the seed through a *mixer* - a function intended to distribute changes in the input across the bits of its output. I used the mixer from [SplitMix64](https://prng.di.unimi.it/splitmix64.c) for `Sirius64` and a variant of Jon Maiga's [mx3](https://github.com/jonmaiga/mx3) for `PCG32`, which resolved those failures. (There was no deep reason for using two different mixers: my Compiler Explorer demos already included the header with SplitMix64, so using it for `Sirius64` meant I didn't have to update them.)

I also learned a fair bit about testing mixers themselves. In 2019, Pelle Evensen [described a test](https://mostlymangling.blogspot.com/2019/01/better-stronger-mixer-and-test-procedure.html) that rotates, reverses and complements the bits of a counter (the RRC test). For 64-bit seeds that gives us 256 variations of the sequence 0, 1, 2, 3, including cases where the changing bits are in the upper half of the seed. I subsequently modified mx3 in response to these tests and to [some rather interesting work by Sophie Swett](https://sophieswett.blogspot.com/2026/07/mixers-xsmtest-program-and-shift.html). The resulting mixer is `rnd::seed::mix` (the details are [in the appendix](#technical-appendix-testing-the-mixers)).

Naturally I wanted to try the same 256 seed patterns on the actual engines in the library. Rather than giving PractRand the output of the mixer, I gave it the first draw from a generator initialized with each seed. Nine of the eleven engines completed the test without failures. Two did not:

| Engine | Patterns failed | Earliest failure | Latest failure |
|---|---:|---:|---:|
| `RomuDuoJr` | 256 of 256 | 2,048 generators | 268 million generators |
| `Xoshiro256SS` | 21 of 256 | 34 million generators | 537 million generators |

Each pattern was tested to 4 GiB (about 537 million generators for these 64-bit engines).

`RomuDuoJr` is the generator I recommend for desktop games. Its original seeding routine comes from Rhet Butler, who picked Mark Overton's RomuDuoJr as the winner of his [PRNG Battle Royale](https://web.archive.org/web/20220704174727/https://rhet.dev/wheel/rng-battle-royale-47-prngs-9-consoles/) after benchmarking 47 generators on nine consoles.

Butler has done more work on seeding than most. In particular, he tested every 32-bit seed for short cycles (seeds that cause the generator to repeat its sequence sooner than we'd like). His seeding also does rather well in my interleaved test: 256 generators with neighboring seeds produced 64 GiB of output without any failures. The problems I found were with the first draws.

## Does this matter in a game?

With ordinary sequential seeds, `RomuDuoJr` took 134 million generators to fail my first-draw test. That's about 26 days of creating one generator per frame at 60 fps. I wasn't particularly concerned.

But we might want our game to have several different procedurally generated worlds. If both the world and the region have a 32-bit ID, we can conveniently combine them into a single 64-bit seed:

```cpp
const uint64_t seed = (uint64_t{region} << 32) | world;
rnd::Random<rnd::RomuDuoJr> rng{seed};
```

I tested five different world IDs, incrementing the region ID for each generator, and repeated the test with the two halves swapped:

```text
                      upper 32 bits       lower 32 bits
                   +------------------+------------------+
(region << 32)     |     region ID    |     world ID     |
        | world    +------------------+------------------+
                   Failure in 8,192 to 131,072 regions

                   +------------------+------------------+
(world << 32)      |     world ID     |     region ID    |
        | region   +------------------+------------------+
                   No failures in 67 million regions
```

With the region in the upper half, PractRand detected a pattern in as few as 8,192 regions (for world 0). A world laid out in a grid of 256 by 256 regions already has 65,536! With the region in the lower half, none of the five worlds failed within the test budget.

Now, does finding a pattern in those 8,192 numbers actually tell us anything about the quality of our game's procedural generation?

I tried a very simple experiment: generate 60,000 regions and roll one six-sided die in each. If the rolls are independent, two neighboring regions should have the same number about one-sixth of the time (16.7%). I tried this with eight different worlds and both arrangements of the seed. The results were within the range I'd expect from independent dice.

I could provoke a much more conspicuous problem by putting the region ID in the top 16 bits of the seed and leaving everything else at zero. This time, 31.1% of the neighboring dice rolls matched. I also tried some less contrived seeds: cell numbers, packed coordinates, small structs and even the bit representation of a `double`. The matching rates for those were between 16.6% and 16.9%.

```text
Neighboring regions with identical dice rolls

Independent dice                 #################                16.7% (expected)
Typical game seeds               #################                16.6-16.9%
IDs in upper 16 bits             ###############################  31.1%
                                 |        |         |         |
                                 0%      10%       20%       30%
```

When I looked at individual rows of cells, some of the seeds I tried produced more variation between rows than I'd expect by chance. But I haven't demonstrated a player-visible problem with any of the ordinary game seeds.

I'm nevertheless a little uncomfortable with the world and region example. Arranging the same two IDs differently in a seed shouldn't be a decision a game developer needs to think about.

## The obvious fix

I already have a mixer in the library that completed all 256 RRC tests without failures. Why not just pass the seed through `rnd::seed::mix` before handing it to Butler's seeding routine?

It worked. It also made a small Arduino Leonardo sketch 280 bytes larger. On a desktop that's not even worth discussing, but the Leonardo only has 28 KB of flash available for the application. 280 bytes is enough space for eight monochrome sprites of 16 by 16 pixels (24 bytes to spare!).

A 64-bit multiply on an 8-bit AVR involves rather a lot of instructions. And we're adding several of them to an initializer that already does its own mixing.

Here is the existing constructor, adapted from [Butler's "Finer init"](https://github.com/Almightygir/rhet_RNG/blob/main/xromu2jr.h), which itself borrows some mixing steps from Pelle Evensen's [NASAM](https://mostlymangling.blogspot.com/2020/01/nasam-not-another-strange-acronym-mixer.html):

```cpp
explicit constexpr RomuDuoJr(seed_type seed) noexcept
   : x(0x9E6C63D0676A9A99ULL), y(static_cast<u64>(seed == 0) - seed){
   y *= x;
   y = y ^ (y >> 23) ^ (y >> 51);
   y *= x;
   x *= rnd::detail::rotl(y, 27);
   y = y ^ (y >> 23) ^ (y >> 51);
}
```

Can we get better results without making the implementation any bigger?

## Using the engine to mix its own seed

Bob Jenkins' Small Fast PRNG initializes itself by running the engine 20 times and discarding the output. We could do much the same thing with `RomuDuoJr`: put the seed into one of its two state variables, initialize the other with a non-zero constant, and make some calls to `next()` before we let the user draw a number.

If we look at the engine itself, the idea is quite appealing. We already have code for a perfectly serviceable 64-bit multiplication, subtraction and rotation:

```cpp
constexpr result_type next() noexcept{
   const u64 old_x = x;
   x = y * 15241094284759029579ULL;
   y = rnd::detail::rotl(y - old_x, 27);
   return old_x;
}
```

In practice it took an awful lot of warm-up iterations. I tried six seed patterns, and even with 16 iterations all six still failed, within about half a million generators. Butler had noted something similar with his simpler initializer, which produced poor results for the first 12 or so draws.

I suspect a contributing factor is the multiplication: changing the lower bits of an integer can affect the upper bits of its product, but changing the upper bits can't affect the lower ones. (Try multiplying two decimal numbers by hand; the hundreds don't contribute to the units.) The rotation helps move information around, but apparently not quickly enough for this initialization strategy.

I tried XORing the upper 32 bits of `y` into its lower 32 bits before each iteration:

```cpp
explicit constexpr RomuDuoJr(seed_type seed) noexcept
   : x(0x9E3779B97F4A7C15ULL), y(seed){
   for(uint8_t i = 0; i < 6; ++i){
      y ^= y >> 32;
      next();
   }
}
```

A shift by 32 on the AVR is relatively cheap: we're just moving whole bytes. With this additional operation, three and four iterations still produced failures, but five completed the entire battery of 256 seed patterns without a failure.

I settled on six iterations, one more than was necessary to complete the tests. I tried eight as well, but couldn't establish that they gave any further benefit, and each additional iteration costs time.

## What the change buys us

Here are the first-draw RRC results for the three seeding routines:

| Seeding routine | Patterns tested | Patterns failed |
|---|---:|---:|
| Butler's original | 256 | 256 |
| `rnd::seed::mix` + Butler's | 256 | 0 |
| New initializer (six iterations) | 256 | 0 |

The new routine also completed the same 256 patterns when I tested the *second* draw from each generator. With ordinary sequential seeds, both the first-draw and second-draw tests completed 64 GiB (8.6 billion generators each), as did the test of the first two draws together and the interleaved test. The tests of the packed world and region IDs completed without failures in either arrangement of the seed.

### Code size and performance

Here are the sizes of some otherwise empty sketches for an Arduino Leonardo, each of which seeds a generator at runtime and draws four numbers in the range [0, 100):

| Generator | Flash added | RAM added |
|---|---:|---:|
| `SmallFast16` | 474 bytes | 8 bytes |
| C `rand()` | 516 bytes | 4 bytes |
| Arduino `random()` | 666 bytes | 4 bytes |
| `RomuDuoJr` (Butler's seeding) | 1,382 bytes | 16 bytes |
| `RomuDuoJr` (`seed::mix` + Butler's) | 1,662 bytes | 16 bytes |
| `RomuDuoJr` (new seeding) | **1,330 bytes** | 16 bytes |

```text
Flash consumption (bytes)

Butler's seeding          ############################       1,382
seed::mix + Butler's      #################################  1,662
New seeding               ###########################        1,330
                          |         |         |         |
                          0        500     1,000     1,500
```

`RomuDuoJr` was never intended to be the tiny option for an AVR. If you're trying to squeeze a game into an Arduboy, try `SmallFast16`: in this sketch it's even smaller than `rand()`, and it is [about seven times faster than `rand() % n`](../README.md#random-numbers-on-arduino-avr) at generating numbers in small ranges.

Still, I much prefer the new implementation to the additional mixer. In this example it actually saves 52 bytes relative to the original. The exact savings depend on the surrounding program (in two other sketches I saved 92 bytes in one and added 24 in the other).

The cost is in initialization:

| Seeding routine | Arduino Leonardo (seed + one draw) | Desktop (seed + one draw) |
|---|---:|---:|
| Butler's original | 156 µs | about 1 ns |
| `rnd::seed::mix` + Butler's | 246 µs | about 2 ns |
| New initializer (six iterations) | 342 µs | about 3 ns |
| Eight iterations | 441 µs | - |

The desktop results are throughput measurements; with dependent seeds the timings were about 3.4, 7.0 and 5.6 ns respectively. See [the testing notes](#check-my-claims) for details.

The engine itself hasn't changed, so drawing numbers is as fast as before. But if you're creating thousands of short-lived generators on an AVR, this is a genuine performance consideration.

### Are the starting states unique?

The original routine has a small peculiarity: the seeds 0 and `UINT64_MAX` both give us `y = 1` before the mixing, and therefore produce identical sequences.

Prepending `rnd::seed::mix` wouldn't solve that problem, incidentally. It is a bijection on 64-bit integers, so it would merely change *which* two seeds collide.

With the new initializer, each of the 64-bit seeds leads to a distinct 128-bit starting state. We don't have to test all the seeds to establish this:

- We begin with `x` fixed to a non-zero constant and `y` set to the seed. Every seed starts us in a different state.
- `y ^= y >> 32` leaves the upper half of `y` unchanged. Applying it again restores the lower half.
- The engine's state transition is reversible: multiplication by an odd number modulo 2<sup>64</sup>, subtraction and rotation can all be undone. From the new `x` we can recover the old `y`, and from the new `y` and old `y` we can recover the old `x`.

So we can reverse all six iterations and recover the original seed. Two seeds can't have produced the same state. The all-zero state is also unreachable: it would reverse to the all-zero state at every step, but that's not where we began.

This is a statement about *starting states*, not output values. Two differently seeded generators can still return the same first number, and we haven't established that their sequences can't overlap later. Nor does reversibility guarantee good statistical quality or rule out short cycles. Butler's exhaustive short-cycle checks apply to his initializer, not automatically to this one.

## Is it worth changing?

I'm not terribly concerned about the practical consequences of the old seeding routine. Even with seeds that failed PractRand on the scale of a reasonably sized game world, I struggled to find much of practical significance in the dice rolls.

But I don't think users of the library should have to concern themselves with which half of a 64-bit integer they put an ID in. And I'm quite happy to have found an initializer that addresses the failures without needing a separate mixer or increasing the size of the generator.

There is one compatibility consideration: existing seeds will no longer reproduce the old sequences. If your game depends on that (procedural worlds, saved games, replays), keep using the old initializer for that content. Stored engine states can still be restored through `from_state()` since the state representation and the engine's transition function are unchanged.

//Ulf Benjaminsson, January 2027

## Technical appendix: testing the mixers

My initial attempts at fixing the seeding of `PCG32` and `Sirius64` also turned into a small investigation of seed mixers, which informed the tests above.

I had been experimenting with a variant of Maiga's mx3 mixer using the multiplier 1111111111111111111 (I liked the number). On the ordinary counter 0, 1, 2, 3 it completed 4 TiB of PractRand without a failure. But applying Evensen's RRC transformations exposed failures in 32 of 256 patterns, the earliest at about 4 million inputs. With Maiga's original multiplier none of them failed.

In 2026 Sophie Swett [showed](https://sophieswett.blogspot.com/2026/07/mixers-xsmtest-program-and-shift.html) that mx3 and a number of similar mixers can have a relationship between outputs for `x` and `2*x`: sometimes the second is just the first shifted left by one bit. I could reproduce this with about one in 32 eligible random inputs (those without the top bit set). PractRand on the individual RRC patterns doesn't test this relationship directly, since each transformed counter is tested separately.

Adding a constant to the input before mixing eliminated the observed relationship in my test of 20 million random inputs (313,715 observed pairs before the change, zero after). The resulting `rnd::seed::mix` still completed all 256 RRC patterns, tested to 4 GiB each.

For comparison, I ran the same RRC test on two particularly well-known mixers:

| Mixer | Patterns failed | Earliest failure | Latest failure |
|---|---:|---:|---:|
| MurmurHash3's finalizer | 256 of 256 | 2,048 inputs | 65,536 inputs |
| SplitMix64's mixer | 256 of 256 | 8,192 inputs | 4.2 million inputs |
| `rnd::seed::mix` | 0 of 256 | - | - |

This isn't a verdict on either MurmurHash3 or SplitMix64 as a whole. MurmurHash3's finalizer is normally fed the output of the rest of the hash function, and the SplitMix64 generator mixes a counter incremented by a large odd constant, rather than one incremented by 1. I'm testing their mixing functions in isolation, using inputs selected to exercise their behavior as seed mixers.

And even in that role, results for the mixer need not carry over to the engine: `Xoshiro256SS` uses SplitMix64 for seeding, as its authors recommend. The standalone mixer failed all 256 patterns, but the engine failed only 21, the earliest after 34 million generators. With sequential seeds, the engine completed 8.6 billion first draws without a failure. `Sirius64` and `QuarkBurst64` also use SplitMix64 in their initialization and completed all 256 patterns. The relevant test for a game's use of an engine is the output of the seeded engine itself.

## Check my claims!

- All tests used PractRand 0.96. The scripts, versions and settings are in [`tests/statistical`](../tests/statistical/README.md), and the results in its [log summary](../tests/statistical/logs/summary.md). The results for Butler's seeding are in [an earlier version](https://github.com/ulfben/cpp_prngs/blob/304ff6f/tests/statistical/logs/summary.md). See the [previous engine implementation](https://github.com/ulfben/cpp_prngs/blob/304ff6f/include/rnd/engines/romuduojr.hpp) and [the new one](../include/rnd/engines/romuduojr.hpp).
- First draws from a 64-bit engine use 8 bytes per generator, so 2<sup>30</sup> bytes is about 134 million generators. `PCG32` draws 4 bytes, so 1 MiB is 262,144 generators.
- The mixers and engines got the 256 patterns with PractRand's `-tf 2` setting, as Evensen used, to 2<sup>32</sup> bytes each. PractRand doubles the data between checks; the reported failures are where PractRand detected them, not necessarily where a pattern first became detectable. A successful test means no failure was detected within that budget.
- `RomuDuoJr` and `Xoshiro256SS` failed the patterns at 2<sup>14</sup>-2<sup>31</sup> and 2<sup>28</sup>-2<sup>32</sup> bytes, MurmurHash3's finalizer at 2<sup>14</sup>-2<sup>19</sup>, and SplitMix64's mixer at 2<sup>16</sup>-2<sup>25</sup>.
- The early failures of `PCG32` and `Sirius64`, and the change that fixed them, are in [PR #33](https://github.com/ulfben/cpp_prngs/pull/33). My choice of multiplier was replaced in [PR #34](https://github.com/ulfben/cpp_prngs/pull/34). In that first RRC test, each pattern got 256 MiB.
- Butler's seeding, and his notes on short cycles and on the first 12 numbers, are in [`xromu2jr.h`](https://github.com/Almightygir/rhet_RNG/blob/main/xromu2jr.h).
- The sketch sizes are from `arduino-cli`, for an Arduino Leonardo with the board package `arduino:avr` 1.8.8. The two other sketches were built for an Uno. The Arduino timings are averages of 2,000 generators on a real board at 16 MHz.
- The desktop timing is from a small loop that creates a generator and draws one number, built with MSVC. When each seed depends on the previous number, so the processor can't work on several generators at once, it went from about 3.4 to 5.6 nanoseconds instead (7.0 with the extra mixer).
- The worlds were numbers 0, 1, 42, 12,345 and 3,735,928,559, tested with `-tf 2` to 2<sup>29</sup> bytes per order. With Butler's seeding and the region in the upper half, they failed at 2<sup>16</sup>-2<sup>20</sup> bytes. For the dice I used eight worlds, and neighbors matched 16.4-17.1% of the time, with either seeding.
- The worlds and regions, the dice, the trials with other numbers of iterations, and the 256 patterns for the second draw came from small programs that aren't yet in the repository.

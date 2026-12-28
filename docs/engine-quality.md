# Engine quality: what the numbers mean

This page explains the words people use when they compare random number generators, then lists what is known about each engine in this library. It uses as little math as possible. Powers of two (2<sup>32</sup>, 2<sup>64</sup>) are the one thing you can't avoid, so here is a feel for them:

| Amount | Roughly | At a billion draws per second |
|-------:|--------:|------------------------------:|
| 2<sup>32</sup> | 4.3 billion | 4 seconds |
| 2<sup>48</sup> | 281 trillion | 3 days |
| 2<sup>64</sup> | 18 quintillion | 585 years |
| 2<sup>128</sup> | 3.4 × 10<sup>38</sup> | far longer than the age of the universe |

A busy game might draw a few thousand random numbers per frame. At 60 frames per second and 1,000 draws per frame, it uses 2<sup>32</sup> numbers in about 20 hours of play.

## Part 1: the basics

### Seed and state

A [pseudo-random number generator](https://en.wikipedia.org/wiki/Pseudorandom_number_generator) (PRNG) is a small machine that keeps a few numbers in memory, its **state**. Every draw does two things: it scrambles the state into a new state, and it turns the state into an output. Nothing else goes in. The same state always produces the same sequence after it, which is why a replay or a procedural level can be rebuilt exactly.

The **[seed](https://en.wikipedia.org/wiki/Random_seed)** is the number you start from. Each engine has a seeding routine that turns your seed into a starting state. Seed and state are often different sizes: every engine here takes a 64-bit seed (8 bytes), but the state ranges from 6 bytes (`Mwc8`) to 32 bytes (`Xoshiro256SS`). An engine with less state than the seed must fold the seed down, so some different seeds necessarily lead to the same state. An engine with more state than the seed can only reach a small part of its possible states from a seed; that is fine, as long as the routine spreads the seeds out well.

### Period: when the sequence repeats

The state is a fixed number of bits, so there is a limited number of states. Sooner or later the generator returns to a state it has been in before (the [pigeonhole principle](https://en.wikipedia.org/wiki/Pigeonhole_principle)), and from then on it repeats the same sequence forever. The number of draws before that happens is the **period** or **cycle length**.

Once a generator goes around its cycle, its numbers are no longer random in any useful sense: you get exactly the same sequence again. A long period is necessary, but not enough: a simple counter has a perfect period and is useless as a random source.

### Guaranteed and expected periods

Generators come in two kinds when it comes to their period.

**Some have a proven period.** Their design is simple enough to work out exactly how long the cycle is. `PCG32` repeats after exactly 2<sup>64</sup> draws, `Sirius64` likewise, `Xoshiro256SS` after 2<sup>256</sup> − 1, and `Mwc8` after about 2<sup>46.7</sup>. Every seed gets the full period.

**Others are chaotic.** Their state is mixed in a way nobody can analyze exactly, so the state space breaks into many cycles of different lengths, and nobody can say which cycle a given seed lands on. What [can be calculated](https://www.pcg-random.org/posts/random-invertible-mapping-statistics.html) is the chance of landing on a short one. With 128 bits of state, the chance that a seed lands on a cycle shorter than 2<sup>56</sup> is about 1 in 2<sup>72</sup>: you could seed a generator a billion times a second for the age of the universe without expecting to see it once. With only 32 bits of state, short cycles are a real risk. That is one reason this library [no longer has `SmallFast8`](#why-it-replaced-smallfast8).

Some chaotic designs also carry a counter in their state, one that adds the same large odd number every draw (in the literature this is known as a [Weyl counter](https://en.wikipedia.org/wiki/Weyl_sequence), made popular in PRNGs by Bernard Widynski's [Middle-Square Weyl Sequence RNG](https://arxiv.org/abs/1704.00358)). The counter can't repeat until it has gone around all of its values, so the whole generator can't either. `QuarkBurst64` and `Konadare192` work this way, which gives them a guaranteed minimum period of 2<sup>64</sup>, with an expected period far longer.

### Statistical tests: "fails after 2<sup>N</sup> bytes"

The period says when the sequence repeats. It doesn't say whether the numbers look random before that. For that, people run test suites such as [PractRand](https://pracrand.sourceforge.net/), [TestU01](https://simul.iro.umontreal.ca/testu01/tu01.html) and [SmokeRand](https://github.com/alvoskov/SmokeRand). They feed the generator's output through hundreds of statistical checks, looking for patterns that truly random data wouldn't have.

PractRand [keeps doubling](https://www.pcg-random.org/posts/how-to-test-with-practrand.html) the amount of data until a check fails, or until whoever runs it gives up. So results read like "fails at 2<sup>28</sup> bytes" or "no failures up to 2<sup>45</sup> bytes". A failure means that after this much output, a very sensitive test can tell the generator apart from true randomness. It does not mean the sequence repeats, and it doesn't mean a player would notice anything. A "no failures up to" result is a lower bound, often set by how long someone was willing to run the test: 2<sup>45</sup> bytes (32 [TiB](https://en.wikipedia.org/wiki/Tebibyte)) takes several days.

The results are counted in bytes, not draws. A 64-bit engine produces 8 bytes per draw, so 2<sup>45</sup> bytes is 2<sup>42</sup> draws. An 8-bit engine produces 1 byte per draw.

Published tests usually run the engine's core step on random starting states. They don't check the seeding routines this library adds, which is why each engine's header explains its seeding.

Results also depend on the version of the test suite, because newer versions add new checks. An engine can fail earlier in a newer version without having changed.

### Output width and bounded draws

An engine's **output width** is how many random bits one draw produces: 8, 16, 32 or 64. It doesn't limit what you can ask for. When you need more bits than one draw gives, [`Random<E>`](../README.md#random-api) combines several draws.

Asking for a number in a range, like `next(6)` for a die, is where many programs go wrong: `rand() % 6` makes some results more likely than others (**[modulo bias](https://www.pcg-random.org/posts/bounded-rands.html)**). `Random<E>` instead throws away the rare draw that would cause bias and draws again ([Lemire's method](https://arxiv.org/abs/1805.10941)), so every result in the range is equally likely. I checked that by counting: for every range up to 65,535 values, I gave `next()` all 65,536 values that 16 random bits can have, and every result came up equally often.

### Independent streams

Games often want several generators that don't influence each other: one for loot, one for weather. Two generators are independent in practice when their starting points are far apart on their cycles, so their sequences never overlap during the program's run. With a long period and well-spread seeds, overlap is vanishingly unlikely. That's why `rnd::seed::from_text("loot")` and `from_text("weather")` [mix the text into unrelated seeds](../README.md#choosing-a-seed), and why most engines mix the seed before using it.

[`PCG32`](https://www.pcg-random.org/) also has a second seed argument, the *stream*, which picks one of 2<sup>63</sup> separate sequences.

Sharing one generator raises a subtler question. Say every enemy rolls two values from the same generator, its type and its item drop. All the types come from every other draw, and all the drops from the draws in between. Are those halves still random on their own? Rhet Butler tested this in his [PRNG Battle Royale](https://web.archive.org/web/20220704174727/https://rhet.dev/wheel/rng-battle-royale-47-prngs-9-consoles/): he ran PractRand on subsets picked only by position, such as every X<sup>th</sup> draw, or all draws except every X<sup>th</sup>. RomuDuoJr and xoshiro256\*\* passed every subset up to 2<sup>32</sup> bytes, while some well-known generators failed quickly; `std::mt19937` failed at 2<sup>10</sup> bytes. If you'd rather not depend on this property, give each kind of roll its own generator.

### Not for security

None of these engines are [cryptographically secure](https://en.wikipedia.org/wiki/Cryptographically_secure_pseudorandom_number_generator). Watching a handful of outputs is enough to work out the state and predict every number that follows. Use them for games and simulations, not for passwords, tokens, or anything an attacker would want to guess.

## Part 2: the engines

If you just want a default, start with `RomuDuoJr` on desktop or `SmallFast16` on AVR, as the [README](../README.md#engines) suggests.

| Engine | Output | State | Period | Published PractRand results | My PractRand results<sup>*</sup> |
|--------|-------:|------:|--------|------------------------|------------------------|
| [`Mwc8`](../include/rnd/engines/mwc8.hpp) | 8 bits | 6 bytes | about 2<sup>46.7</sup>, guaranteed | none for this version | no failures to 2<sup>42</sup>, but [close](#mwc8) |
| [`SmallFast16`](../include/rnd/engines/small_fast16.hpp) | 16 bits | 8 bytes | expected, about 2<sup>63</sup> | fails at 2<sup>47</sup><sup>[1]</sup> | **fails** at 2<sup>35</sup> |
| [`PCG32`](../include/rnd/engines/pcg32.hpp) | 32 bits | 16 bytes | 2<sup>64</sup>, guaranteed | no failures to 2<sup>45</sup><sup>[2]</sup>; one run fails at 2<sup>46</sup><sup>[3]</sup> | no failures to 2<sup>42</sup> |
| [`SmallFast32`](../include/rnd/engines/small_fast32.hpp) | 32 bits | 16 bytes | expected, about 2<sup>126</sup> | no failures to 2<sup>47</sup><sup>[1]</sup> | no failures to 2<sup>42</sup> |
| [`Mx3`](../include/rnd/engines/mx3.hpp) (example) | 64 bits | 8 bytes | 2<sup>64</sup>, guaranteed | no failures to 2<sup>45</sup><sup>[5]</sup> | no failures to 2<sup>42</sup> |
| [`Sirius64`](../include/rnd/engines/sirius64.hpp) | 64 bits | 8 bytes | 2<sup>64</sup>, guaranteed | no failures to 2<sup>43</sup><sup>[3]</sup> | no failures to 2<sup>42</sup> |
| [`RomuDuoJr`](../include/rnd/engines/romuduojr.hpp) | 64 bits | 16 bytes | expected; no guarantee | no failures to 2<sup>48</sup><sup>[4]</sup> | no failures to 2<sup>42</sup> |
| [`QuarkBurst64`](../include/rnd/engines/quarkburst64.hpp) | 64 bits | 24 bytes | at least 2<sup>64</sup>, guaranteed | no failures to 2<sup>44</sup><sup>[3]</sup> | no failures to 2<sup>42</sup> |
| [`Konadare192`](../include/rnd/engines/konadare192.hpp) | 64 bits | 24 bytes | at least 2<sup>64</sup>, guaranteed | no failures to 2<sup>44</sup><sup>[3]</sup> | no failures to 2<sup>42</sup> |
| [`SmallFast64`](../include/rnd/engines/small_fast64.hpp) | 64 bits | 32 bytes | expected, about 2<sup>255</sup> | none found for these constants | no failures to 2<sup>42</sup> |
| [`Xoshiro256SS`](../include/rnd/engines/xoshiro256ss.hpp) | 64 bits | 32 bytes | 2<sup>256</sup> − 1, guaranteed | no failures to 2<sup>42</sup><sup>[3]</sup> | no failures to 2<sup>42</sup> |

<sup>*</sup> I used PractRand 0.96. The published results mostly come from older versions, and newer ones have more checks, so the two columns can differ.

All results are in bytes of output. "No failures to" means the test stopped there, not that the engine failed after.

**Why my number for `SmallFast16` is lower.** O'Neill tested it in 2018 with PractRand 0.93. I used 0.96. The check that catches it, `mod3n`, was added in 0.94, so her run couldn't see what mine does. The engine is the same, and so are the constants.

**How I tested.** In December 2026 I ran every engine through PractRand 0.96 and the four main [SmokeRand](https://github.com/alvoskov/SmokeRand) batteries (`express`, `brief`, `default` and `full`), using this library's own code and seeding. All engines passed all four batteries. SmokeRand picks its own random seeds. In PractRand I used 10 seeds for `SmallFast16`, two for `Mwc8`, both to 2<sup>42</sup> bytes, and one for `Mx3`. The other eight got two each: one to 2<sup>40</sup> bytes and one to 2<sup>42</sup>.

**BigCrush.** I also ran every engine through [TestU01](https://simul.iro.umontreal.ca/testu01/tu01.html)'s largest battery, once each. BigCrush is a fixed set of 106 tests that reads about 2<sup>40</sup> bytes and gives 160 results per engine. No engine failed. Four of the 1,760 results looked slightly odd, about as many as chance alone should give. I ran those four tests again with two new seeds each, and none of the odd results came back.

No single test suite catches everything: `SmallFast16` passes BigCrush, but PractRand catches it on far less data.

**Neighboring seeds.** Games often use seeds like 0, 1, 2 and so on, so I tested those too, in two ways: only the first draw from each seed, and 256 generators taking turns. All engines passed both to 2<sup>36</sup> bytes, with one exception: on first draws, `RomuDuoJr` fails at 2<sup>30</sup> bytes. To notice, you would have to create 134 million generators from consecutive seeds and use a single draw from each.

`PCG32` with neighboring streams also passed both.

Sources:
1. Melissa O'Neill, [Bob Jenkins's Small PRNG Passes PractRand](https://www.pcg-random.org/posts/bob-jenkins-small-prng-passes-practrand.html) (2018).
2. Melissa O'Neill, [PCG Passes PractRand](https://www.pcg-random.org/posts/pcg-passes-practrand.html) (2017).
3. Alexey Voskov, [SmokeRand results](https://github.com/alvoskov/SmokeRand/blob/main/docs/results.md). SmokeRand also runs its own battery of tests; every engine in the table that SmokeRand covers passes all of them.
4. Mark Overton, [Romu: Fast Nonlinear Pseudo-Random Number Generators Providing High Quality](https://arxiv.org/abs/2002.11331) (2020).
5. Jon Maiga, [mx3](https://github.com/jonmaiga/mx3#quality), for the same design: `mx3::random`.

### What this means for your game

A failure is a point where a sensitive test, looking at all the output at once, can tell the engine from true randomness. Players see a few draws at a time, through the rules of your game. If a flaw takes millions of draws to measure, nobody will notice it in a loot drop.

This is how long a game would have to run to produce that much output, at 100 draws per frame and 60 frames per second:

| Engine | Tested or failed at | Draws | Non-stop play |
|--------|--------------------:|------:|--------------:|
| `Mwc8` | no failures to 2<sup>42</sup> bytes | 4.4 trillion | about 23 years |
| `SmallFast16` | fails at 2<sup>35</sup> bytes | 17 billion | about a month |
| 32-bit engines | no failures to 2<sup>42</sup> bytes | 1.1 trillion | almost 6 years |
| 64-bit engines | no failures to 2<sup>42</sup> bytes | 550 billion | almost 3 years |

- **On desktop and consoles,** quality shouldn't decide which engine you pick. All of the 32- and 64-bit engines passed, and they share one interface, so choose by speed. The only practical difference between them, on "normal" hardware, is that some engines can skip ahead (e.g. `discard(n)`) cheaply. That's handy for jumping straight to a known point in a replay or a generated world.
  - `Sirius64` and `PCG32` can `discard(n)` any number of draws almost instantly.
  - `Xoshiro256SS` has `jump()`, which skips 2<sup>128</sup> draws.
  - The others step through every draw.
- **On AVR,** `SmallFast16` is a sound default. Few microcontroller games will ever draw 17 billion numbers.
- **`Mwc8` is the smallest,** and the cheapest for single draws and small ranges. It holds up far longer than `SmallFast16` in the tests. `SmallFast16` needs half as many draws when you want 32 or 64 bits.

### Mwc8

The smallest engine, for when RAM is scarce. It is a [multiply-with-carry](https://www.grc.com/otg/Marsaglia_MWC_Generators.pdf) generator, a design by George Marsaglia: multiply the oldest byte of the state by a constant, add what was carried over from last time, and keep the result as the newest byte. The output mixing comes from Alexey Voskov's [mwc40xxa8](https://github.com/alvoskov/SmokeRand/blob/main/generators/mwc40xxa8.c). That one has 5 bytes of state, and Voskov reports that PractRand fails it at 2<sup>34</sup> bytes. I added a byte, which needs a new multiplier, 209.

The period is proven: the state steps through the numbers below a prime, 209 × 2<sup>40</sup> − 1, and every seed gets half of them, about 115 trillion draws. Two states would never change; no seed leads to them.

I ran two seeds in PractRand to 2<sup>42</sup> bytes, and neither failed. But at that point the same check (`DC6-9x1Bytes-1`) was "very suspicious" for both, so this is a real weakness and not bad luck. I expect a failure not far beyond. Up to 2<sup>40</sup> bytes there was nothing to report for either seed.

#### Why it replaced SmallFast8

Until December 2026 the library's 8-bit engine was `SmallFast8`, [O'Neill's 8-bit version](https://www.pcg-random.org/posts/bob-jenkins-small-prng-passes-practrand.html) of Jenkins' generator.

| | `SmallFast8` | `Mwc8` |
|---|---|---|
| State | 4 bytes | 6 bytes |
| PractRand 0.96 | fails at 2<sup>22</sup>–2<sup>24</sup> bytes, 20 seeds | no failures to 2<sup>42</sup> |
| SmokeRand | passes 1 of 4 batteries | passes all 4 |
| BigCrush | fails 10 of 106 tests | passes all |
| Period | about 1 seed in 13,000 repeats within a million draws | 115 trillion draws for every seed |
| One draw on an Arduboy | 2.8 µs | 3.3 µs |
| `next(100)` on an Arduboy | 8.5 µs | 9.5 µs |
| Seeding and one draw on an Arduboy | 68 µs | 109 µs |

Two bytes of RAM and up to a microsecond per draw buy a generator that lasts at least 250,000 times longer in the test. A sketch also gets about 500 bytes larger, unless it already uses `rnd::seed::from_text`, which needs the same seed mixer.

`SmallFast8` was good enough for most small games. For perspective: [Doom](https://github.com/id-Software/DOOM/blob/master/linuxdoom-1.10/m_random.c) (1993) read its random numbers from a fixed table of 256 bytes, so its sequence repeated every *256 draws*! One shotgun blast takes about 40 random numbers by itself, so in an active firefight its generator went around its whole cycle more than 10 times a second. And that game... did alright. :)

### SmallFast16

O'Neill's 16-bit version of [Jenkins' generator](https://burtleburtle.net/bob/rand/smallprng.html), with her [tested constants](https://www.pcg-random.org/posts/bob-jenkins-small-prng-passes-practrand.html). PractRand 0.96 catches it at 2<sup>35</sup> bytes with all 10 seeds I tried, on a check that didn't exist when O'Neill's run reached 2<sup>47</sup>. Nobody has published how often its seeds land on short cycles; with 64 bits of state, short cycles should be rare.

### PCG32

[Melissa O'Neill's generator](https://www.pcg-random.org/). Its period and its 2<sup>63</sup> streams are proven. The designer's test ran to 2<sup>45</sup> bytes without a failure; an independent PractRand run, reported with SmokeRand's results, failed at 2<sup>46</sup> bytes. Both are far past anything a game draws. Each draw gives 32 bits, so 64-bit results take two draws.

### SmallFast32

[Bob Jenkins' 32-bit generator](https://burtleburtle.net/bob/rand/smallprng.html). It has no guaranteed period, but Jenkins checked that every 32-bit seed runs at least 2<sup>20</sup> draws without repeating, and the expected period is about 2<sup>126</sup>. Jenkins' seeding only takes 32 bits, so it can reach only about 4 billion of the engine's starting states. To give every 64-bit seed its own start, this library spreads the upper 32 bits of larger seeds across the state; seeds that fit in 32 bits still get Jenkins' exact sequences. Jenkins' check doesn't cover those larger seeds, but a short cycle is just as unlikely for them: with 128 bits of state, any starting state has the same negligible odds described in [Guaranteed and expected periods](#guaranteed-and-expected-periods).

### Mx3

An example of how little an engine needs: a counter, hashed on every draw with Jon Maiga's [mx3](https://github.com/jonmaiga/mx3), the same mixer that `from_text` uses. The design follows Maiga's own `mx3::random`. For everyday use, pick `Sirius64`, which has the same strengths and has also been tested independently.

Like `Sirius64`, it has 8 bytes of state, an exact period of 2<sup>64</sup> and an instant `discard(n)`, and every seed is a position on the same cycle.

Every 64-bit value appears exactly once per period, so a full 64-bit draw never repeats. Truly random draws would now and then: SmokeRand's 64-bit collision test expects 24 repeats in 3 TiB, and this engine never gives one. It doesn't affect dice, floats or anything else that uses part of a draw, and it's handy if you want unique 64-bit IDs from a single generator.

The mixer also has to cope with the seeds people choose, such as 0, 1, 2 or an ID shifted into the upper bits. I tested it with a counter whose bits I rotated, reversed and flipped, in 256 combinations, an idea from Pelle Evensen's [RRC test](https://mostlymangling.blogspot.com/2019/01/better-stronger-mixer-and-test-procedure.html). All 256 passed PractRand to 2<sup>32</sup> bytes. MurmurHash3's mixer, which I ran for comparison, failed all 256 within 2<sup>24</sup> bytes.

### Sirius64

[Matteo Zapparoli's generator](https://github.com/matteo65/Sirius64). The state is a single Weyl counter, and every seed is a position on the same 2<sup>64</sup>-long cycle. That makes the period exact and `discard(n)` instant. Seeds are mixed first, so even nearby seeds start at unrelated positions, and two generators are unlikely to overlap. With 8 bytes of state it is, with `Mx3`, the smallest 64-bit engine here. Some 64-bit values never occur, but SmokeRand's [collision test](https://github.com/alvoskov/SmokeRand/blob/main/docs/results.md#64-bit-collision-test-results) over 173 TiB found as many repeated values as truly random draws would give (the [birthday problem](https://en.wikipedia.org/wiki/Birthday_problem)). The designer also reports no failures in TestU01's BigCrush.

### RomuDuoJr

[Mark Overton's generator](https://arxiv.org/abs/2002.11331), the fastest of the Romu family. Its period has no guarantee, but with 128 bits of state, the chance of a seed landing on a short cycle is negligible. Overton estimates its *capacity*, the amount of output before statistical flaws become detectable, at 2<sup>51</sup> bytes or more. That is the lowest in the Romu family, and still days of output at full speed. The seeding comes from [Rhet Butler](https://github.com/Almightygir/rhet_RNG/blob/main/xromu2jr.h). Worried that some seed might land on a short cycle, he checked by brute force that no 32-bit seed repeats within its first 2<sup>24</sup> bytes (about 2 million draws), and no 16-bit seed within its first 2<sup>36</sup> bytes (about 8.6 billion draws).

Butler's [PRNG Battle Royale](https://web.archive.org/web/20220704174727/https://rhet.dev/wheel/rng-battle-royale-47-prngs-9-consoles/) (2020) benchmarked 47 generators on nine game consoles: Nintendo Switch, PlayStation 4, 4 Pro and 5, Xbox One, One X and Series X, and Stadia. He was looking for the one generator for game development: statistically sound, fast on average, and with the best worst case across every console and test. RomuDuoJr won. My own [benchmarks](../README.md#performance-benchmarks) agree; it only gets outrun on very narrow platforms.

### QuarkBurst64

[William Stafford Parsons' generator](https://github.com/eightomic/quarkburst), earlier published as [GhostScramble](https://web.archive.org/web/20260531035702/https://github.com/williamstaffordparsons/ghostscramble/blob/master/ghostscramble.c). Part of its state is a counter, which guarantees a period of at least 2<sup>64</sup>; the rest is chaotic. The designer reports passing PractRand to 16 TiB and BigCrush, and SmokeRand confirms its PractRand result independently.

### Konadare192

[Pelle Evensen's](https://mostlymangling.blogspot.com/) generator. Like `QuarkBurst64`, a counter in its state guarantees a period of at least 2<sup>64</sup>. The designer's results are not public; SmokeRand's are.

### SmallFast64

[Bob Jenkins' 64-bit generator](https://burtleburtle.net/bob/rand/smallprng.html), using the three [rotations](https://en.wikipedia.org/wiki/Circular_shift) (7, 13, 37) that Jenkins recommends. O'Neill tested a 64-bit version to 2<sup>46</sup> bytes without failures, but her post doesn't say which rotations it used, so I can't claim that result for this engine. My own run found no failures to 2<sup>42</sup> bytes with these rotations. With 32 bytes of chaotic state, short cycles are not a concern.

### Xoshiro256SS

David Blackman and Sebastiano Vigna's [xoshiro256\*\*](https://prng.di.unimi.it/). Its period is proven, and it is [equidistributed](https://en.wikipedia.org/wiki/Equidistributed_sequence) in four dimensions: every run of four consecutive outputs appears exactly once per period, except all zeros. O'Neill [showed](https://www.pcg-random.org/posts/a-quick-look-at-xoshiro256.html) that multiplying its output by certain constants exposes patterns, which matters for researchers more than for games. `jump()` skips 2<sup>128</sup> draws at once, so you can split the period into 2<sup>128</sup> sequences that don't overlap.

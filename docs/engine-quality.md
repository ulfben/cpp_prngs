# Engine quality: what the numbers mean

This page explains the words people use when they compare random number generators, what I learned from testing the ones in this library, and when any of it matters in a game.

- [Part 1](#part-1-the-basics) covers the basics: seed, state, period and statistical tests.
- [Part 2](#part-2-what-i-learned-from-testing-the-engines) is what I learned, and [which engine to choose](#so-which-engine-should-i-use).
- [Part 3](#part-3-meet-the-engines) presents the engines one by one.
- The [technical appendix](#technical-appendix-results-and-methods) has the exact results, methods and sources, for those who want to check my work.

I use as little math as possible. Powers of two (2<sup>32</sup>, 2<sup>64</sup>) are the one thing you can't avoid, so here is a feel for them:

| Amount | Roughly | At a billion draws per second |
|-------:|--------:|------------------------------:|
| 2<sup>32</sup> | 4.3 billion | 4 seconds |
| 2<sup>48</sup> | 281 trillion | 3 days |
| 2<sup>64</sup> | 18 quintillion | 585 years |
| 2<sup>128</sup> | 3.4 × 10<sup>38</sup> | far longer than the age of the universe |

Imagine a game that draws 100 random numbers per frame, at 60 frames per second. That is **6,000 random numbers every second**, for as long as the game runs. That's... a game that's busy doing something silly, like picking a random direction for every single particle it spawns. But even at this insane rate, the game would need about 200 hours to draw 2<sup>32</sup> numbers.

## Part 1: the basics

### Seed and state

A [pseudo-random number generator](https://en.wikipedia.org/wiki/Pseudorandom_number_generator) (PRNG) is a small machine that keeps a few numbers in memory, its **state**. Every draw does two things: it scrambles the state into a new state, and it turns the state into an output. That is all. The same state always produces the same sequence after it, which is why a replay or a procedural level can be rebuilt exactly.

The **[seed](https://en.wikipedia.org/wiki/Random_seed)** is the number you start from. Each engine has a seeding routine that turns your seed into a starting state. Seed and state are often different sizes: every engine here takes a 64-bit seed (8 bytes), but the state ranges from 6 bytes (`Mwc8`) to 32 bytes (`Xoshiro256SS`). An engine with less state than the seed must fold the seed down, so some different seeds necessarily lead to the same state. An engine with more state than the seed can only reach a small part of its possible states from a seed; that is fine, as long as the routine spreads the seeds out well.

**Advanced use**: If you really want to explore the full 256-bit state space of `Xoshiro256SS`, you can! All engines expose their internal state through `get_state()` and `from_state()`. The 64-bit seed is just a convenient (and fully sensible!) way to get started.

### Period: when the sequence repeats

The state is a fixed number of bits, so there is a limited number of states. Sooner or later the generator returns to a state it has been in before (the [pigeonhole principle](https://en.wikipedia.org/wiki/Pigeonhole_principle)), and from then on it repeats the same sequence forever. The number of draws before that happens is the **period** or **cycle length**.

Once a generator goes around its cycle, its numbers are no longer random in any useful sense: you get exactly the same sequence again. The period needs to be long enough for what you're doing, but length alone says nothing about quality: a simple counter can have an enormous period and is useless as a random source.

#### Guaranteed and expected periods

Generators come in two kinds when it comes to their period.

**Some have a proven period.** Their design is simple enough to work out exactly how long the cycle is. `PCG32` repeats after exactly 2<sup>64</sup> draws, `Sirius64` likewise, `Xoshiro256SS` after 2<sup>256</sup> − 1, and `Mwc8` after about 2<sup>46.7</sup>. Every seed gets the full period.

**Others are chaotic.** Their state is mixed in a way nobody can analyze exactly, so the state space breaks into many cycles of different lengths, and nobody can say which cycle a given seed lands on. What [can be estimated](https://www.pcg-random.org/posts/random-invertible-mapping-statistics.html) is the chance of landing on a short one, by assuming that the engine moves between its states like a randomly chosen shuffle would. That is a model of how a well-mixed engine behaves, not a proof about any particular one. By that estimate, with 128 bits of state, the chance that a seed lands on a cycle shorter than 2<sup>56</sup> is about 1 in 2<sup>72</sup>: you could seed a generator a billion times a second for 100,000 years without expecting to see it once. With only 32 bits of state, short cycles are a real risk. That is one reason this library [no longer has `SmallFast8`](#two-bytes-well-spent).

Some chaotic designs also carry a counter in their state, one that adds the same large odd number every draw (in the literature this is known as a [Weyl counter](https://en.wikipedia.org/wiki/Weyl_sequence), made popular in PRNGs by Bernard Widynski's [Middle-Square Weyl Sequence RNG](https://arxiv.org/abs/1704.00358)). The counter can't repeat until it has gone around all of its values, so the whole generator can't either. `QuarkBurst64` and `Konadare192` work this way, which gives them a guaranteed minimum period of 2<sup>64</sup>, with an expected period far longer.

### Statistical tests: "fails after 2<sup>N</sup> bytes"

The period says when the sequence repeats. It doesn't say whether the numbers look random before that. For that, people run test suites such as [PractRand](https://pracrand.sourceforge.net/), [TestU01](https://simul.iro.umontreal.ca/testu01/tu01.html) and [SmokeRand](https://github.com/alvoskov/SmokeRand). They feed the generator's output through hundreds of statistical checks, looking for patterns that truly random data wouldn't have.

PractRand [keeps doubling](https://www.pcg-random.org/posts/how-to-test-with-practrand.html) the amount of data until a check fails, or until whoever runs it gives up. So results are usually written as powers of two, like "fails at 2<sup>28</sup> bytes" (256 [MiB](https://en.wikipedia.org/wiki/Mebibyte)) or "no failures up to 2<sup>45</sup> bytes" (32 [TiB](https://en.wikipedia.org/wiki/Tebibyte)).

A **failure** is strong evidence that the output differs from true randomness in some way. It's evidence rather than proof, because truly random data looks odd now and then too, just by chance. That's why the suites report mildly odd results as "unusual" or "suspicious", and save "fail" for results so extreme that chance is no longer a sensible explanation. If the same check also fails with other seeds, there's little doubt left. A failure does not mean that the sequence repeats, and it doesn't mean a player would notice anything.

**No failures** is a lower bound, often set by how long someone was willing to run the test: 32 TiB takes several days. It doesn't mean there is nothing to find.

The results are counted in bytes, not draws. A 64-bit engine produces 8 bytes per draw, so 32 TiB is about 4.4 trillion draws. An 8-bit engine produces 1 byte per draw, and needs eight times as many draws for the same amount.

Published tests usually run the engine's core step on random starting states. They don't check the seeding routines this library adds, which is why each engine's header explains its seeding.

Results also depend on the version of the test suite, because newer versions add new checks. An engine can fail earlier in a newer version without having changed.

### Output width and bounded draws

An engine's **output width** is how many random bits one draw produces: 8, 16, 32 or 64. It doesn't limit what you can ask for. When you need more bits than one draw gives, [`Random<E>`](../README.md#random-api) combines several draws.

Asking for a number in a range, like `next(6)` for a die, is where many programs go wrong: `rand() % 6` makes some results more likely than others (**[modulo bias](https://www.pcg-random.org/posts/bounded-rands.html)**). `Random<E>` instead throws away the rare draw that would cause bias and draws again ([Lemire's method](https://arxiv.org/abs/1805.10941)), so every result in the range is equally likely. I checked that by counting: for every range up to 65,535 values, I gave `next()` all 65,536 values that 16 random bits can have. Leaving out the draws it throws away, every result came up equally often.

### Independent streams

Games often want several generators that don't influence each other: one for loot, one for weather. That takes two things:

1. **Their sequences shouldn't overlap.** Otherwise, one generator will sooner or later repeat what the other one already said. With a long period and well-spread seeds, that is vanishingly unlikely.
2. **Their sequences shouldn't be correlated.** Two sequences can be completely separate and still be related, for example if one always gives the other's number plus one. Good engines and well-mixed seeds make that unlikely too, but it has to be tested. [Part 2](#a-good-engine-needs-good-seeding) shows what happens when the seeds aren't mixed.

That's why `rnd::seed::from_text("loot")` and `from_text("weather")` [mix the text into unrelated seeds](../README.md#choosing-a-seed), and why most engines mix the seed before using it.

[`PCG32`](https://www.pcg-random.org/) also has a second seed argument, the *stream*, which picks one of 2<sup>63</sup> separate sequences.

Sharing one generator raises a subtler question. Say every enemy rolls two values from the same generator, its type and its item drop. All the types come from every other draw, and all the drops from the draws in between. Are those halves still random on their own? Rhet Butler tested this in his [PRNG Battle Royale](https://web.archive.org/web/20220704174727/https://rhet.dev/wheel/rng-battle-royale-47-prngs-9-consoles/): he ran PractRand on subsets picked only by position, such as every X<sup>th</sup> draw, or all draws except every X<sup>th</sup>. RomuDuoJr and xoshiro256\*\* passed every subset up to 4 GiB, while some well-known generators failed quickly; `std::mt19937` failed after 1 KiB. If you'd rather not depend on this property, give each kind of roll its own generator.

### Not for security

None of these engines are [cryptographically secure](https://en.wikipedia.org/wiki/Cryptographically_secure_pseudorandom_number_generator). They aren't designed to resist somebody who studies the output to work out the state, and then predicts every number that follows. Use them for games and simulations, not for passwords, tokens, or anything an attacker would want to guess.

## Part 2: what I learned from testing the engines

In December 2026 I put every engine in this library through three suites of statistical tests: PractRand, SmokeRand and TestU01. I wanted to know two things: how well the engines hold up, and whether any of it is something you, as a game developer, need to worry about.

The short answer to the second question is: probably not. But the testing taught me a few things about randomness that are worth knowing, and it made me change the library twice.

### How much randomness does a game need?

Take the example game from the start of this page, which draws 100 numbers per frame, or 6,000 every second. Even at that insane rate, a hundred hours of play uses only about 2 billion numbers.

The tests go much further than that. PractRand examined up to 4 TiB of output from each engine, and all but one got through it without a failure. This is how long the game would have to run, without ever restarting its generator, to use as many numbers:

| Engine | PractRand result | Draws | Non-stop play |
|--------|------------------|------:|--------------:|
| 64-bit engines | no failures in 4 TiB | 550 billion | almost 3 years |
| 32-bit engines | no failures in 4 TiB | 1.1 trillion | almost 6 years |
| `Mwc8` (8 bits) | no failures in 4 TiB, but signs of weakness at the end | 4.4 trillion | about 23 years |
| `SmallFast16` | **fails** at 32 GiB | 17 billion | about a month |

Every engine also passed all four of the SmokeRand batteries I ran, and BigCrush, the largest battery in TestU01.

That doesn't prove the engines are perfect. But for the amount of randomness a typical game uses, these are reassuring results. As you'll see, *how* you use a generator can matter as much as how much you draw from it.

### How little does a PRNG need?

While working on this library, I got curious: what if I took a simple counter and ran its values through a good [hash function](https://en.wikipedia.org/wiki/Hash_function)? How good a PRNG would that be?

Well, here's the entire `next()` function of [`Mx3`](#mx3):

```cpp
constexpr result_type next() noexcept{
    return rnd::seed::mx3(state_++);
}
```

That's it! The state is a 64-bit counter, giving us a guaranteed period of 2<sup>64</sup>, and the hash scrambles each value before we return it.

And this thing passed every test suite I ran, including 4 TiB of PractRand.

Of course, it has some interesting peculiarities...

### Never repeating yourself is a pattern too

`Mx3` gives you every possible 64-bit number exactly once before it starts over. It never hands out a duplicate. That sounds like a strength, but think of rolling a die: if you never rolled the same number twice in a row, you'd soon suspect the die. Real randomness repeats itself now and then. With truly random 64-bit numbers you would expect to see the first duplicate after roughly 5 billion draws (see the [birthday paradox](https://en.wikipedia.org/wiki/Birthday_problem)), so a generator that never produces one is, for that very reason, *less* random.

So why did `Mx3` pass everything I ran? Because general test batteries can miss this. It takes a [specialized test](https://github.com/alvoskov/SmokeRand/blob/main/docs/results.md#64-bit-collision-test-results) that goes through terabytes of output and counts the duplicates. I haven't run that one on `Mx3`, but I don't need to: it can't produce any.

In a game you'd have a hard time noticing. Dice rolls, floats and everything else that uses only a part of each number repeat just as they should. And if what you want is unique IDs, a generator that can't repeat is exactly the right tool (as long as all the IDs come from one generator that you never reseed). Ergo: a flaw in one use case, can be a feature in another.

### Passing one test suite doesn't mean passing them all

`SmallFast16` passes BigCrush, a respected and demanding test suite, yet PractRand finds problems after just 32 GiB, considerably less data than BigCrush examines. The suites look for different kinds of patterns, which is why it's worth running more than one.

When Melissa O'Neill tested this same algorithm in 2018, PractRand found nothing until 128 TiB! The algorithm hasn't changed since then, but PractRand has gained new tests, including `mod3n`, which now catches it at a mere 32 GiB.

Despite this I'm quite comfortable keeping `SmallFast16` in the library. It's intended for small computers like the Arduino and the Arduboy, where drawing 17 billion random numbers would take more than half a year of continuous play, even at 1,000 draws per second. :) 

I was considerably less comfortable with the library's old 8-bit engine...

### Two bytes well spent

The library's old 8-bit engine, `SmallFast8`, failed the tests early, and an unlucky seed could make it start repeating itself within a million draws. I replaced it with `Mwc8`, a different design that needs two more bytes of RAM:

| | Old `SmallFast8` | New `Mwc8` |
|---|---|---|
| State | 4 bytes | 6 bytes |
| PractRand | fails at 4 to 16 MiB | no failures in 4 TiB |
| SmokeRand | passes 1 of 4 batteries | passes all 4 |
| BigCrush | fails 10 of 106 tests | passes all |
| Guaranteed period | none | about 115 trillion draws |
| One draw on an Arduboy | 2.8 µs | 3.3 µs |

Some of that improvement comes from the new design, but I was curious about how much the extra memory mattered. Following Melissa O'Neill's [usual adage: "always test a small one"](https://www.pcg-random.org/posts/bob-jenkins-small-prng-passes-practrand.html), I tried the same design with 4 bytes of state, which failed at about 1 GiB, and with 5 bytes, which failed at about 8 GiB. With 6 bytes I found no failure in 4 TiB!

PractRand was starting to get suspicious of `Mwc8` towards the end of that run, so I suspect we haven't eliminated the weakness so much as pushed it several orders of magnitude further out. That's more than 250,000 times as many draws as `SmallFast8` - not bad for two bytes of RAM!

The [full comparison](#smallfast8-and-mwc8) is in the appendix.


### A good engine needs good seeding

Imagine a world divided into thousands of regions, where each region gets its own generator, seeded with the region's number: 0, 1, 2 and so on. We'd like those regions to look unrelated, even though their seeds are almost identical.

Published tests rarely explore this kind of use. They typically follow one long sequence from a single starting point, so I ran two additional experiments: looking at only the first number from each seed, and letting 256 generators with neighboring seeds take turns.

To my surprise, both `PCG32` and `Sirius64` failed both experiments within 1 MiB! There was nothing wrong with the algorithms themselves; I was handing them their seeds almost untouched. Once I started mixing the seeds, both passed.

There is one remaining failure: if you seed `RomuDuoJr` 134 million times with consecutive integers, drawing exactly one number each time, PractRand can tell that something isn't quite right.

If that describes your game, I'd love to know what you're making. :)

More seriously, if you write or borrow a generator of your own, test it the way you intend to use it. A generator that produces an excellent long sequence doesn't necessarily produce excellent short sequences from neighboring seeds.

### When does quality matter?

For perspective: [Doom (1993)](https://en.wikipedia.org/wiki/Doom_(1993_video_game))  read its random numbers from a [fixed table of 256 bytes](https://github.com/id-Software/DOOM/blob/a77dfb96cb91780ca334d0d4cfd86957558007e0/linuxdoom-1.10/m_random.c#L31-L61), so its sequence repeated every *256 draws*! A single [shotgun blast](https://github.com/id-Software/DOOM/blob/a77dfb96cb91780ca334d0d4cfd86957558007e0/linuxdoom-1.10/p_pspr.c#L669-L688) into a wall consumes 49 random numbers between [damage, pellet spread](https://github.com/id-Software/DOOM/blob/a77dfb96cb91780ca334d0d4cfd86957558007e0/linuxdoom-1.10/p_pspr.c#L626-L640) and [impact effects](https://github.com/id-Software/DOOM/blob/a77dfb96cb91780ca334d0d4cfd86957558007e0/linuxdoom-1.10/p_mobj.c#L812-L831). That's six shotgun blasts to exhaust the entire random number table. In a busy firefight, Doom could "run out of randomness" dozens of times in a matter of seconds. And that game... did alright. :)

A test suite looks at billions of numbers at once, searching for any pattern at all. Your players see a few numbers at a time, through the rules of your game. For loot, damage, particles and enemy decisions, any engine here is more than good enough.

There are, however, a few situations where I'd pay closer attention to my choice of generator:

- **You draw enormous amounts.** Simulating millions of matches to balance your game is closer to what the test suites do than to what a player does.
- **You use many generators for a few draws each.** One per region, tile or enemy, for instance. How you seed them may matter more than which engine you choose. Make sure to use well-mixed seeds.
- **Your draws follow a strict rhythm.** If every enemy takes exactly two numbers, one for its type and one for its loot, you depend on every other number being random by itself. See [Independent streams](#independent-streams).
- **Somebody gains by guessing the next number.** Then you need a cryptographically secure generator, and none of the engines here will do.

### So, which engine should I use?

| Your situation | Start with |
|----------------|------------|
| A desktop or console game | [`RomuDuoJr`](#romuduojr) |
| An Arduino or Arduboy game | [`SmallFast16`](#smallfast16) |
| Every byte of RAM counts | [`Mwc8`](#mwc8) |
| You want to skip ahead, to reach a known point in a replay or a generated world | [`Sirius64`](#sirius64) |
| You want to pick between numbered streams | [`PCG32`](#pcg32) |
| You want sequences that are guaranteed not to overlap | [`Xoshiro256SS`](#xoshiro256ss) and its `jump()` |

On desktop and consoles, quality shouldn't decide which engine you pick. They are all good enough, so choose by speed, memory and the features your game needs. They share one interface, so you can change your mind later.

If you're curious about the individual engines, read on. If you want the exact results, they are in the [technical appendix](#technical-appendix-results-and-methods).

## Part 3: meet the engines

### For desktop and consoles

#### RomuDuoJr

*64-bit output, 16 bytes of state.*

My default for desktop and console games, designed by [Mark Overton](https://arxiv.org/abs/2002.11331) as the fastest of the Romu family.

In 2020, Rhet Butler benchmarked 47 generators on nine game consoles, in a [PRNG Battle Royale](https://web.archive.org/web/20220704174727/https://rhet.dev/wheel/rng-battle-royale-47-prngs-9-consoles/). He was looking for the one generator for game development: statistically sound, fast on average, and with the best worst case across every console and test. RomuDuoJr won. It's among the fastest in my own [desktop benchmarks](../README.md#performance-benchmarks) as well.

Unlike some of the others, it has no guaranteed period. With 128 bits of state, the chance of landing on a short cycle is negligible, and Butler went to some lengths to [check for unlucky seeds](#notes-on-individual-engines).

It's small, fast and well tested. Unless you need a particular feature of another engine, this is where I'd start.

#### Sirius64

*64-bit output, 8 bytes of state.*

[Matteo Zapparoli's generator](https://github.com/matteo65/Sirius64) does a lot with very little: its whole state is one counter. Every seed is a position on the same cycle of 2<sup>64</sup> draws, so the period is exact and `discard(n)` is instant, however far you skip. Pick it when you want to jump straight to a point in a replay or a generated world, or when you keep a great many generators in memory.

The seeds are mixed first, so even nearby seeds start at unrelated positions, and two generators are unlikely to overlap. It has done well in independent tests as well as in mine.

#### PCG32

*32-bit output, 16 bytes of state.*

[Melissa O'Neill's generator](https://www.pcg-random.org/) stands out for its second seed argument, the *stream*, which picks one of 2<sup>63</sup> separate sequences. Like `Sirius64` it can `discard(n)` any number of draws almost instantly.

Its period of 2<sup>64</sup> draws is guaranteed. Each draw gives 32 bits, so a 64-bit result takes two draws.

#### Xoshiro256SS

*64-bit output, 32 bytes of state.*

David Blackman and Sebastiano Vigna's [xoshiro256\*\*](https://prng.di.unimi.it/) comes with the strongest guarantees in the library. Its period is proven to be 2<sup>256</sup> − 1. `jump()` skips 2<sup>128</sup> draws at once, so you can split that period into 2<sup>128</sup> sequences that are guaranteed not to overlap.

Choose it if you want to give different threads or systems sequences that never overlap. The guarantee comes from `jump()`, not from the engine alone: start from one generator, and for each new sequence, copy the latest one and call `jump()` on the copy. Each sequence then has room for 2<sup>128</sup> draws. Generators that you seed separately are only very *unlikely* to overlap.

It's also [equidistributed](https://en.wikipedia.org/wiki/Equidistributed_sequence) in four dimensions: every run of four consecutive outputs appears exactly once per period, except all zeros.

#### QuarkBurst64

*64-bit output, 24 bytes of state.*

[William Stafford Parsons' generator](https://github.com/eightomic/quarkburst), earlier published as [GhostScramble](https://web.archive.org/web/20260531035702/https://github.com/williamstaffordparsons/ghostscramble/blob/master/ghostscramble.c), combines both kinds of design. A part of its state is chaotic, and another part is a counter, which guarantees a period of at least 2<sup>64</sup>. It competes with `RomuDuoJr` for the top spot in my desktop benchmarks, so it's a good choice if you want that speed and a guaranteed period.

#### Konadare192

*64-bit output, 24 bytes of state.*

[Pelle Evensen's](https://mostlymangling.blogspot.com/) generator. It works on the same principle as `QuarkBurst64`: a chaotic part for the randomness, and a counter that guarantees a period of at least 2<sup>64</sup>. It's close behind the fastest engines in my desktop benchmarks.

#### SmallFast64

*64-bit output, 32 bytes of state.*

[Bob Jenkins' generator](https://burtleburtle.net/bob/rand/smallprng.html), in its 64-bit form, using the three [rotations](https://en.wikipedia.org/wiki/Circular_shift) that Jenkins recommends. It's purely chaotic, so nobody can prove how long its cycles are, but with 32 bytes of state short cycles are not a concern.

#### SmallFast32

*32-bit output, 16 bytes of state.*

The 32-bit original of [Jenkins' design](https://burtleburtle.net/bob/rand/smallprng.html), and a good fit where 64-bit arithmetic is slow. Its period isn't guaranteed, but is expected to be about 2<sup>126</sup> draws. Of all the engines here, it's one of those that others have tested the furthest: O'Neill ran it to 128 TiB without a failure.

### For small computers

#### SmallFast16

*16-bit output, 8 bytes of state.*

My default for Arduino and Arduboy games: O'Neill's 16-bit version of [Jenkins' generator](https://burtleburtle.net/bob/rand/smallprng.html), with her [tested constants](https://www.pcg-random.org/posts/bob-jenkins-small-prng-passes-practrand.html). It gives twice as many bits per draw as `Mwc8`, so it needs half as many draws when you want 32 or 64 bits.

It's the one engine here that fails a test within my runs, after [17 billion draws](#passing-one-test-suite-doesnt-mean-passing-them-all). Nobody has published how often its seeds land on short cycles; with 64 bits of state, they should be rare.

#### Mwc8

*8-bit output, 6 bytes of state.*

The smallest engine, for when RAM is scarce, and the cheapest one for single draws and small ranges. It's a [multiply-with-carry](https://www.grc.com/otg/Marsaglia_MWC_Generators.pdf) generator, a design by George Marsaglia that is simple enough to describe in one sentence: multiply the oldest byte of the state by a constant, add what was carried over from last time, and keep the result as the newest byte.

The output mixing comes from Alexey Voskov's [mwc40xxa8](https://github.com/alvoskov/SmokeRand/blob/main/generators/mwc40xxa8.c), which has 5 bytes of state. I added a sixth, which needs a new multiplier, 209.

Despite its size it has a proven period, about 115 trillion draws for every seed, and it holds up far longer than `SmallFast16` in PractRand.

### To learn from

#### Mx3

*64-bit output, 8 bytes of state.*

An example of how little an engine needs: a counter, hashed on every draw with Jon Maiga's [mx3](https://github.com/jonmaiga/mx3), the same mixer that `from_text` uses. The design follows Maiga's own `mx3::random`. If you want to write an engine of your own, [read this one](../include/rnd/engines/mx3.hpp) first.

It has an exact period of 2<sup>64</sup> and an instant `discard(n)`, and every seed is a position on the same cycle. A full 64-bit draw [never repeats](#never-repeating-yourself-is-a-pattern-too) within that period, which is handy if you want unique 64-bit IDs from a single generator that you never reseed. For everyday use, pick `Sirius64`, which has the same strengths and has also been tested independently.

## Technical appendix: results and methods

This is the evidence behind Part 2. You don't need it to use the library.

### All engines compared

PractRand results are in bytes of output. "No failures to" means the test stopped there, not that the engine failed after. For reference, 2<sup>32</sup> bytes is 4 GiB, 2<sup>35</sup> is 32 GiB, 2<sup>42</sup> is 4 TiB and 2<sup>47</sup> is 128 TiB.

| Engine | Output | State | Period | Published PractRand results | My PractRand results<sup>*</sup> |
|--------|-------:|------:|--------|------------------------|------------------------|
| [`Mwc8`](../include/rnd/engines/mwc8.hpp) | 8 bits | 6 bytes | about 2<sup>46.7</sup>, guaranteed | none for this version | no failures to 2<sup>42</sup>, but [close](#smallfast8-and-mwc8) |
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

**Why my number for `SmallFast16` is lower.** O'Neill tested it in 2018 with PractRand 0.93. I used 0.96. The check that catches it, `mod3n`, was added in 0.94, so her run couldn't see what mine does. The engine is the same, and so are the constants.

**Skipping ahead.** `Sirius64`, `PCG32` and `Mx3` can `discard(n)` any number of draws almost instantly. `Xoshiro256SS` has `jump()`, which skips 2<sup>128</sup> draws. The others step through every draw.

### How I tested

In December 2026 I ran every engine through the suites below, using this library's own code and seeding.

**PractRand 0.96.** I used 10 seeds for `SmallFast16`, two for `Mwc8`, both to 2<sup>42</sup> bytes, and one for `Mx3`. The other eight got two each: one to 2<sup>40</sup> bytes and one to 2<sup>42</sup>. `SmallFast16` failed at 2<sup>35</sup> bytes with all 10 seeds.

**SmokeRand.** I ran the four main [SmokeRand](https://github.com/alvoskov/SmokeRand) batteries: `express`, `brief`, `default` and `full`. SmokeRand picks its own random seeds. All engines passed all four batteries.

**BigCrush.** I ran every engine once through [TestU01](https://simul.iro.umontreal.ca/testu01/tu01.html)'s largest battery. BigCrush is a fixed set of 106 tests that reads about 2<sup>40</sup> bytes and gives 160 results per engine. No engine failed. Four of the 1,760 results looked slightly odd, about as many as chance alone should give. I ran those four tests again with two new seeds each, and none of the odd results came back.

**Neighboring seeds.** I ran PractRand on seeds 0, 1, 2 and so on, in two ways: only the first draw from each seed, and 256 generators taking turns. All engines pass both to 2<sup>36</sup> bytes, with one exception: on first draws, `RomuDuoJr` fails at 2<sup>30</sup> bytes, which is 134 million generators. `PCG32` with neighboring streams also passes both. Before I [mixed their seeds](https://github.com/ulfben/cpp_prngs/pull/33), `PCG32` and `Sirius64` failed both at 2<sup>20</sup> bytes.

**The Mx3 mixer.** The [mx3](https://github.com/jonmaiga/mx3) mixer also has to cope with the seeds people choose, such as 0, 1, 2 or an ID shifted into the upper bits. I tested it with a counter whose bits I rotated, reversed and flipped, in 256 combinations, an idea from Pelle Evensen's [RRC test](https://mostlymangling.blogspot.com/2019/01/better-stronger-mixer-and-test-procedure.html). All 256 passed PractRand to 2<sup>32</sup> bytes. MurmurHash3's mixer, which I ran for comparison, failed all 256 within 2<sup>24</sup> bytes.

### SmallFast8 and Mwc8

Until December 2026 the library's 8-bit engine was `SmallFast8`, [O'Neill's 8-bit version](https://www.pcg-random.org/posts/bob-jenkins-small-prng-passes-practrand.html) of Jenkins' generator.

| | `SmallFast8` | `Mwc8` |
|---|---|---|
| State | 4 bytes | 6 bytes |
| PractRand 0.96 | fails at 2<sup>22</sup>–2<sup>24</sup> bytes, 20 seeds | no failures to 2<sup>42</sup>, 2 seeds |
| SmokeRand | passes 1 of 4 batteries | passes all 4 |
| BigCrush | fails 10 of 106 tests | passes all |
| Period | about 1 seed in 13,000 repeats within a million draws | 115 trillion draws for every seed |
| One draw on an Arduboy | 2.8 µs | 3.3 µs |
| `next(100)` on an Arduboy | 8.5 µs | 9.5 µs |
| Seeding and one draw on an Arduboy | 68 µs | 109 µs |

Two bytes of RAM and up to a microsecond per draw buy a generator that lasts at least 250,000 times longer in PractRand. A sketch also gets about 500 bytes larger, unless it already uses `rnd::seed::from_text`, which needs the same seed mixer.

**Smaller versions.** The same design with 4 bytes of state failed at about 2<sup>30</sup> bytes, with all four seeds I tried. With 5 bytes it failed at 2<sup>33</sup>, with one seed. Voskov reports that PractRand fails his own 5-byte mwc40xxa8 at 2<sup>34</sup>.

**The period of `Mwc8`.** The state steps through the numbers below a prime, 209 × 2<sup>40</sup> − 1, and every seed gets half of them, about 115 trillion draws. Two states would never change; no seed leads to them.

**Signs of weakness.** Neither `Mwc8` seed failed by 2<sup>42</sup> bytes. But at that point the same check (`DC6-9x1Bytes-1`) was "very suspicious" for both, so this is a real weakness and not bad luck. I expect a failure not far beyond. Up to 2<sup>40</sup> bytes there was nothing to report for either seed.

### Notes on individual engines

- **`RomuDuoJr`:** Overton estimates its *capacity*, the amount of output before statistical flaws become detectable, at 2<sup>51</sup> bytes or more. That is the lowest in the Romu family, and still days of output at full speed. The seeding comes from [Rhet Butler](https://github.com/Almightygir/rhet_RNG/blob/main/xromu2jr.h). Worried that some seed might land on a short cycle, he checked by brute force that no 32-bit seed repeats within its first 2<sup>24</sup> bytes (about 2 million draws), and no 16-bit seed within its first 2<sup>36</sup> bytes (about 8.6 billion draws). His consoles were Nintendo Switch, PlayStation 4, 4 Pro and 5, Xbox One, One X and Series X, and Stadia.
- **`Sirius64`:** some 64-bit values never occur, but SmokeRand's [collision test](https://github.com/alvoskov/SmokeRand/blob/main/docs/results.md#64-bit-collision-test-results) over 173 TiB found as many repeated values as truly random draws would give (the [birthday problem](https://en.wikipedia.org/wiki/Birthday_problem)). The designer also reports no failures in BigCrush.
- **`PCG32`:** the period and the 2<sup>63</sup> streams are proven. The designer's test ran to 2<sup>45</sup> bytes without a failure; an independent PractRand run, reported with SmokeRand's results, failed at 2<sup>46</sup> bytes (64 TiB). Both are far past anything a game draws.
- **`Xoshiro256SS`:** O'Neill [showed](https://www.pcg-random.org/posts/a-quick-look-at-xoshiro256.html) that multiplying its output by certain constants exposes patterns, which matters for researchers more than for games.
- **`QuarkBurst64`:** the designer reports passing PractRand to 16 TiB and BigCrush, and SmokeRand confirms its PractRand result independently.
- **`Konadare192`:** the designer's results are not public; SmokeRand's are.
- **`SmallFast64`:** uses the rotations 7, 13 and 37. O'Neill tested a 64-bit version to 2<sup>46</sup> bytes without failures, but her post doesn't say which rotations it used, so I can't claim that result for this engine. My own run found no failures to 2<sup>42</sup> bytes with these rotations.
- **`SmallFast32`:** Jenkins checked that every 32-bit seed runs at least 2<sup>20</sup> draws without repeating. Jenkins' seeding only takes 32 bits, so it can reach only about 4 billion of the engine's starting states. To give every 64-bit seed its own start, this library spreads the upper 32 bits of larger seeds across the state; seeds that fit in 32 bits still get Jenkins' exact sequences. Jenkins' check doesn't cover those larger seeds, but with 128 bits of state the odds of a short cycle are as negligible for them as [for any other starting state](#guaranteed-and-expected-periods).
- **`Mx3`:** I haven't run SmokeRand's 64-bit [collision test](https://github.com/alvoskov/SmokeRand/blob/main/docs/results.md#64-bit-collision-test-results) on it, but it would fail. SplitMix64, which is also a counter run through a mixer that never gives the same result twice, fails after 6 TiB: the test expects 24 repeated values by then and finds none.

### Sources

1. Melissa O'Neill, [Bob Jenkins's Small PRNG Passes PractRand](https://www.pcg-random.org/posts/bob-jenkins-small-prng-passes-practrand.html) (2018).
2. Melissa O'Neill, [PCG Passes PractRand](https://www.pcg-random.org/posts/pcg-passes-practrand.html) (2017).
3. Alexey Voskov, [SmokeRand results](https://github.com/alvoskov/SmokeRand/blob/main/docs/results.md). SmokeRand also runs its own battery of tests; every engine in the table that SmokeRand covers passes all of them.
4. Mark Overton, [Romu: Fast Nonlinear Pseudo-Random Number Generators Providing High Quality](https://arxiv.org/abs/2002.11331) (2020).
5. Jon Maiga, [mx3](https://github.com/jonmaiga/mx3#quality), for the same design: `mx3::random`.

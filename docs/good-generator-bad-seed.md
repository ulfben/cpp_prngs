# Good generator, bad seed

In December 2026 I tested every random number generator in [my library](https://github.com/ulfben/cpp_prngs/) harder than any game ever will. Two of them sailed through a terabyte of output, which is about 137 billion 64-bit numbers. A game drawing 6,000 numbers every second would need almost nine months to use that many.

Then I asked the same two generators a different question, and both failed within the first megabyte.

There was nothing wrong with the generators. I had been testing them one way, and games use them in another.

## The question the tests don't ask

A pseudorandom number generator is a small machine with some numbers inside, its *state*. Every time you draw, it stirs the state and hands you a number. The *seed* is the number you give it at the start: the same seed gives the same sequence, which is how a game can rebuild a whole world from one number.

To find out if the output looks random, you hand it to a test suite such as [PractRand](https://pracrand.sourceforge.net/). It runs hundreds of statistical checks, then doubles the amount of data and runs them again, until a check fails or you run out of patience. That's why results are usually written as powers of two: "fails at 2<sup>30</sup> bytes" means that one gibibyte was enough to spot a pattern.

Published results usually come from *one* generator producing *one* very long sequence. That's a good test, and a generator that fails it early deserves suspicion.

But picture a game with a world made of regions, where each region gets its own generator, seeded with the region's number: 0, 1, 2 and so on. Each one decides where the trees go and what's in the chest, and is then thrown away. There is no long sequence. There are thousands of very short ones, and their seeds are almost identical.

So I tested that instead, in two ways:

- **First draws:** create a generator with seed 0 and draw one number, then seed 1, then seed 2, and so on. PractRand gets all those first numbers as if they were one sequence.
- **Taking turns:** create 256 generators with seeds 0 to 255 and let them draw one number each, round and round.

`PCG32` and `Sirius64` failed both, within 1 MiB. For first draws that's 262,144 generators at most for `PCG32`, and half as many for `Sirius64`.

The fault was mine. I had put the seeds into the state almost untouched, so generators with nearby seeds started in nearly the same place. A good generator drifts away from its neighbors eventually, but if you only draw a few numbers, "eventually" is too late.

## Mixing the seed

The cure is well known: run the seed through a *mixer* first. A mixer is a function that takes one number and returns another that looks unrelated. Feed it 1 and 2, and a good mixer gives you two results with nothing visibly in common.

I gave `Sirius64` the popular mixer from [SplitMix64](https://prng.di.unimi.it/splitmix64.c). For `PCG32` I used a variant of [mx3](https://github.com/jonmaiga/mx3), by Jon Maiga. Both engines now passed, and I could have stopped there.

There was just one little thing. Mixers of this kind multiply by a large constant, and mine was 1111111111111111111. I had picked it for fun.

It did remarkably well! Fed a plain counter, 0, 1, 2, 3…, the mixer passed 4 TiB of PractRand without a hint of trouble. That's over 500 billion inputs.

But seeds aren't always a plain counter. You might put a level number in the upper bits and an ID in the lower ones, or count downwards, or count in steps of 4,096. In 2019, Pelle Evensen [published a test](https://mostlymangling.blogspot.com/2019/01/better-stronger-mixer-and-test-procedure.html) for just that. Take a counter, and **r**otate its bits, **r**everse them or flip them all (the **c**omplement). That gives 256 versions of the same simple counter. A mixer should cope with every one, because to a mixer they ought to be equally boring.

My fun constant failed 32 of the 256, the worst one after about 4 million inputs. With Maiga's original constant, none failed. So much for fun.

### A blind spot

Even a demanding test only finds what it looks for. In 2026, Sophie Swett [showed](https://sophieswett.blogspot.com/2026/07/mixers-xsmtest-program-and-shift.html) that mx3 and many similar mixers share a quirk: double the input, and sometimes the output is simply the old output shifted one step to the left. I could reproduce it for about 1 in 32 random inputs, as long as the top bit wasn't set. Evensen's test can't see this, because it looks at each of the 256 versions by itself and never compares them.

Luckily the cure is a single addition: add a constant to the input before mixing. In my test of 20 million random inputs, the number of related pairs went from 313,715 to zero. The result is my library's own mixer, `rnd::seed::mix`, and it still passes all 256 patterns, at 4 GiB each.

## Testing the classics

By now I had a good test and a fast computer, so I pointed it at the mixers everybody uses. Each got the same 256 patterns, up to 4 GiB per pattern, or about 537 million inputs.

| Mixer | Patterns failed | First failure after | Last failure after |
|---|---:|---:|---:|
| MurmurHash3's finalizer | 256 of 256 | 2,048 inputs | 65,536 inputs |
| SplitMix64's mixer | 256 of 256 | 8,192 inputs | 4.2 million inputs |
| `rnd::seed::mix` | none | – | – |

These are not obscure functions. Variations of them sit in hash tables, games and standard libraries all over the world. So why aren't more people upset?

Because they were built for other jobs. MurmurHash3's finalizer is the last step of a hash function, and was made to be quick. SplitMix64 is a *generator*, and it never feeds its mixer 0, 1, 2. It feeds it a counter that takes enormous steps, which gives the mixer far more to work with. As a generator it does well. I took a part out of a working machine, and tested it on something it was never promised to do.

Then I tested the engines themselves, seeded with the same 256 patterns, drawing one number from each generator. Nine of the library's eleven engines passed everything. Two didn't:

| Engine | Patterns failed | First failure after | Last failure after |
|---|---:|---:|---:|
| `RomuDuoJr` | 256 of 256 | 2,048 generators | 268 million generators |
| `Xoshiro256SS` | 21 of 256 | 34 million generators | 537 million generators |

`RomuDuoJr` is the engine I recommend for desktop games, so that one mattered to me.

Its seeding came from Rhet Butler, who picked Mark Overton's RomuDuoJr as the winner of his [PRNG Battle Royale](https://web.archive.org/web/20220704174727/https://rhet.dev/wheel/rng-battle-royale-47-prngs-9-consoles/), after testing 47 generators on nine game consoles. Butler did more homework on seeding than most. The checks he published were for *short cycles*: he went through every 32-bit seed to make sure none of them soon starts repeating itself. That's a question about each generator on its own. Mine was about how generators relate to each other, and his seeding even passes half of that: 256 neighbors taking turns look fine for as long as I tested, 64 GiB.

## So what does a failure mean?

Less than it sounds.

Look at `Xoshiro256SS` again. It seeds itself with SplitMix64, as its authors recommend, and SplitMix64's mixer just failed every single pattern. Yet the engine failed only 21, and none of them before 34 million generators. With ordinary seeds, 0, 1, 2 and so on, it passes 8.6 billion generators. `Sirius64` and `QuarkBurst64` also use SplitMix64, and they pass everything. An engine scrambles the seed further before you see a number, and that can hide a lot.

So a weak mixer doesn't have to mean a weak generator. You have to test the whole machine.

And `RomuDuoJr`? With seeds 0, 1, 2…, it took PractRand 134 million generators to notice anything. Create one every frame, at 60 frames per second, and you'd get there after 26 days.

But say your game has several random worlds, and every region in them gets its own generator. Both the world and the region have a number, and there's room for both in a 64-bit seed:

```cpp
const uint64_t seed = (uint64_t{region} << 32) | world;
```

I tried that with five different worlds, and now PractRand needed 131,072 regions at most, and for world 0 only 8,192. A map of 256 × 256 regions has 65,536. Swap the two halves, and it found nothing in 67 million regions. It's the same two numbers, and nothing in the code tells you that one order is better than the other.

Would you notice while playing? No. I rolled one die in each region, for 60,000 regions in each of eight worlds, and neighbors matched as often as dice should, whichever order I used.

With odd enough seeds, though, you can see it without a test suite. I put an ID in the top 16 bits of the seed, left the rest at zero, created 60,000 generators and rolled one die with each. Two neighbors should match one time in six, or 16.7%. They matched 31.1% of the time.

But that's a seed I built to cause trouble. I also tried seeds that a game might really use: cell numbers, packed coordinates, small structs and even the bits of a `double`. The matches landed between 16.6 and 16.9%. When I looked more closely at one row of cells at a time, some kinds of seeds gave more uneven rows than chance would explain. Statistics can tell. Your players can't.

So no, a failure here doesn't mean your game is broken. It means that the seeds you choose can leave a trace in the numbers you get. And I'd rather you never had to wonder which seeds are safe, or which half to put the region in.

## The fix that was too big

The obvious fix was to run the seed through `rnd::seed::mix` first, and then let Butler's steps do their thing. It worked: no failures in any of the 256 patterns.

It also made a small Arduino sketch 280 bytes larger. On a desktop nobody would ever know. On an Arduino Leonardo, with 28 KB for the entire game, 280 bytes is room for eight black-and-white sprites of 16 × 16 pixels. That's a steep price for a problem that hardly anyone will have.

Mixers are expensive on such a small chip. It works with 8 bits at a time, so every 64-bit multiplication and shift turns into a long list of instructions.

## Letting the engine do the work

But there was already a machine for scrambling 64-bit numbers in that sketch: the engine itself. So why not put the seed in the state, and take a few steps before handing out the first number?

It's an old trick. Bob Jenkins' generators throw away their first 20 numbers, and Butler noted that with a simpler version of his seeding, the first 12 or so were bad.

On its own, it wasn't nearly enough. I tried six patterns, and after 16 steps all of them still failed, within about half a million generators. Every extra step helped only a little.

My best explanation is the multiplication. When you multiply two numbers, each digit can affect the digits to its left, but never those to its right. Try it on paper! `RomuDuoJr` rotates its bits to make up for that, but it takes many rounds before every bit has touched every other.

What if I gave it a push? Before each step, I fold the upper half of the number down over the lower half:

```cpp
explicit constexpr RomuDuoJr(seed_type seed) noexcept
   : x(0x9E3779B97F4A7C15ULL), y(seed){
   for(uint8_t i = 0; i < 6; ++i){
      y ^= y >> 32;
      next();
   }
}
```

Shifting by 32 is cheap even on an 8-bit chip, since it only moves whole bytes. And it changed everything. Three or four steps still failed. Five passed all 256 patterns, to 4 GiB each.

I settled on six, one more than I needed. Eight would have been the safe choice, and no bigger, but every step takes time, and I found nothing that eight did better. With six steps, both the first and the second draw pass all 256 patterns to 4 GiB. With seeds 0, 1, 2… they pass to 64 GiB, or 8.6 billion generators for the first draw. The first two draws together, and generators taking turns, also pass to 64 GiB.

The worlds and regions pass too, whichever half you put them in.

So what does it weigh? Here it is next to the random numbers that every Arduino sketch can already use:

| What the sketch uses | Flash added | RAM added |
|---|---:|---:|
| `SmallFast16` | 474 bytes | 8 bytes |
| C `rand()` | 516 bytes | 4 bytes |
| Arduino `random()` | 666 bytes | 4 bytes |
| `RomuDuoJr`, six steps with a push | **1,330 bytes** | 16 bytes |
| `RomuDuoJr`, Butler's seeding | 1,382 bytes | 16 bytes |
| `RomuDuoJr`, `seed::mix` then Butler's | 1,662 bytes | 16 bytes |

Each row is what the generator adds to an otherwise empty Arduino Leonardo sketch that seeds it at runtime and rolls 0–99 four times. The obvious fix added more than half of what `rand()` costs in total. The new seeding is 52 bytes *smaller* than the one it replaces. Sizes depend on the sketch, though: in two others I tried, it saved 92 bytes in one and cost 24 in the other.

`RomuDuoJr` was never the small option. If flash is tight, use `SmallFast16`: it takes less than `rand()` does here, and it's [about seven times faster](../README.md#random-numbers-on-arduino-avr) at rolling 0–99. But a better seeding shouldn't make a big engine bigger, and this one barely changes its size.

There is a price, and it's time. Creating a generator and drawing one number from it takes 342 µs on the Leonardo, up from 156. With eight steps it would have been 441. On my desktop it went from about 1 nanosecond to 3. If you create a generator for every tile on an Arduino, you'll want to know that. If you create one when the game starts, you'll never notice. Drawing numbers is exactly as fast as before.

### Can two seeds collide?

There's one more thing I want from a seeding routine: two different seeds should never end up as the same generator. Here you can see that from the code, without testing a single seed.

Every step can be undone. `y ^= y >> 32` leaves the upper half alone, so doing it again restores the lower half. Inside `next()` there's a multiplication by an odd number, a subtraction and a rotation, and with 64-bit integers all three can be reversed. So you could run the whole loop backwards and get your seed back. If two seeds led to the same state, you couldn't.

This doesn't promise that two generators never draw the same number, or that their sequences never overlap. With 128 bits of state, an overlap is extremely unlikely, but that's an argument from odds and not a proof. And it says nothing about quality: doing nothing at all can be undone too. That's what the testing is for.

## Test it the way you use it

What I take with me from all this:

- **A test answers the question you ask.** My generators passed a terabyte and failed a megabyte. Both results were true.
- **Counting 0, 1, 2 is not enough.** My fun constant passed 4 TiB that way, and then tripped over a counter with its bits moved around.
- **Test the whole machine.** A weak part can sit in a strong whole, and the other way around.
- **Be suspicious of your own work first.** Two of the problems in this article were mine, and I'd never have found them by reading the code.
- **Know what a failure means before you panic.** Most of these would never show in a game.

If you write or borrow a generator, try seeding it the way your game will. Create a few million of them, draw one number from each, and see what PractRand has to say. It takes a few minutes, and you might be surprised.

I was.

//Ulf Benjaminsson, January 2027

## Check my claims!

- All tests used PractRand 0.96. The scripts, versions and settings are in [`tests/statistical`](../tests/statistical/README.md), and the results in its [log summary](../tests/statistical/logs/summary.md). The results for Butler's seeding are in [an earlier version](https://github.com/ulfben/cpp_prngs/blob/304ff6f/tests/statistical/logs/summary.md).
- First draws from a 64-bit engine use 8 bytes per generator, so 2<sup>30</sup> bytes is 134 million generators. `PCG32` draws 4 bytes, so 1 MiB is 262,144.
- The mixers and engines got the 256 patterns with PractRand's `-tf 2` setting, as Evensen used, to 2<sup>32</sup> bytes each. PractRand doubles the data between checks, so "failed after" means that it was noticed there, and may have been detectable a little earlier.
- `RomuDuoJr` and `Xoshiro256SS` failed the patterns at 2<sup>14</sup>–2<sup>31</sup> and 2<sup>28</sup>–2<sup>32</sup> bytes, MurmurHash3's finalizer at 2<sup>14</sup>–2<sup>19</sup>, and SplitMix64's mixer at 2<sup>16</sup>–2<sup>25</sup>.
- The early failures of `PCG32` and `Sirius64`, and the change that fixed them, are in [PR #33](https://github.com/ulfben/cpp_prngs/pull/33). The constant I picked for fun went away in [PR #34](https://github.com/ulfben/cpp_prngs/pull/34). In that first test, each pattern got 256 MiB.
- Butler's seeding, and his notes on short cycles and on the first 12 numbers, are in [`xromu2jr.h`](https://github.com/Almightygir/rhet_RNG/blob/main/xromu2jr.h).
- The sketch sizes are from `arduino-cli`, for an Arduino Leonardo with the board package `arduino:avr` 1.8.8. The two other sketches were built for an Uno. The Arduino timings are averages of 2,000 generators on a real board at 16 MHz.
- The desktop timing is from a small loop that creates a generator and draws one number, built with MSVC. When each seed depends on the previous number, so the processor can't work on several generators at once, it went from about 3.4 to 5.6 nanoseconds instead.
- The worlds were numbers 0, 1, 42, 12,345 and 3,735,928,559, tested with `-tf 2` to 2<sup>29</sup> bytes per order. With Butler's seeding and the region in the upper half, they failed at 2<sup>16</sup>–2<sup>20</sup> bytes. For the dice I used eight worlds, and neighbors matched 16.4–17.1% of the time, with either seeding.
- The worlds and regions, the dice, the trials with other numbers of steps, and the 256 patterns for the second draw came from small programs that aren't in the repository.

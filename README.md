
# cpp_prngs

[![Build and test](https://github.com/ulfben/cpp_prngs/actions/workflows/build-and-test.yml/badge.svg)](https://github.com/ulfben/cpp_prngs/actions/workflows/build-and-test.yml)

Small, fast, header-only pseudorandom number generators for C++17 and later, with one convenient API designed for game development.

```cpp
#include <rnd/engines/romuduojr.hpp>
#include <rnd/random.hpp>

rnd::Random<rnd::RomuDuoJr> rng{1234};

int damage = rng.between(10, 20);    // integer in [10, 20)
float accuracy = rng.normalized();   // float in [0, 1)
bool critical = rng.coin_flip(0.1f); // true about 10% of the time
```

The library is a collection of small engines and one frontend, `Random<E>`. Choose any of the ten included engines and use the same interface with all of them.

If you want a random-number generator that is:

* compact (**4–32 bytes of state**) and [fast](https://github.com/ulfben/cpp_prngs#performance-benchmarks)
* at home on 8-bit Arduinos, where the small engines roll 0–99 [about 9 times faster than `random(100)`](#random-numbers-on-arduino-avr)
* deterministic across platforms[^determinism]
* [easy to seed](https://github.com/ulfben/cpp_prngs#seeding)
* [feature-rich](https://github.com/ulfben/cpp_prngs#random-api), with integers, floats, coin flips, weighted draws, random element selection, approximate normal samples, raw bits
* usable at compile time with `constexpr`
* [compatible](https://en.cppreference.com/w/cpp/named_req/UniformRandomBitGenerator) with STL algorithms and distributions such as `std::shuffle`, `std::sample`, and `std::*_distribution`

…go ahead and copy the complete `include/` directory into your project, and go forth and prosper. Let me know if you find bugs or add any cool new features!

[Try it on Compiler Explorer!](https://compiler-explorer.com/z/v65Wd594M)

[^determinism]: Integer operations produce identical results across
    platforms supporting the required fixed-width integer types.
    Floating-point operations additionally require matching numeric
    representations, rounding behavior, and arithmetic semantics.
    Compiler optimizations that alter floating-point semantics
    (such as `-ffast-math`) may affect reproducibility.

---

## Getting Started

cpp_prngs is header-only. Copy the complete `include/` directory into your project, add it to your compiler's include path, and include your chosen engine alongside [`<rnd/random.hpp>`](https://github.com/ulfben/cpp_prngs/blob/main/include/rnd/random.hpp), as shown in the example above. For CMake integration, see [Building and testing](#building-and-testing).

The same C++17 implementation is used on desktop and classic AVR-based Arduino targets; a private compatibility layer selects standard-library facilities or small fallbacks according to what the toolchain provides.

### Arduino AVR

On a classic AVR-based Arduino, include the same header and consider one of the small-output engines:

```cpp
#include <rnd/engines/small_fast16.hpp>
#include <rnd/random.hpp>

rnd::Random<rnd::SmallFast16> rng{1234};

const uint16_t blink_ms = rng.between(uint16_t{100}, uint16_t{500});
const bool turn_left = rng.coin_flip();
```

Rolling 0–99 with `SmallFast16` or `Mwc8` is about 9 times faster than Arduino's `random(100)`, and about 7 times faster than `rand() % 100`. Fixed limits are faster still: `rng.next<100>()` is 12 to 18 times faster than `random(100)`. In my [size test](#random-numbers-on-arduino-avr), `SmallFast16` also added less code to the sketch than `rand()` or `random()`, for 4 more bytes of RAM.

The Arduino AVR core defaults to C++11, so make sure to compile your sketch as C++17. See [Building for Arduino AVR](#building-for-arduino-avr) for a complete Arduino CLI command.

### Weighted draws

Pass a collection of weights to `weighted_index()` when the weights themselves form the lookup table. Each returned index corresponds to the weight at that index:

```cpp
#include <array>

constexpr std::array weights{50u, 30u, 15u, 5u};
const std::size_t tier = rng.weighted_index(weights);
// tier 0 is selected with weight 50, tier 1 with weight 30, and so on.
```

When weights are stored in a collection of objects, pass a projection to `weighted_element()` or `weighted_iterator()`. A pointer to the weight member is often all the projection you need:

```cpp
#include <array>
#include <string_view>

struct LootDrop{
    std::string_view name;
    unsigned weight;
};

constexpr std::array loot_table{
    LootDrop{"potion", 50u},
    LootDrop{"gold", 30u},
    LootDrop{"magic sword", 15u},
    LootDrop{"dragon egg", 5u}
};

const LootDrop& drop = rng.weighted_element(loot_table, &LootDrop::weight);
```

A weight of 0 means the item is never selected. See [Weighted collections](#weighted-collections) for the full rules on weights and projections.

---

## Why another PRNG library?

When generating random numbers for games, the priorities are usually speed, reproducibility, portability, and convenience - not cryptographic security. The C and C++ standard facilities are often an awkward fit for those goals.

The classic C `srand()` / `rand()` interface is explicitly described by the C++ standard as [low-quality, non-portable, and a possible source of data races](https://eel.is/c++draft/rand#c.math.rand). It relies on hidden global state: `srand()` changes the sequence used by `rand()`, and any part of a program can call either function. This makes random behavior hard to isolate and reproduce. Its underlying algorithm is unspecified, so the same seed may produce different results on different platforms. `RAND_MAX` is permitted to be [as low as 32,767](https://web.archive.org/web/20260410163728/https://www.codingnest.com/generating-random-numbers-using-c-standard-library-the-problems/#fn1), and common attempts to turn its output into a useful range - such as `rand() % n` - [are slow](https://github.com/ulfben/cpp_prngs/#bounded-integers) and can introduce [modulo bias](https://web.archive.org/web/20260410163728/https://www.codingnest.com/generating-random-numbers-using-c-standard-library-the-problems/).

C++11 introduced `<random>`, which is much better, but it still has several practical drawbacks for game development:

* **The standard random facilities cannot run at compile time.** Through C++26, engines and distributions in `<random>` are not `constexpr`, so they cannot be used to generate lookup tables, test data, procedural content, or other random-derived values during compilation. [P3791R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p3791r1.html) proposes making the deterministic `<random>` facilities `constexpr` for C++29.

* **Standard distributions are not portable across standard-library implementations.** Given the same engine state, distributions such as `std::normal_distribution` are not required to produce the same sequence of values on different platforms. That means a procedural level, simulation, or replay can diverge between Windows, Linux, consoles, or different compiler libraries even when the seed is identical. See [P2059R0: Make Pseudo-random Numbers Portable](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2020/p2059r0.pdf).

* **Seeding the built-in engines correctly is notoriously difficult.** Supplying enough high-quality seed material is [easy to get wrong](https://www.pcg-random.org/posts/cpp-seeding-surprises.html), and awkward enough to have motivated multiple C++ committee proposals, including [P0205R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2021/p0205r1.html) and [P0347R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2016/p0347r1.html).

The most widely used general-purpose engine in the C++ standard library is probably the Mersenne Twister, [`std::mt19937`](https://eel.is/c++draft/rand.predef). It is a respectable generator, but it requires **624 state words - typically around 2.5 KiB of internal state**. All else being equal, a large state puts more pressure on CPU caches. Modern generators such as [xoshiro256**](https://prng.di.unimi.it/), [PCG](https://www.pcg-random.org/paper.html), and [Romu](https://www.romu-random.org/) require much less state and offer [significantly better performance](https://github.com/ulfben/cpp_prngs/#performance-benchmarks). The engines included here range from **4 bytes of state** for tiny microcontroller-oriented generators to 32 bytes for general-purpose 64-bit generators.

For a deep, game-focused comparison of 47 PRNGs across nine platforms, see Rhet Butler's excellent [RNG Battle Royale (2020)](https://web.archive.org/web/20220704174727/https://rhet.dev/wheel/rng-battle-royale-47-prngs-9-consoles/). It compares the performance, portability, state size, and statistical quality that matter in real-world game development. Several of its top-performing generators - including Romu and SmallFast - are included here.

---

## [Engines](https://github.com/ulfben/cpp_prngs/tree/main/include/rnd/engines)

If you're unsure which engine to choose, start with `RomuDuoJr` on desktop or `SmallFast16` on AVR. For what seed, state, period and test results mean, and what is known about each engine, see [Engine quality](docs/engine-quality.md).

### General-purpose engines

These are the normal choices for desktop applications and other targets with efficient 32- or 64-bit arithmetic. Prefer a 64-bit-output engine on desktop unless you have a reason to choose otherwise.

I ran each of them through a strict randomness test for at least 500 billion draws, and none failed. That is years of non-stop play, so choose by speed and features, not quality.

| Engine | Output | State | Description |
|--------|-------:|------:|-------------|
| [`PCG32`](https://github.com/ulfben/cpp_prngs/blob/main/include/rnd/engines/pcg32.hpp) | 32 bits | 16 bytes | C++ port of [Melissa O’Neill’s minimal PCG32](https://www.pcg-random.org/download.html#minimal-c-implementation). |
| [`SmallFast32`](https://github.com/ulfben/cpp_prngs/blob/main/include/rnd/engines/small_fast32.hpp) | 32 bits | 16 bytes | C++ port of [Bob Jenkins’ 32-bit Small Fast](https://burtleburtle.net/bob/rand/smallprng.html) generator. |
| [`Sirius64`](https://github.com/ulfben/cpp_prngs/blob/main/include/rnd/engines/sirius64.hpp) | 64 bits | 8 bytes | C++ port of [Matteo Zapparoli’s Sirius64](https://github.com/matteo65/Sirius64). All seeds share one 2<sup>64</sup>-long cycle: each 64-bit seed picks its own starting position on it. `discard(n)` takes constant time. |
| [`RomuDuoJr`](https://github.com/ulfben/cpp_prngs/blob/main/include/rnd/engines/romuduojr.hpp) | 64 bits | 16 bytes | C++ port of [Mark Overton’s RomuDuoJr](https://romu-random.org/). Winner of Rhet Butler’s [RNG Battle Royale (2020)](https://web.archive.org/web/20220704174727/https://rhet.dev/wheel/rng-battle-royale-47-prngs-9-consoles/). |
| [`QuarkBurst64`](https://github.com/ulfben/cpp_prngs/blob/main/include/rnd/engines/quarkburst64.hpp) | 64 bits | 24 bytes | C++ port of [Eightomic’s quarkburst1x64](https://github.com/eightomic/quarkburst), previously published as [GhostScramble](https://web.archive.org/web/20260531035702/https://github.com/williamstaffordparsons/ghostscramble/blob/master/ghostscramble.c). |
| [`Konadare192`](https://github.com/ulfben/cpp_prngs/blob/main/include/rnd/engines/konadare192.hpp) | 64 bits | 24 bytes | C++ port of [Pelle Evensen's](https://mostlymangling.blogspot.com/) konadare192px++. |
| [`SmallFast64`](https://github.com/ulfben/cpp_prngs/blob/main/include/rnd/engines/small_fast64.hpp) | 64 bits | 32 bytes | A 64-bit three-rotate [Small Fast](https://burtleburtle.net/bob/rand/smallprng.html) implementation, using rotates (7, 13, 37). |
| [`Xoshiro256SS`](https://github.com/ulfben/cpp_prngs/blob/main/include/rnd/engines/xoshiro256ss.hpp) | 64 bits | 32 bytes | C++ port of David Blackman and Sebastiano Vigna's [xoshiro256\*\* 1.0](https://prng.di.unimi.it/) generator. |

### Small-output engines for microcontrollers

These engines return 8 or 16 bits at a time and use only 6–8 bytes of state. Their narrow arithmetic can be a better fit for small microcontrollers such as AVR-based Arduino boards.

The same test finds a weakness in `SmallFast16` after about 17 billion draws, which is still plenty for most small games. `Mwc8` got through more than 4 trillion without failing.

| Engine | Output | State | Description |
|--------|-------:|------:|------------------------|
| [`Mwc8`](https://github.com/ulfben/cpp_prngs/blob/main/include/rnd/engines/mwc8.hpp) | 8 bits | 6 bytes | The smallest engine here. A [multiply-with-carry](https://www.grc.com/otg/Marsaglia_MWC_Generators.pdf) generator, based on [Alexey Voskov’s mwc40xxa8](https://github.com/alvoskov/SmokeRand/blob/main/generators/mwc40xxa8.c) with one more byte of state. |
| [`SmallFast16`](https://github.com/ulfben/cpp_prngs/blob/main/include/rnd/engines/small_fast16.hpp) | 16 bits | 8 bytes | A useful middle ground when an 8-bit result is too restrictive; uses [O’Neill’s tested 16-bit constants](https://www.pcg-random.org/posts/bob-jenkins-small-prng-passes-practrand.html). |

An engine's output width only describes how many random bits it produces per draw; it does not limit the ranges supported by `Random<E>`. When a wider value is needed, the library automatically combines multiple engine outputs, while small bounds continue to use the narrowest efficient representation. For example, an 8-bit engine can still generate a value from a 32- or 64-bit range, and `bits_as<T>()` can explicitly fill any supported unsigned integer type with random bits.

Each included engine is a small, self-contained random number generator. You can use an engine directly, but it deliberately provides only the basics: seeding, advancing its state, comparing states, and generating random unsigned integers.

For everyday use, wrap an engine in `Random<E>`. It adds bounded numbers, floats, coin flips, random elements, weighted selection, approximate normal samples, and more while letting you swap the underlying engine without changing the rest of your code.

All included engines satisfy the C++20 [`rnd::RandomBitEngine`](https://github.com/ulfben/cpp_prngs/blob/main/include/rnd/concepts.hpp) concept and are compatible with standard C++ facilities such as `std::shuffle` and `std::sample`.

Want to use your own engine? It must provide the interface described by `rnd::RandomBitEngine`, use an 8-, 16-, 32-, or 64-bit unsigned `result_type`, and span that type from zero through its maximum value. For a small example, see [`Mx3`](https://github.com/ulfben/cpp_prngs/blob/main/include/rnd/engines/mx3.hpp): a counter run through a hash function.

---

## Seeding

Every engine takes a single `uint64_t` seed, on every platform. Default construction (`Random<E>()`) is always valid and uses a fixed seed, so it produces the *same* sequence every run.

The same seed gives the same sequence on every platform, and the seed handling is identical for every integer width: `Random<E>{42}`, `Random<E>{uint8_t{42}}` and `rng.seed(42ULL)` all start from the same state.

### Choosing a seed

In game development determinism is often what you want - for procedural generation, tests, or replays. For that, use a fixed number, or turn a name into a seed with `rnd::seed::from_text`:

```cpp
#include <rnd/engines/romuduojr.hpp>
#include <rnd/engines/small_fast32.hpp>
#include <rnd/engines/xoshiro256ss.hpp>
#include <rnd/random.hpp>
#include <rnd/seeding.hpp>

// The same text gives the same seed on every platform, at compile time and at runtime.
constexpr uint64_t world_seed = rnd::seed::from_text("my_game_seed");
rnd::Random<rnd::Xoshiro256SS> world{world_seed};

// One stable generator per subsystem, so changes in one don't shift the others.
rnd::Random<rnd::SmallFast32> loot{rnd::seed::from_text("loot")};
rnd::Random<rnd::SmallFast32> weather{rnd::seed::from_text("weather")};

// A seed phrase typed in by the player (std::string, std::string_view, or a pointer and length).
rnd::Random<rnd::RomuDuoJr> run{rnd::seed::from_text(player_phrase)};
```

`from_text` is a hash ([FNV-1a](http://www.isthe.com/chongo/tech/comp/fnv/) finished with [`mix`](https://github.com/ulfben/cpp_prngs/blob/main/include/rnd/seeding.hpp), based on Jon Maiga's mx3), so similar names like `"level1"` and `"level2"` give well-mixed seeds. It works on AVR too.

When you want a *different* sequence each run, seed from an entropy source instead. `std::random_device` is typically backed by the operating system and [works fine on most platforms](https://codingnest.com/generating-random-numbers-using-c-standard-library-the-problems/):

```cpp
#include <random>

std::random_device entropy;
const uint64_t high = entropy(); // 32 random bits on common implementations
const uint64_t low = entropy();  // 32 more
const uint64_t seed = (high << 32) | low; // 64 bits for the seed

rnd::Random<rnd::Xoshiro256SS> rng{seed}; // store `seed` if you want to replay this run
```

The standard doesn't promise 32 random bits per call, but the common desktop implementations deliver them. `std::random_device` can be slow, and it is unavailable on embedded targets like AVR. There, mix whatever varies between runs (a free-running timer, an unconnected analog pin, the time until the first button press) into the seed. None of these are cryptographically secure, and neither are the engines.

### Narrow engines and what they can't do

A seed can't give an engine more variety than its state can hold. `Mwc8` keeps 6 bytes of state, so it folds the 64-bit seed down to fit: some different seeds must share a starting point. Every seed still gets the same long sequence, about 115 trillion draws before it repeats.

Each engine's header explains how it uses the seed.

---

## Random API

[`rnd/random.hpp`](https://github.com/ulfben/cpp_prngs/blob/main/include/rnd/random.hpp) exposes `rnd::Random<E>` on every supported target. For why it is built the way it is, compared with a compact 52-line alternative, see [Inside `Random<>`](docs/inside-random.md).

### Construction and engine state

| Method | Description |
|--------|-------------|
| `Random<E>()` | Default-constructs the engine `E` with its default seed |
| `Random<E>(seed)` | Constructs by seeding the engine with `seed` |
| `Random<E>(engine)` | Constructs by copying an existing engine instance |
| `operator==(other)` | Returns `true` if two generators have identical state |
| `engine()` / `engine() const` | Enables engine-specific operations and diagnostics; use the engine's `state()` API for portable snapshots. |
| `engine().state()` | Returns the engine's complete public state aggregate for checkpointing or replay. |
| `E::from_state(state)` | Reconstructs an engine from a complete state snapshot, validating its state invariants. |
| `seed()` | Reseeds the engine back to its default state |
| `seed(v)` | Reseeds the engine with value `v` |
| `discard(n)` | Advances the underlying engine by `n` steps |
| `child()` | Derives a deterministic child generator from the parent by consuming enough output to fill one seed; it does not promise independent or non-overlapping streams |

### Portable state snapshots and replay

Every included engine exposes a public aggregate `state_type`, a `state()` snapshot, and a matching `E::from_state(snapshot)` factory. The aggregate contains the complete logical state, so a replay can resume without accessing private engine members:

```cpp
using Engine = rnd::PCG32;
using Rng = rnd::Random<Engine>;

Rng live{123};
live.discard(100);
const Engine::state_type checkpoint = live.engine().state();

// Store checkpoint's numeric fields, then restore it later.
Rng replay{Engine::from_state(checkpoint)};
```

Restoring a state must satisfy the engine's invariants; all-zero states are invalid for the SmallFast engines, `RomuDuoJr`, `Konadare192`, and `Xoshiro256SS`, while `PCG32::state_type::inc` must be odd. `Mwc8` rejects all zeros, a `carry` of 209 or more, and one other state that would never change.

The state fields are:

| Engine | Numeric state fields |
|--------|----------------------|
| `Mwc8` | `x0`, `x1`, `x2`, `x3`, `x4`, `carry` |
| `SmallFast16`, `SmallFast32`, `SmallFast64` | `a`, `b`, `c`, `d` |
| `Sirius64` | `state` |
| `RomuDuoJr` | `x`, `y` |
| `Konadare192`, `QuarkBurst64` | `a`, `b`, `c` |
| `PCG32` | `state`, `inc` |
| `Xoshiro256SS` | `s0`, `s1`, `s2`, `s3` |

### Raw values and bits

| Method | Description |
|--------|-------------|
| `min()` | Returns the engine’s minimum possible value, typically 0 |
| `max()` | Returns the engine’s maximum possible value |
| `next()` / `operator()()` | Returns the next raw engine number in `[min(), max()]`; its width is `result_type` |
| `bits(n)` | Returns `n` random bits in the low bits of `T` at runtime (`1 ≤ n ≤ digits(T)`), drawing from the high bits of one or more engine outputs; `T` defaults to `result_type`[^1] |
| `bits<N, T>()` | Returns `N` random bits in the low bits of `T`; constraints are checked at compile time[^1] |
| `bits_as<T>()` | Returns an unsigned `T` filled with random bits from the underlying engine |
| `fill_bits<T>(buffer, count)` | Efficiently fills `buffer` with raw random `T` values, minimizing engine calls when `T` is narrower than the engine output |

### Integers

| Method | Description |
|--------|-------------|
| `next(I bound)` / `operator()(I bound)` | For a fixed-width integer `I`, signed or unsigned, returns an unbiased `I` in `[0, bound)`; `bound` must be positive. Small bounds on 32- and 64-bit engines use only the top bits of one draw, which keeps them cheap on small CPUs |
| `next<N, T>()` | Returns an integer in `[0, N)` with a compile-time bound and optional result type `T`; returns the same values as `next(N)` and is optimized for power-of-two bounds[^1] |
| `between(I lo, I hi)` | Returns an integer in `[lo, hi)` using the unsigned width of `I`; `between(x, x)` returns `x` |

### Unbiased bounded integers

Turning a random engine value into a smaller range is slightly trickier than it first appears. An 8-bit engine, for example, has 256 possible outputs (`0..255`). If we ask for a value between 0-9 with `next(10)`, those 256 values cannot be divided evenly among 10 results: `256 = 25 * 10 + 6`. A naive mapping therefore makes six results slightly more likely than the other four. This is **range-reduction bias**.

`cpp_prngs` uses [Daniel Lemire's multiply-and-reject method](https://lemire.me/blog/2016/06/30/fast-random-shuffling/). A random value is multiplied by the requested bound; the upper half of that product gives the result in `[0, bound)`, while the lower half tells us whether the draw landed in the small leftover region responsible for the bias. Those few values are rejected and redrawn, giving every possible result equal probability.

Lemire's runtime algorithm is **nearly divisionless**: it first checks whether rejection is even possible, and only then computes the relatively expensive rejection cutoff. [Tony Finch](https://dotat.at/@/2025-03-05-lemire-inline.html) points out a useful specialization when the bound is known at compile time: the cutoff can then be computed during compilation, leaving the generated code division-free. `next<Bound>()` uses this form; power-of-two bounds are simpler still and reduce directly to random bit extraction.


### Floating point

| Method | Description |
|--------|-------------|
| `normalized<F>()` | Returns a floating-point value in `[0.0, 1.0)` using the [IQ float hack](https://iquilezles.org/articles/sfrand/); `F` defaults to `float` |
| `signed_norm<F>()` | Returns a floating-point value in `[-1.0, 1.0)`; `F` defaults to `float` |
| `between(F lo, F hi)` | Returns a floating-point value in `[lo, hi)`; `between(x, x)` returns `x` |

### Probability and distributions

| Method | Description |
|--------|-------------|
| `coin_flip()` | Fair coin flip (`true` approximately 50% of the time) |
| `coin_flip(p)` | Weighted coin (`true` with probability `p`); `p <= 0` is never `true`, `p >= 1` always is |
| `normal_approx(mean, stddev)` | Returns an approximate normal sample via the Irwin–Hall sum-of-12 method; support is roughly six standard deviations on either side of `mean` |

### Collections

| Method | Description |
|--------|-------------|
| `index(collection)` | Returns a random index into a collection; `size_t` collection sizes are supported even with narrow engines |
| `iterator(collection)` | Returns the collection's iterator to a random element |
| `element(collection)` | Returns a reference to a random element |

`iterator(container)` returns the container's native iterator. `iterator(pointer, count)` returns a pointer to the selected element, which serves as the iterator for a pointer-defined range.

### Weighted collections

| Method | Description |
|--------|-------------|
| `weighted_index(weights)` | Returns an index selected proportionally to unsigned weights; zero-weight indices are excluded |
| `weighted_iterator(collection, projection)` | Returns the collection's iterator selected proportionally to weights returned by `projection(element)` |
| `weighted_element(collection, projection)` | Returns a reference selected proportionally to weights returned by `projection(element)` |

The weighted helpers let you pick items with different chances of being selected. Weights should be non-negative fixed-width unsigned integers, such as `{70u, 25u, 5u}`. A weight of 0 means the item will never be selected. At least one weight must be greater than zero, and the checked sum of all weights must fit in `uint64_t`; narrow engines gather enough bits only when the total requires a wider reduction width.

A projection can be a lambda, a pointer to a member function, or a pointer to a data member. It must be `noexcept` and return a fixed-width unsigned integer. Each weighted pick makes two passes: one to add up the total, and another that reads weights until it finds the chosen item. So a projection must return the same weight for an element every time it is read within one call. A projection that computes its weight from changing state (a counter, a timer, another generator) breaks that rule: the pick can then be wrong, and if the second pass finds no item the program stops.

### Invalid input

Every function documents what it needs: a positive bound, a non-empty collection, `lo <= hi`, a valid engine state. Breaking one of these rules stops the program at the faulty call:

- **Debug builds** report it through `assert`, with the reason, file and line.
- **Release builds** (`NDEBUG`) call `abort()`. The library never continues into undefined behaviour, a garbage result, or an endless loop.
- **At compile time**, the call is a compile error.

On AVR, `abort()` disables interrupts and halts the board.

The one rule the library can't always check is a weight projection that returns different weights for the same element within one call; see [Weighted collections](#weighted-collections).

A few inputs that have an obvious meaning are allowed rather than treated as mistakes: `between(x, x)` returns `x`, `coin_flip(p)` accepts any `p`, and a bound or collection size of 1 always gives 0.

### Portability and floating-point details

`random.hpp` uses standard type traits, collection access helpers, and constexpr `std::bit_cast` when the toolchain provides them. Its private compatibility layer also provides a narrow constexpr projection helper for callables, member functions, and data members. On AVR-libc, the layer supplies small fallbacks for the unavailable standard-library facilities.

In C++20 and later, normalized floating-point generation uses constexpr `std::bit_cast`. In C++17 it uses a constexpr arithmetic implementation by default. If you don't need constexpr execution you can define `RND_FAST_FLOAT` to select a runtime `memcpy` bit cast instead; only the floating-point methods lose constexpr evaluation in that mode.

Methods are templates or inline functions, so unused features do not add code to the final program.

[^1]: Although `bits(n)` and `bits<N>()` *can* be used for power-of-two integer ranges, this is not their intended purpose. Prefer `next<N,T>()` instead. It chooses the same fast, unbiased bit-shift specialization, but makes your code clearer and safer.

---

## Performance Benchmarks

The [benchmark suite](benchmarks/) runs in [Compiler Explorer](https://godbolt.org/)'s benchmark pane (GCC 16.2, `-std=c++23 -O2`) and compares the fastest engines with the C and C++ standard-library alternatives in three workloads:

- [Raw engine throughput](https://godbolt.org/z/Trv3efhb6) using `next()`.
- [Bounded integer generation](https://godbolt.org/z/xnsr4qah5) using `Random<E>::next(bound)`.
- [Bounded floating-point generation](https://godbolt.org/z/913hrsKT9) using `Random<E>::between(lo, hi)`.

The results from a real [Arduino AVR](#random-numbers-on-arduino-avr) board are at the end.

On the desktop, every engine shown is about 2 to 15 times faster than the standard-library alternatives, and the bounded benchmarks show that the convenience of `Random<E>` doesn't cost performance. In this setup QuarkBurst64 and RomuDuoJr were the fastest, with Konadare192 and Sirius64 close behind. The order among them can *and does* change with the compiler and CPU: with Clang, Sirius64 falls well behind the others, and on an 8-bit AVR, RomuDuoJr is about 1.5 times as fast as Sirius64. Lower bars are faster.

### Engine throughput

Generating raw random numbers using `next()`:

![Engine throughput benchmark](benchmarks/results/engine-comparison-2026-12.png)

Every engine shown substantially outperforms the standard-library generators in this benchmark.

### Bounded integers

Generating random integers in `[0, bound)` using `Random<E>::next(bound)`:

![Bounded integer benchmark](benchmarks/results/random-bounded-integer-2026-12.png)

### Bounded floating-point values

Generating random floats in `[lo, hi)` using `Random<E>::between(lo, hi)`:

![Bounded floating-point benchmark](benchmarks/results/random-bounded-float-2026-12.png)

### Random numbers on Arduino AVR

On an 8-bit AVR, the C library's `rand()` and Arduino's own `random()` are slow: they do a 32-bit division for every number, and the chip has no divide instruction. Generating random integers in `[0, 100)` on an Arduboy (ATmega32U4, 16 MHz):

![Bounded integers on Arduino AVR](benchmarks/results/avr-bounded-integer-2026-12.png)

| Generator | Random bits per draw | One draw | Per random byte | 0–99, bound known at runtime | 0–99, bound known at compile time | Flash added | RAM added |
|---|---:|---:|---:|---:|---:|---:|---:|
| `Mwc8` | 8 | 3.3 µs | 3.3 µs | 9.5 µs | 5.1 µs | 1,022 B | 6 B |
| `SmallFast16` | 16 | 5.3 µs | 2.6 µs | 9.9 µs | 7.6 µs | 474 B | 8 B |
| `QuarkBurst64` | 64 | 28.1 µs | 3.5 µs | 39.6 µs | 37.7 µs | 1,852 B | 24 B |
| `Konadare192` | 64 | 37.8 µs | 4.7 µs | 49.4 µs | 48.2 µs | 2,256 B | 24 B |
| `SmallFast32` | 32 | 39.4 µs | 9.9 µs | 47.0 µs | 42.3 µs | 1,258 B | 16 B |
| `RomuDuoJr` | 64 | 41.0 µs | 5.1 µs | 53.0 µs | 53.0 µs | 1,330 B | 16 B |
| `SmallFast64` | 64 | 46.8 µs | 5.9 µs | 58.4 µs | 56.1 µs | 1,506 B | 32 B |
| Arduino `random()` | 31 | 51.0 µs | 13.2 µs | 91.4 µs | 90.7 µs | 666 B | 4 B |
| C `rand()` | 15 | 52.2 µs | 27.8 µs | 66.2 µs | 66.0 µs | 516 B | 4 B |
| `Sirius64` | 64 | 61.4 µs | 7.7 µs | 75.0 µs | 73.3 µs | 1,104 B | 8 B |
| `PCG32` | 32 | 66.5 µs | 16.6 µs | 71.9 µs | 70.6 µs | 1,294 B | 16 B |
| `Xoshiro256SS` | 64 | 82.7 µs | 10.3 µs | 94.5 µs | 93.1 µs | 1,876 B | 32 B |
| `Mx3` | 64 | 95.1 µs | 11.9 µs | 106.7 µs | 105.5 µs | 1,186 B | 8 B |

`Mwc8` and `SmallFast16` are about 9 times faster than `random(100)` and 7 times faster than `rand() % 100`. With the bound known at compile time they are 12 to 18 times faster than `random(100)`. A fixed power of two is better still: `next<64>()` on `Mwc8` takes 3.4 µs, about the same as a bare draw, while `rand() % 64` takes 66 µs.

The 64-bit engines are impressive too, on a chip that works with 8 bits at a time. `RomuDuoJr`, my default on the desktop, makes random bytes about 5 times faster than `rand()` and 2.6 times faster than `random()`. Each draw gives 64 random bits instead of 15 or 31, and still takes about 20% less time than either. It also rolls 0–99 about 1.7 times faster than `random(100)` and 1.25 times faster than `rand() % 100`. `QuarkBurst64` is faster still. Four engines take longer per draw than `rand()`, but every engine costs less per random byte.

The price is mostly flash. The last two columns show what each generator adds to an otherwise empty Leonardo sketch that seeds it at runtime and makes four bounded draws. `SmallFast16` is smaller than both built-in generators. `Mwc8` takes about 350–500 bytes more than they do, and `RomuDuoJr` about 650–800 bytes more, out of the 28,672 bytes a Leonardo sketch can use. Every engine needs more RAM than the 4 bytes of the built-in generators, but never more than 32 bytes. Sizes depend on how a sketch uses the generator and on what the compiler inlines, so yours will differ.

The [benchmark sketch](benchmarks/avr_engine_timing/avr_engine_timing.ino) times the six generators in the graph on your own board, and you can swap in the others. Small differences between engines can change from one sketch to the next.

Performance depends on the compiler, standard library, build settings, CPU, and workload. Always benchmark on your own target hardware before choosing an engine.

---

## Building and testing

### CMake

cpp_prngs is header-only, so there are three ways to use it:

- **Copy the headers.** Copy the `include/rnd` folder into your project and add its parent folder to your include path. This is also how the Arduino build works.
- **Add it as a subdirectory.** CMake 3.21 or newer. Link the `cpp_prngs::cpp_prngs` target to get the include path and the C++17 requirement:

  ```cmake
  add_subdirectory(path/to/cpp_prngs)
  target_link_libraries(your_target PRIVATE cpp_prngs::cpp_prngs)
  ```

- **Install it and use `find_package`.** Install once, then find it from any CMake project:

  ```sh
  cmake -S . -B build
  cmake --install build --prefix path/to/install
  ```

  ```cmake
  find_package(cpp_prngs 0.9 REQUIRED)
  target_link_libraries(your_target PRIVATE cpp_prngs::cpp_prngs)
  ```

  Pass `-DCMAKE_PREFIX_PATH=path/to/install` when configuring your project if CMake can't find the package. Until 1.0, a request for `0.9` only accepts `0.9.x` releases, because minor versions may still change the API.

To configure, build, and run the test suite directly:

```sh
cmake -S . -B build -DCPP_PRNGS_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

The test build downloads the pinned GoogleTest dependency automatically. A shared development preset is also available:

```sh
cmake --preset dev
cmake --build --preset dev
ctest --preset dev
```

The test suite also builds the engines and both `random.hpp` floating-point modes as C++17 targets, compiles every public header on its own as C++17, and installs the package to a staging folder to build a separate project against it.

### Building for Arduino AVR

The Arduino AVR core defaults to C++11, while the engines and `random.hpp` require C++17. The repository's CI validates ATmega32U4 (Leonardo) and ATmega328P (Uno) targets with Arduino AVR core 1.8.8.

#### Arduino CLI
You can compile a sketch with C++17 through Arduino CLI:

```sh
arduino-cli core update-index
arduino-cli core install arduino:avr@1.8.8
# Replace arduino:avr:leonardo with your board; arduino-cli board listall shows the names.
arduino-cli compile \
  --fqbn arduino:avr:leonardo \
  --warnings all \
  --build-property "compiler.cpp.extra_flags=-std=gnu++17 -I/path/to/cpp_prngs/include" \
  /path/to/your/sketch
```

Replace `/path/to/cpp_prngs/include` with the repository's `include` directory and `/path/to/your/sketch` with your sketch directory. To enable the optional runtime-optimized floating-point path, add `-DRND_FAST_FLOAT` to `compiler.cpp.extra_flags`. CI compiles both modes.

#### Arduino IDE 2 on Windows
With Arduino IDE 2 on Windows, locate the installed AVR core under:

```text
C:\Users\<username>\AppData\Local\Arduino15\packages\arduino\hardware\avr\<version>\
```

Create a `platform.local.txt` file next to `platform.txt` containing:

```text
compiler.cpp.extra_flags=-std=gnu++17
```

Then restart the Arduino IDE.

---

## License

This repository is primarily licensed under the MIT License. See [LICENSE](https://github.com/ulfben/cpp_prngs/blob/main/LICENSE.md) for full details.

### Attributions and Third-Party Code

This project includes, or is based on, the following PRNG engines and reference implementations:

- **Sirius64** is a port of Matteo Zapparoli’s [C implementation](https://github.com/matteo65/Sirius64/blob/main/C/sirius64.c) under the [Apache License 2.0](https://www.apache.org/licenses/LICENSE-2.0).
- **QuarkBurst64**: Independent C++ implementation under MIT of William Stafford Parsons’ quarkburst1x64, created for [Eightomic](https://github.com/eightomic/quarkburst) and released under [BSD-3-Clause](https://github.com/eightomic/quarkburst/commit/2f754cf4e18e6ecdfec17c2bda72a1a1aa531db5). Previously published as [GhostScramble](https://web.archive.org/web/20260531035702/https://github.com/williamstaffordparsons/ghostscramble/blob/master/ghostscramble.c).
- **RomuDuoJr**: Based on Rhet Butler’s C++ wrapper ([public domain](https://github.com/Almightygir/rhet_RNG/blob/main/xromu2jr.h)), itself inspired by Mark Overton’s [Romu family](https://romu-random.org/). The seeding is my own.
- **Mwc8**: George Marsaglia’s [multiply-with-carry](https://www.grc.com/otg/Marsaglia_MWC_Generators.pdf), with the output mixing from Alexey L. Voskov’s [mwc40xxa8](https://github.com/alvoskov/SmokeRand/blob/main/generators/mwc40xxa8.c) ([MIT License](https://github.com/alvoskov/SmokeRand/blob/main/LICENSE)).
- **SmallFast16**: Based on Bob Jenkins’ algorithm and M.E. O’Neill’s 16-bit constants and reference implementation ([MIT License](https://gist.github.com/imneme/85cff47d4bad8de6bdeb671f9c76c814)); see her excellent [PractRand analysis](https://www.pcg-random.org/posts/bob-jenkins-small-prng-passes-practrand.html).
- **SmallFast32 / SmallFast64**: Based on Bob Jenkins’ reference implementation ([public domain](https://burtleburtle.net/bob/rand/smallprng.html)).
- **xoshiro256\*\***: Based on David Blackman & Sebastiano Vigna’s reference code ([public domain](https://prng.di.unimi.it/xoshiro256starstar.c)).
- **splitmix64**: By Sebastiano Vigna ([public domain](https://prng.di.unimi.it/splitmix64.c)).
- **PCG32**: Based on M.E. O’Neill’s reference implementation ([Apache License 2.0](https://github.com/imneme/pcg-c-basic/)).
- **konadare192px++**: By [Pelle Evensen](https://mostlymangling.blogspot.com/) ([Apache License 2.0](https://www.apache.org/licenses/LICENSE-2.0)).
- **mx3** mixer used by `rnd::seed` and the `Mx3` engine: By [Jon Maiga](https://github.com/jonmaiga/mx3) ([CC0](https://creativecommons.org/publicdomain/zero/1.0/)). I add a constant to its input, to avoid the [shift weakness](https://sophieswett.blogspot.com/2026/07/mixers-xsmtest-program-and-shift.html) that Sophie Swett ([tswett](https://github.com/tswett)) found.

Where applicable, copyright and license information is included in the header of each source file.

All additional code, wrappers, and modifications © Ulf Benjaminsson, licensed under the MIT License unless otherwise noted.
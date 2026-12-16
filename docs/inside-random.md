# Inside `Random<>`: a case study in complexity

`rnd::Random<E>` is the part of this library you actually call: `next(6)`, `between(10, 20)`, `normalized()`, `element(items)`. The engines only produce raw bits; `Random<>` turns them into the numbers a game needs. It is also, by far, the biggest part of the library.

This page asks whether that size is worth it. To keep the question honest, it compares `Random<>` with the most elegant small implementation we know.

## The challenger: 52 lines

In his [PRNG Battle Royale](https://web.archive.org/web/20220704174727/https://rhet.dev/wheel/rng-battle-royale-47-prngs-9-consoles/), Rhet Butler benchmarked 47 generators on nine game consoles, declared RomuDuoJr the winner, and released a wrapper around it into the public domain. Here it is in full, from [`xromu2jr.h`](https://github.com/Almightygir/rhet_RNG/blob/main/xromu2jr.h):

```cpp
struct xromu2jr { //Wrapper released by NWDD into the public domain - https://rhet.dev
	//Sugar methods
	float    rf32(float c) { return rf32() * c; }
	double   rf64(double c) { return rf64() * c; }
	float    rf32(float f, float c) { return f + rf32() * (c - f); }
	double   rf64(double f, double c) { return f + rf64() * (c - f); }
	int32_t  ri32() { return as<int32_t>(ru64()); }
	int64_t  ri64() { return as<int64_t>(ru64()); }
	uint32_t ru32() { return uint32_t(ru64()); }
	int32_t  ri32(int32_t f, int32_t c) { return f + ru32(c - f); }
	int64_t  ri64(int64_t f, int64_t c) { return f + ru64(c - f); }
	uint32_t ru32(uint32_t f, uint32_t c) { return f + ru32(c - f); }
	uint64_t ru64(uint64_t f, uint64_t c) { return f + ru64(c - f); }
	//Bit twiddling methods
	template<class D, class S> static D as(S v) { return *reinterpret_cast<D*>(reinterpret_cast<uint8_t*>(&v)); }
	int32_t  si32() { return (ru32()&2) - 1; } //generate fast 32-bit integer sign
	int64_t  si64() { return (ri64()&2) - 1LL; } //generate fast 64-bit integer sign
	float    sf32() { return as<float>(0x3F800000U | (ru32()<<31)); } //generate fast float sign
	double   sf64() { return as<double>(0x3FF0000000000000ULL | (ru64()<<63)); } //previous adapted for doubles
	uint64_t bits(uint64_t b) { return ru64() >> (64-b); } //get a specific amount of bits
	//iq fast float generation - https://iquilezles.org/www/articles/sfrand/sfrand.htm
	float    rf32() { return as<float>(0x3F800000U | bits(23)) - 1.0f; }
	double   rf64() { return as<double>(0x3FF0000000000000ULL | bits(55)) - 1.0; } //previous adapted for doubles
	//Lemire FastRange using fixed-point - https://lemire.me/blog/2016/06/27/a-fast-alternative-to-the-modulo-reduction/
	uint32_t ru32(uint32_t N) { return (uint32_t)(((uint64_t)N * ru32())>>32);  }
	uint64_t ru64(uint64_t N) { //Lemire FastRange using fixed-point
#		if defined(__SIZEOF_INT128__)
			return (uint64_t)(((N) * (__uint128_t)ru64()) >> 64);
#		else
			return __umulh(ru64(), N);
#		endif
	}
	//RomuDuoJr: a 128-bit state 64-bit output prng designed by Mark Overton - https://romu-random.org/romupaper.pdf
	uint64_t x,y;
	uint64_t ru64() {
		uint64_t xp = x;
		x = y * 0xD3833E804F4C574BULL;
		y = y - xp;
		y = y << 27 | y >> 37;
		return xp;
	}
	//Dirty init: first ~12 rolls are bad, no cycles found (33-bit seeds: 2^24 bytes, 17-bit seeds: 2^36 bytes)
	//xromu2jr(uint64_t s) : x(s^0x9E3779B97F4A7C15ULL), y(s^0xD1B54A32D192ED03ULL) {}
	//Finer init: based on Pelle Evensen - https://mostlymangling.blogspot.com/2020/01/nasam-not-another-strange-acronym-mixer.html
	xromu2jr(uint64_t s) : x(0x9E6C63D0676A9A99ULL), y(!s-s) { // no cycles found (32-bit seeds: 2^24 bytes, 16-bit seeds: 2^36 bytes)
		y *= x;
		y ^= y >> 23 ^ y >> 51;
		y *= x;
		x *= y << 27 | y >> 37;
		y ^= y >> 23 ^ y >> 51;
	}
};
```

That is the whole thing: an engine, a tested seeding routine, ranges, floats, signs and raw bits, in about 45 lines of code. You can read it in two minutes, paste it into any project, and every call compiles to a handful of instructions. It leans on the best-known tricks in the field: Lemire's multiply-shift range reduction, Iñigo Quilez's float construction, Evensen's mixer. Our `RomuDuoJr` seeding is Butler's.

`random.hpp` is about 460 lines of code, and nearly 900 with its portability helpers. That doesn't include a single engine.

So what do those extra lines buy? Here is the same job, done both ways.

## Numbers in a range

Butler's `ru32(N)` is Lemire's multiply-shift on its own: multiply a 32-bit random number by `N`, keep the top half. It is very fast, and very slightly biased. The 2<sup>32</sup> possible inputs can't be split evenly among `N` results, so some results get one more input than others.

Butler chose this on purpose. After measuring, he concluded that for games "the bias is too small to warrant the additional latency of a fair mapping". For the ranges games usually ask for, he's right: with `N = 1000`, each result gets either 4,294,967 or 4,294,968 of the inputs, a difference of 1 in 4.3 million. Nobody will ever notice that.

The bias grows with `N`, though. At `N = 3 × 2`<sup>30</sup>, about 3.2 billion, every third result gets two inputs and the other two get one: some results come up *twice as often* as others. And on a narrow engine, the same shortcut is visible at everyday sizes. The [README](../README.md#unbiased-bounded-integers) shows an 8-bit engine asked for `next(10)`: 256 values split as 26, 26, 26, 26, 26, 26, 25, 25, 25, 25, so six results are 4% more likely than the other four.

`Random<>` uses [Lemire's full method](https://arxiv.org/abs/1805.10941), which adds a rejection step: in the rare case that a draw lands in the uneven part, it draws again. The result is exactly uniform for every bound and every engine. (Butler left this method out because of a concern that it might not be fully unbiased; Lemire's paper proves that it is.)

What does fairness cost? Very little, because of how the code is arranged:

```cpp
U value = uniform_bits<U>();
auto product = multiply_parts(value, bound);
if(static_cast<U>(product.lo) >= bound){
    return static_cast<U>(product.hi); // the common path
}
// Rare: compute the rejection threshold (a division) and maybe draw again.
```

The common path is Butler's multiply plus one comparison. The expensive part, a division to find the rejection threshold, is only reached when the low half of the product is smaller than the bound, which for small bounds almost never happens.

When the bound is known at compile time, `next<6>()` goes further. Following [Tony Finch's write-up](https://dotat.at/@/2025-03-05-lemire-inline.html), the threshold is computed by the compiler, so the loop is just multiply, compare, and the occasional redraw. A bound of 1 needs no draw at all, and a power of two becomes a plain bit extraction.

`Random<>` also picks how wide the multiply is from the bound, not from the engine. `next(100)` on a 64-bit engine uses 16 bits from the top of one draw and a 16 × 16-bit multiply, instead of a 64 × 64 → 128-bit one. On a desktop CPU that makes little difference. On an 8-bit AVR, where a 128-bit product is built in software, it [cut the cost](https://github.com/ulfben/cpp_prngs/pull/17) of `next(100)` on `RomuDuoJr` by more than half, from 123 µs to 53 µs. The width depends only on the bound and the engine, never on the platform, so the same seed still gives the same numbers everywhere.

## Signed ranges

```cpp
int32_t ri32(int32_t f, int32_t c) { return f + ru32(c - f); }
```

This reads perfectly, and it's what nearly everyone writes. It breaks when the range is wider than the largest `int32_t`. Ask for `ri32(-2000000000, 2000000000)` and `c - f` is 4 billion, which doesn't fit in an `int32_t`: that is signed overflow, which C++ calls *undefined behavior*. GCC's undefined-behavior sanitizer reports it:

```
runtime error: signed integer overflow: 2000000000 - -2000000000 cannot be represented in type 'int'
```

In practice the program usually keeps running with a wrapped value, which happens to give a sensible answer on common hardware. But the compiler is allowed to assume it never happens and optimize accordingly, and the conversion back to `int32_t` was implementation-defined until C++20.

`Random<>::between(lo, hi)` does the subtraction in the unsigned type, where wrapping is well defined, and rebuilds the signed result without ever converting an out-of-range value. For a range crossing zero, it first counts out the negative part, then the non-negative part. It's 20 lines instead of one, and it's correct for every range, including ones that start at the most negative value.

`between(x, x)` is also allowed and returns `x`, so `between(min_damage, max_damage)` keeps working when a designer sets both to the same number.

## Asking for bits

```cpp
uint64_t bits(uint64_t b) { return ru64() >> (64-b); }
```

`bits(0)` shifts a 64-bit value by 64, which is undefined behavior. On x86 the processor only looks at the low 6 bits of the shift count, so a shift by 64 becomes a shift by 0: asking for zero bits returns all 64. In our test, `bits(0)` returned 12,757,600,823,855,436,337.

`Random<>::bits(n)` checks that `n` is between 1 and the width of the result type, and its masks never shift by the full width. With a compile-time count, `bits<12>()`, a bad count doesn't compile at all.

Butler's `bits()` also assumes the engine produces 64 bits. `Random<>` works with engines that produce 8, 16, 32 or 64 bits: when you ask for more bits than one draw holds, it stitches several draws together, always taking each draw's high bits, which small generators are designed to make strongest.

## Floats in a range

Both versions build a float in [0, 1) the same way, with Quilez's trick: put random bits into the mantissa of 1.0, giving a number in [1, 2), and subtract 1. The difference is in the next step.

```cpp
float rf32(float f, float c) { return f + rf32() * (c - f); }
```

`rf32()` is always below 1, so this should always be below `c`. But floating-point rounding doesn't know that. For `rf32(1000.0f, 1000.5f)`, the gap between neighboring floats near 1000 is about 0.00006, and the largest values of `rf32()` give a result closer to 1000.5 than to anything below it. It rounds up. In our test it returned exactly 1000.5, the value it promises never to return, 576 times in 10 million draws.

`Random<>::between(lo, hi)` computes the same thing, then checks: if rounding landed on `hi`, it returns `lo` instead. One comparison keeps the promise of [lo, hi).

## Reading a float's bits

```cpp
template<class D, class S> static D as(S v) { return *reinterpret_cast<D*>(reinterpret_cast<uint8_t*>(&v)); }
```

Reading an object's memory through a pointer to a different type breaks C++'s strict-aliasing rule, so this is undefined behavior too; detouring through `uint8_t*` doesn't change that. Compilers generally do the expected thing for code this simple, and it's a common idiom in game code. But it also has two visible side effects:

- `ri32()` reads the first 4 bytes of a 64-bit value. On a little-endian machine those are the low 32 bits; on a big-endian machine, the high 32. The same seed gives different numbers.
- `reinterpret_cast` is never allowed at compile time, so none of the float functions can be `constexpr`.

`Random<>` hands that step to a small compatibility layer, which picks the best legal tool available: `std::bit_cast` in C++20, which works at compile time; `memcpy` at runtime if you define `RND_FAST_FLOAT`; and otherwise exact scaling by a power of two, which gives the same values with plain arithmetic and is `constexpr` in C++17 too.

## The wide multiply

```cpp
#	if defined(__SIZEOF_INT128__)
		return (uint64_t)(((N) * (__uint128_t)ru64()) >> 64);
#	else
		return __umulh(ru64(), N);
#	endif
```

A 64-bit range needs the top half of a 64 × 64-bit product. GCC and Clang provide a 128-bit integer type on 64-bit targets; 64-bit MSVC has the `__umulh` intrinsic. Everything else falls through the gap. Compiling the wrapper for 32-bit x86 with MSVC fails:

```
error C3861: '__umulh': identifier not found
```

Compiling it for an Arduino Leonardo fails the same way.

`Random<>` uses a [portable 64 × 64 → 128-bit multiply](../include/rnd/detail/portable_wide_multiply.hpp) built from four 32-bit products. It works on every compiler and at compile time, and thanks to the reduction widths above, it's only needed for very large bounds.

## What `Random<>` adds

Beyond doing the same jobs more carefully, the extra lines pay for things the wrapper doesn't attempt:

- **Any engine.** The same `Random<>` code works with all ten engines, from 8-bit `SmallFast8` to 64-bit `Xoshiro256SS`, and with your own.
- **`constexpr` everything.** Random tables, test data and procedural content can be generated at compile time, with the same results as at runtime.
- **The same numbers everywhere.** Same seed, same results on every compiler and platform, including AVR.
- **Mistakes are caught.** `next(0)`, an inverted range or an empty collection stop the program instead of returning garbage: with a message in debug builds, and as a compile error in a `constexpr` context.
- **The bound's own type.** `next(6)` returns an `int`, `next(uint8_t{6})` a `uint8_t`, and a bound is never silently converted: `next(300)` can't turn into `next(44)` through a `uint8_t`.
- **More tools:** weighted picks, picking from collections, coin flips with odds, approximate normal values, and filling buffers with random bits.
- **Survives Arduino.** Arduino defines `min` and `max` as macros, which break any function by those names. `Random<>` writes them as `(min)()` and `(max)()` so the macros can't expand.

## What it costs

| | `xromu2jr` | `Random<>` |
|---|---|---|
| Lines of code | about 45, engine included | about 460, nearly 900 with helpers; engines separate |
| Reading it | two minutes | an afternoon |
| Compile time | negligible | more, as with any template-heavy header |
| Error messages | short | template errors can be long, though the common mistakes have clear `static_assert` messages |
| A typical bounded draw | multiply and shift | multiply, shift, and a comparison or two |

## So which should you use?

If you're shipping a game on 64-bit desktops or consoles, drawing modest ranges from one generator, and you'd rather own every line of your RNG, Butler's wrapper is a fine choice. Avoid signed ranges wider than half the type, and treat `rf32(f, c)` as [f, c]. Its weaknesses are at the edges, and most games never go there.

`Random<>` is for when you can't promise to stay away from the edges: when you don't know which engine, platform or range will come next, when results must match across machines and at compile time, or when a teammate's `between(-2e9, 2e9)` should just work. Most of its size is spent making the rare cases as correct as the common ones, without making the common ones slower.

## How the claims were checked

- The undefined behavior in `ri32()` and `bits(0)`, and the `rf32(1000.0f, 1000.5f)` count, come from running the unmodified `xromu2jr.h` with GCC 16.2 and `-fsanitize=undefined` on [Compiler Explorer](https://godbolt.org/), seeded with 42.
- The build failures are from MSVC 19 (latest) for x86 on Compiler Explorer, and from `arduino-cli` for the Arduino Leonardo.
- The bias counts are exact: for a bound `N`, each result gets either ⌊2<sup>32</sup>/`N`⌋ or ⌈2<sup>32</sup>/`N`⌉ of the 2<sup>32</sup> inputs.
- The AVR timings are from [PR #17](https://github.com/ulfben/cpp_prngs/pull/17), measured on an Arduboy.

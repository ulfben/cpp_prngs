# Inside `Random<>`: a case study in complexity

I'm a fairly piddling game developer, but I've spent much of my professional life surrounded by Real™ Game Developers. The old-school, hardcore variety. Over the years I've acquired many of the same aesthetic neuroses: an almost visceral appreciation for small, elegant, brutally focused pieces of code. Sharp edges and all.

This makes `rnd::Random<E>` a somewhat embarrassing piece of code to put my name on. It's the part of the library you actually interact with: `next(6)`, `between(10, 20)`, `normalized()`, `element(items)`. The engines produce random bits; `random.hpp` merely turns them into numbers you can use.

It takes me over 460 lines of C++ to accomplish this seemingly modest task. One might reasonably suspect a level of ineptitude that borders on the imbecilic.

How on earth did that happen? And can I justify it?

## The implementation I wish I'd written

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

That is the whole thing: an engine, a tested seeding routine, ranges, floats, signs and raw bits, in about 45 lines of code. You can read it in two minutes, paste it into any project, and every call compiles to a handful of instructions. It leans on the best-known tricks in the field: [Daniel Lemire's](https://lemire.me/blog/) multiply-shift range reduction, [Iñigo Quilez](https://iquilezles.org/)'s float construction, [Pelle Evensen](https://mostlymangling.blogspot.com/)'s mixer. My `RomuDuoJr` seeding is Butler's.

Those 460 lines I confessed to earlier? Nearly 900 if we include the portability helpers. And we haven't even got to the engines!

What am I buying with all that complexity?

## Numbers in a range

A word on notation first. Ranges in both libraries are *half-open*, written [lo, hi): the lower bound is included, the upper bound is not. `ru32(N)` and `Random<>::next(N)` return one of `N` values, 0 through N − 1, so the result can index an array of size `N` directly. `between(lo, hi)` works the same way, which lets adjacent ranges fit together without overlapping. It's the same convention as C++'s iterators: `begin` is in, `end` is out.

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

When the bound is known at compile time, `next<6>()` goes further. Following [Tony Finch's write-up](https://dotat.at/@/2025-03-05-lemire-inline.html), the threshold is computed by the compiler, so the loop is just multiply, compare, and the occasional redraw - no division necessary. A bound of 1 needs no draw at all, and a power of two becomes a plain bit extraction.

Because the bound is a template argument, the compiler can select the appropriate integer width, reduction strategy and rejection threshold *before the program even runs*. Even with a runtime bound, `Random<>` always picks how wide the multiply is from the bound, not from the engine. `next(100)` on a 64-bit engine uses 16 bits from the top of one draw and a humble 16 × 16-bit multiply, instead of a 64 × 64 → 128-bit one. On a desktop CPU that makes little difference. On an 8-bit AVR, where a 128-bit product is built in software, it [cut the cost](https://github.com/ulfben/cpp_prngs/pull/17) of `next(100)` on `RomuDuoJr` by more than half, from 123 µs to 53 µs. The width depends only on the bound and the engine, never on the platform, so the same seed still gives the same numbers everywhere. 

All that disgusting machinery in the source code is there to produce beautifully simple machine code.

## Bounds of the wrong type

```cpp
uint32_t ru32(uint32_t N) { return (uint32_t)(((uint64_t)N * ru32())>>32); }
```

Butler's bound is a `uint32_t`, so whatever you pass is converted to one on the way in. C++ does that silently, and in game code it's easy to pass something else:

```cpp
int enemy_count = 0;                         // the last enemy just died
uint32_t target = rng.ru32(enemy_count - 1); // bound -1 becomes 4,294,967,295
```

In my test, `target` came back as 3,097,220,443: an index into a list with no enemies in it. A wider bound goes wrong the other way. `ru32(int64_t{5'000'000'001})` keeps only the low 32 bits, 705,032,705, and quietly draws from a much smaller range.

Neither mistake gets a warning. GCC and Clang with `-Wall -Wextra`, and MSVC at `/W4`, compile both without a word. The warnings that would catch them (`-Wsign-conversion`, `-Wconversion`, MSVC's C4365) are off unless you ask for them.

`Random<>` never converts a bound. `next` takes it in whatever integer type you pass and returns that same type: `next(6)` returns an `int`, `next(uint8_t{6})` a `uint8_t`. So `next(enemy_count - 1)` is `next(-1)`, which fails the "bound must be positive" check and stops the program. And a 64-bit bound stays 64 bits.

## Signed ranges

```cpp
int32_t ri32(int32_t f, int32_t c) { return f + ru32(c - f); }
```

This reads perfectly, and it's what nearly everyone writes. It breaks when the range is wider than the largest `int32_t`. Ask for `ri32(-2000000000, 2000000000)` and `c - f` is 4 billion, which doesn't fit in an `int32_t`: that is signed overflow, which C++ calls *undefined behavior*. GCC's undefined-behavior sanitizer reports it:

```
runtime error: signed integer overflow: 2000000000 - -2000000000 cannot be represented in type 'int'
```

On every CPU games are made for, the subtraction wraps around, the conversion to unsigned turns the wrapped value back into the size of the range, and the function returns exactly what a careful implementation would. It works, but by luck rather than by promise: C++ lets the optimizer assume signed overflow never happens, and a build that traps on overflow stops right here.

`Random<>::between(lo, hi)` does the subtraction in the unsigned type, where wrapping is well defined, and rebuilds the signed result without ever converting an out-of-range value. For a range crossing zero, it first counts out the negative part, then the non-negative part. It's 20 lines instead of one, and it's correct for every range, including ones that start at the most negative value.

`between(x, x)` is also allowed and returns `x`, an exception to the half-open rule on purpose, so `between(min_damage, max_damage)` keeps working when a designer sets both to the same number. (For indices, use `next(size)` or `index(items)` instead: they reject an empty collection, which `between(0, 0)` can't.)

## Asking for bits

```cpp
uint64_t bits(uint64_t b) { return ru64() >> (64-b); }
```

`bits(0)` shifts a 64-bit value by 64, which is undefined behavior in C++. If the compiler emits a plain shift instruction, x86-64 uses only the low 6 bits of the count, so the shift by 64 becomes a shift by 0. In my test, `bits(0)` returned 12,757,600,823,855,436,337. You'd *expect* zero bits to give you 0; instead you get all 64 bits of a random number.

`Random<>::bits(n)` checks that `n` is between 1 and the width of the result type, and its masks never shift by the full width. With a compile-time count, `bits<12>()`, a bad count doesn't compile at all.

Butler's `bits()` also assumes the engine produces 64 bits. `Random<>` works with engines that produce 8, 16, 32 or 64 bits: when you ask for more bits than one draw holds, it stitches several draws together, always taking each draw's high bits, which small generators are designed to make strongest.

## Floats in a range

Floats follow the same half-open convention as integers: [lo, hi), where `lo` can come up and `hi` never should. Both versions build a float in [0, 1) the same way, with [Quilez's trick](https://iquilezles.org/articles/sfrand/): put random bits into the mantissa of 1.0, giving a number in [1, 2), and subtract 1. The difference is in the next step.

```cpp
float rf32(float f, float c) { return f + rf32() * (c - f); }
```

`rf32()` is always below 1, so this should always be below `c`. But floating-point rounding doesn't know that. For `rf32(1000.0f, 1000.5f)`, the gap between neighboring floats near 1000 is about 0.00006, and the largest values of `rf32()` give a result closer to 1000.5 than to anything below it. It rounds up. In my test it returned exactly 1000.5, the value it promises never to return, 576 times in 10 million draws.

`Random<>::between(lo, hi)` computes the same thing, then checks: if rounding landed on `hi`, it returns `lo` instead so it keeps the promise of [lo, hi). 

## Reading a float's bits

```cpp
template<class D, class S> static D as(S v) { return *reinterpret_cast<D*>(reinterpret_cast<uint8_t*>(&v)); }
```

Reading an object's memory through a pointer to a different type breaks C++'s strict-aliasing rule, so this is undefined behavior too; detouring through `uint8_t*` doesn't change that. Compilers generally do the expected thing for code this simple, and it's a common idiom in game code. GCC does notice: with optimization and `-Wall`, it warns that this is "dereferencing type-punned pointer will break strict-aliasing rules". But it also has two visible side effects:

- `ri32()` reads the first 4 bytes of a 64-bit value: the low 32 bits on a little-endian machine, the high 32 on a big-endian one. So memory layout picks which number you get, not the generator.[^endian] This is worth considering with RomuDuoJr, whose output comes from multiplication by an odd constant. Multiplication only mixes information upwards, not downwards: the lowest output bit is simply inherited from the input. Random<> shifts instead of reading memory, so it gets the same bits on every machine, and it takes the high ones on purpose.
 
- `reinterpret_cast` is never allowed at compile time, so none of the float functions can be `constexpr`.

`Random<>` hands that step to a small compatibility layer, which picks the best legal tool available: `std::bit_cast` in C++20, which works at compile time; `memcpy` at runtime if you define `RND_FAST_FLOAT`; and otherwise exact scaling by a power of two, which gives the same values with plain arithmetic and is `constexpr` in C++17 too.

[^endian]: In practice the byte order is a non-issue. Every current console, PC and phone is little-endian; the last big-endian game machines were the PowerPC-based Xbox 360, PS3 and Wii U. Butler, the savvy game developer that he is, was writing for the hardware games *actually ship on*, and on all of it ri32() behaves the same.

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

Compiling it for an Arduino fails the same way.

`Random<>`'s [64 × 64 → 128-bit multiply](../include/rnd/detail/portable_wide_multiply.hpp) uses the same native instructions where the compiler offers them: the 128-bit type on GCC and Clang, and `_umul128` or `__umulh` on 64-bit MSVC. Everywhere else, including 32-bit targets and AVR, it falls back to a portable version built from four 32-bit products. MSVC's intrinsics can't run at compile time, so there it uses the portable version during constant evaluation. Every path computes the exact product, so the results are the same everywhere, and thanks to the reduction widths above, it's only needed for very large bounds.

## What `Random<>` adds

Beyond doing the same jobs more carefully, all those extra lines buy some rather nice things:

- **Randomness at compile time.** Generate lookup tables, test data and procedural content during compilation, with the same results as at runtime. Neither Butler's wrapper nor the standard library's `<random>` can do that.
- **The same numbers everywhere.** The same seed gives the same results on every compiler and platform, including AVR.[^avr-double] The standard library promises this for its engines but not its distributions, so `std::uniform_int_distribution` can give different numbers on MSVC and GCC.
- **Freedom to change engines.** The same interface works with every included generator, from the tiny `SmallFast8` to `Xoshiro256SS`, and with compatible engines of your own. 
- **Standard library interoperability.** `Random<>` is a standard random bit generator, so you can pass it straight to `std::shuffle`, `std::sample` or the standard distributions whenever you need them.
- **Always the narrowest math that works.** The width of each calculation follows the bound, not the engine or the machine. `next(100)` on a 64-bit engine uses a 16 × 16-bit multiply, which on an 8-bit AVR more than halved the cost.
- **Type safety.** `next(6)` returns an `int`, `next(uint8_t{6})` a `uint8_t`. Bounds are never silently converted: `next(300)` can't become `next(44)`, and `-1` can't become four billion.
- **Contract checking.** `next(0)`, an inverted range or an empty collection stops the program instead of returning garbage, even in release builds. At compile time it's a compile error.
- **Game development conveniences.** Weighted loot tables, random elements and iterators, coin flips with configurable odds, approximate normal distributions, bulk generation of random bits, and deterministic child generators.
- **Genuine portability.** One C++17 implementation, from 64-bit desktops down to 8-bit AVR microcontrollers. Including all the indignities of accommodating Arduino: a thin standard library, 16-bit `int`, and `min` and `max` as macros.

[^avr-double]: On AVR, `double` is only 32 bits, the same as `float`, so `normalized<double>()` and `between()` with doubles give different results there than on a desktop. Integers and `float` match everywhere.

## What it costs

| | `xromu2jr` | `Random<>` |
|---|---|---|
| Lines of code | About 45, engine included | About 460, nearly 900 with helpers; engines separate |
| Language version | C++98, plus 64-bit integers and a compiler intrinsic | C++17 |
| Reading it | Two minutes | A weekend. Probably with a strong drink. |
| Compile time | Negligible | More templates to instantiate, more code to optimize |
| Runtime state | The engine | The engine |
| Bounded draw, fast path | Multiply and shift | Multiply, shift, and a few comparisons |
| Invalid inputs | The caller's responsibility | Checked at compile time or runtime |
| Portability | The caller's responsibility | The library's responsibility |
| Edge cases | The caller's responsibility | You see where this is going. |

## Was it worth it?

If you're shipping a game on contemporary desktops or consoles, drawing modest ranges from one generator, and you'd rather be intimately familiar with every line of your RNG, I'd have a hard time arguing against Butler's wrapper. Its shortcomings are largely at the edges, and you probably know enough about your game to know whether you'll ever go there.

I don't know nearly as much about the code that will use `Random<>`. I don't know which engine, platform, numeric type or range the next programmer will throw at it. Nor do I want them to have to understand the implementation of a random number generator just to use one correctly.

What I've traded away is the elegance of the implementation for the elegance of its use. Source-code simplicity, interface simplicity and machine-code simplicity are three different things. Butler's wrapper achieves the first beautifully; mine gives up some of it for the other two. The machinery is complicated so that the calling code doesn't have to be, and much of it is gone by the time the compiler is done.

I still find Butler's 45 lines far more pleasing to look at. But I think I can account for all 460 of mine.

//Ulf Benjaminsson, December 2026

## Check my claims!

- The undefined behavior in `ri32()` and `bits(0)`, and the `rf32(1000.0f, 1000.5f)` count, come from running the unmodified `xromu2jr.h` with GCC 16.2 and `-fsanitize=undefined` on [Compiler Explorer](https://godbolt.org/), seeded with 42.
- The build failures are from MSVC 19 (latest) for x86 on Compiler Explorer, and from `arduino-cli` for the Arduino Leonardo.
- The bound conversions and the strict-aliasing warning come from compiling `xromu2jr.h` on Compiler Explorer with GCC 16.2 and Clang 23.1 (`-O2 -Wall -Wextra`) and MSVC 19 (latest) for x64 (`/O2 /W4`), seeded with 42.
- The bias counts are exact: for a bound `N`, each result gets either ⌊2<sup>32</sup>/`N`⌋ or ⌈2<sup>32</sup>/`N`⌉ of the 2<sup>32</sup> inputs.
- The AVR timings are from [PR #17](https://github.com/ulfben/cpp_prngs/pull/17), measured on an Arduboy.

#pragma once
#include "../detail/bit_operations.hpp"
#include "../detail/contract.hpp"
#include <stdint.h> // AVR-libc provides <stdint.h>, but not the C++ <cstdint> wrapper.
/*
  SmallFast8 PRNG - a C++ port of the 8-bit Jenkins Small Fast variant.

  Intended for highly resource-constrained 8-bit targets, using byte-wide arithmetic and 4 bytes of state.
  It favors minimal state over long streams; O'Neill reports a PractRand failure at 2^28 bytes.
  Ergo: statistical weaknesses become detectable after roughly 268 million raw outputs. 
  Likely well more than enough for an Arduboy game. :) 

  Original algorithm by Bob Jenkins (public domain):
  https://burtleburtle.net/bob/rand/smallprng.html

  8-bit constants and statistical validation by Melissa E. O'Neill:
  https://www.pcg-random.org/posts/bob-jenkins-small-prng-passes-practrand.html

  Based on jsf.hpp, Copyright (c) 2018 Melissa E. O'Neill (MIT License):
  https://gist.github.com/imneme/85cff47d4bad8de6bdeb671f9c76c814

  C++ port and modifications by Ulf Benjaminsson, 2026
  https://github.com/ulfben/cpp_prngs/

  Licensed under the MIT License. See LICENSE.md for details.
*/
namespace rnd {

class SmallFast8 final{
	using u8 = uint8_t;

public:
	using result_type = u8;
	using seed_type = uint64_t;
	struct state_type final{
		u8 a;
		u8 b;
		u8 c;
		u8 d;
	};

	private:
	struct Direct final{};

	u8 a;
	u8 b;
	u8 c;
	u8 d;

	constexpr SmallFast8(state_type state, Direct) noexcept
		: a(state.a), b(state.b), c(state.c), d(state.d){
		RND_DETAIL_REQUIRE((a | b | c | d) != 0, "SmallFast8 all-zero state is invalid");
	}

	static constexpr state_type seed_state(uint32_t v) noexcept{
		const u8 b = static_cast<u8>(v);
		const u8 c = static_cast<u8>(b ^ (v >> 8));
		const u8 d = static_cast<u8>(b ^ (v >> 16));
		const u8 a = static_cast<u8>(0xEDu ^ (v >> 24));
		// Exactly one seed would produce the all-zero state, which never changes.
		// It shares seed 0's state instead.
		return {(a | b | c | d) != 0 ? a : u8{0xEDu}, b, c, d};
	}

	public:
	constexpr SmallFast8() noexcept
		: SmallFast8(seed_type{0xDCu}){}

	// SmallFast8 takes a 64-bit seed on every platform, folded to 32 bits to
	// match its 32-bit state. Seeds from 0 to 255 set up the state exactly as
	// O'Neill's reference does, so you get her published sequences. Larger seeds
	// spread their remaining bits across the state, giving about 4 billion
	// distinct starting points instead of 256.
	// With only 4 bytes of state, a small share of seeds land on short cycles:
	// about 1 seed in 13,000 repeats within a million draws. That comes from the
	// engine's tiny state, not from this seeding: three of O'Neill's 256
	// reference seeds already repeat within 15 million draws.
	// A handful of seeds are far worse: 23 of them sit on loops of 10 states
	// or fewer, one of which repeats a single value forever. Such an engine
	// could make a bounded draw like next(37) reject every value and never
	// return. Those loops are all shorter than the warmup, so we spot them by
	// watching for the starting state to come back, and use seed 0 instead.
	explicit constexpr SmallFast8(seed_type seed) noexcept
		: SmallFast8(seed_state(rnd::detail::fold_seed_to_32(seed)), Direct{}){
		const SmallFast8 start = *this;
		for(int i = 0; i < 20; ++i){ // Warm up the state
			next();
			if(*this == start){
				*this = SmallFast8{seed_type{0}};
				return;
			}
		}
	}

	constexpr void seed() noexcept{
		*this = SmallFast8{};
	}
	constexpr void seed(seed_type value) noexcept{
		*this = SmallFast8{value};
	}

	constexpr state_type state() const noexcept{
		return {a, b, c, d};
	}

	static constexpr SmallFast8 from_state(state_type state) noexcept{
		return SmallFast8{state, Direct{}};
	}

	static constexpr result_type (min)() noexcept{ // Parentheses prevent expansion of Arduino's min macro.
		return result_type{0};
	}
	static constexpr result_type (max)() noexcept{ // Parentheses prevent expansion of Arduino's max macro.
		// Equivalent to std::numeric_limits<result_type>::max(), but <limits> is not available on AVR-libc.
		return static_cast<result_type>(~result_type{0});
	}

	constexpr result_type next() noexcept{
		// C++ promotes u8 values to int during arithmetic.
		// Casting back to u8 keeps only the low 8 bits, giving the 8-bit wraparound required by the algorithm.
		const u8 e = static_cast<u8>(a - rnd::detail::rotl(b, 1));
		a = static_cast<u8>(b ^ rnd::detail::rotl(c, 4));
		b = static_cast<u8>(c + d);
		c = static_cast<u8>(d + e);
		d = static_cast<u8>(e + a);
		return d;
	}

	constexpr result_type operator()() noexcept{
		return next();
	}

	constexpr void discard(unsigned long long count) noexcept{
		while(count--){
			next();
		}
	}

	constexpr bool operator==(const SmallFast8& rhs) const noexcept{
		return a == rhs.a && b == rhs.b && c == rhs.c && d == rhs.d;
	}
	constexpr bool operator!=(const SmallFast8& rhs) const noexcept{
		return !(*this == rhs);
	}
};

} // namespace rnd

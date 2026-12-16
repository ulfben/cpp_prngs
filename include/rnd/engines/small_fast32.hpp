#pragma once
#include "../detail/bit_operations.hpp"
#include "../detail/contract.hpp"
#include <stdint.h> // AVR-libc provides <stdint.h>, but not the C++ <cstdint> wrapper.
/*
  SmallFast32 PRNG - a modern C++ 32-bit two-rotate implementation of Jenkins Small Fast PRNG.

  Original algorithm and C code by Bob Jenkins (public domain)
  https://burtleburtle.net/bob/rand/smallprng.html

  C++ implementation by Ulf Benjaminsson, 2025,
  Licensed under the MIT License. See LICENSE.md for details.
  https://github.com/ulfben/cpp_prngs/
*/
namespace rnd {

class SmallFast32 final{
	using u32 = uint32_t;
	using u64 = uint64_t;

public:
	using result_type = u32;
	using seed_type = u64;
	struct state_type final{
		u32 a;
		u32 b;
		u32 c;
		u32 d;
	};

	private:
	struct Direct final{};

	u32 a;
	u32 b;
	u32 c;
	u32 d;

	constexpr SmallFast32(state_type state, Direct) noexcept
		: a(state.a), b(state.b), c(state.c), d(state.d){
		RND_DETAIL_REQUIRE((a | b | c | d) != 0, "SmallFast32 all-zero state is invalid");
	}

	public:
	constexpr SmallFast32() noexcept
		: SmallFast32(seed_type{0xBADC0FFEu}){}

	// SmallFast32 takes a 64-bit seed on every platform.
	// Seeds that fit in 32 bits set up the state exactly as Bob Jenkins'
	// original does, so you get his reference sequences. Larger seeds also
	// spread their upper 32 bits across the state, so every seed value
	// starts from its own state.
	// Accepting 64 bits is cheap even on small boards: on an Arduino
	// (ATmega32U4) it adds only about 100 bytes of flash.
	explicit constexpr SmallFast32(seed_type seed) noexcept
		: a(0xf1ea5eedu)
		, b(static_cast<u32>(seed))
		, c(static_cast<u32>(seed >> 32) != 0 ? static_cast<u32>(seed >> 32) : static_cast<u32>(seed))
		, d(static_cast<u32>(seed ^ (seed >> 32))){
		discard(20); // warmup
	}

	constexpr void seed() noexcept{
		*this = SmallFast32{};
	}
	constexpr void seed(seed_type seed) noexcept{
		*this = SmallFast32{seed};
	}

	constexpr state_type state() const noexcept{
		return {a, b, c, d};
	}

	static constexpr SmallFast32 from_state(state_type state) noexcept{
		return SmallFast32{state, Direct{}};
	}

	static constexpr result_type (min)() noexcept{ // Parentheses prevent expansion of Arduino's min macro.
		return result_type{0};
	}
	static constexpr result_type (max)() noexcept{ // Parentheses prevent expansion of Arduino's max macro.
		// Equivalent to std::numeric_limits<result_type>::max(), but <limits> is not available on AVR-libc.
		return static_cast<result_type>(~result_type{0});
	}
	constexpr result_type operator()() noexcept{
		return next();
	}

	constexpr result_type next() noexcept{
		const u32 e = a - rnd::detail::rotl(b, 27);
		a = b ^ rnd::detail::rotl(c, 17);
		b = c + d;
		c = d + e;
		d = e + a;
		return d;
	}

	constexpr void discard(unsigned long long n) noexcept{
		while(n--){
			next();
		}
	}

	constexpr bool operator==(const SmallFast32& rhs) const noexcept{
		return a == rhs.a && b == rhs.b && c == rhs.c && d == rhs.d;
	}
	constexpr bool operator!=(const SmallFast32& rhs) const noexcept{
		return !(*this == rhs);
	}
};

} // namespace rnd

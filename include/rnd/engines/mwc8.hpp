#pragma once
#include "../detail/contract.hpp"
#include "../seeding.hpp" // the mx3 mixer
#include <stdint.h> // AVR-libc provides <stdint.h>, but not the C++ <cstdint> wrapper.
/*
  Mwc8 PRNG - 8-bit output and 6 bytes of state, for 8-bit microcontrollers.

  A multiply-with-carry generator: multiply the oldest byte by a constant, add
  the carry, keep the low byte as the newest and the high byte as the next carry.
  Those bytes alone are too predictable, so each result also mixes in three
  bytes of the state.

  Seen as one number, the state steps around a cycle of p = 209 * 2^40 - 1.
  p is prime, and every seed gets a period of (p - 1) / 2, about 2^46.7 draws.

  Multiply-with-carry is by George Marsaglia:
  https://www.grc.com/otg/Marsaglia_MWC_Generators.pdf

  The output mixing is from mwc40xxa8, Copyright (c) 2024-2026 Alexey L. Voskov
  (MIT License). This is that generator with one more byte of state, and a
  multiplier to match:
  https://github.com/alvoskov/SmokeRand/blob/main/generators/mwc40xxa8.c

  C++ implementation by Ulf Benjaminsson, 2026
  https://github.com/ulfben/cpp_prngs/

  Licensed under the MIT License. See LICENSE.md for details.
*/
namespace rnd {

class Mwc8 final{
	using u8 = uint8_t;
	using u16 = uint16_t;
	static constexpr u8 MULTIPLIER = 209;

public:
	using result_type = u8;
	using seed_type = uint64_t;
	struct state_type final{
		u8 x0; // the newest byte
		u8 x1;
		u8 x2;
		u8 x3;
		u8 x4; // the oldest
		u8 carry;
	};

private:
	struct Direct final{};

	state_type s;

	// Two states never change: all zeros, and all ones with the largest carry.
	static constexpr bool is_valid(state_type v) noexcept{
		const bool all_zeros = (v.x0 | v.x1 | v.x2 | v.x3 | v.x4 | v.carry) == 0;
		const bool all_ones = (v.x0 & v.x1 & v.x2 & v.x3 & v.x4) == 0xFF && v.carry == MULTIPLIER - 1;
		return v.carry < MULTIPLIER && !all_zeros && !all_ones;
	}

	constexpr Mwc8(state_type state, Direct) noexcept : s(state){
		RND_DETAIL_REQUIRE(is_valid(state), "Mwc8 state is invalid");
	}

	static constexpr state_type seed_state(uint64_t seed) noexcept{
		const uint64_t v = rnd::seed::mx3(seed + rnd::seed::mx3_multiplier);
		const uint32_t low = static_cast<uint32_t>(v) ^ static_cast<u16>(v >> 48); // fold 64 bits into 48
		const u16 high = static_cast<u16>(v >> 32);
		// Scale the last byte to a carry from 1 to 207, which avoids both states that never change.
		const u8 carry = static_cast<u8>(1 + (static_cast<u16>((high >> 8) * (MULTIPLIER - 2u)) >> 8));
		return {static_cast<u8>(low), static_cast<u8>(low >> 8), static_cast<u8>(low >> 16),
			static_cast<u8>(low >> 24), static_cast<u8>(high), carry};
	}

public:
	constexpr Mwc8() noexcept
		: Mwc8(seed_type{0xDCu}){}

	// Nearby seeds give related sequences unless they are mixed first.
	// Throwing away the first draws was not enough in my tests.
	explicit constexpr Mwc8(seed_type seed) noexcept
		: Mwc8(seed_state(seed), Direct{}){}

	constexpr void seed() noexcept{
		*this = Mwc8{};
	}
	constexpr void seed(seed_type value) noexcept{
		*this = Mwc8{value};
	}

	constexpr state_type state() const noexcept{
		return s;
	}

	static constexpr Mwc8 from_state(state_type state) noexcept{
		return Mwc8{state, Direct{}};
	}

	static constexpr result_type (min)() noexcept{ // Parentheses prevent expansion of Arduino's min macro.
		return result_type{0};
	}
	static constexpr result_type (max)() noexcept{ // Parentheses prevent expansion of Arduino's max macro.
		// Equivalent to std::numeric_limits<result_type>::max(), but <limits> is not available on AVR-libc.
		return static_cast<result_type>(~result_type{0});
	}

	constexpr result_type next() noexcept{
		const u16 product = static_cast<u16>(u16{MULTIPLIER} * s.x4);
		const u8 result = static_cast<u8>((s.x2 ^ s.x1) + (s.x0 ^ (product >> 8)));
		const u16 sum = static_cast<u16>(product + s.carry); // at most 53,503, so it always fits
		s.x4 = s.x3;
		s.x3 = s.x2;
		s.x2 = s.x1;
		s.x1 = s.x0;
		s.x0 = static_cast<u8>(sum);
		s.carry = static_cast<u8>(sum >> 8);
		return result;
	}

	constexpr result_type operator()() noexcept{
		return next();
	}

	constexpr void discard(unsigned long long count) noexcept{
		while(count--){
			next();
		}
	}

	constexpr bool operator==(const Mwc8& rhs) const noexcept{
		return s.x0 == rhs.s.x0 && s.x1 == rhs.s.x1 && s.x2 == rhs.s.x2 &&
			s.x3 == rhs.s.x3 && s.x4 == rhs.s.x4 && s.carry == rhs.s.carry;
	}
	constexpr bool operator!=(const Mwc8& rhs) const noexcept{
		return !(*this == rhs);
	}
};

} // namespace rnd

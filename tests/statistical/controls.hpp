#pragma once
#include <rnd/detail/bit_operations.hpp>
#include <cstdint>
/*
  Generators that must FAIL. If one of them passes, the test setup is broken,
  and a pass from the library's own engines means nothing.
*/
namespace controls {

// The library's 8-bit engine until December 2026: O'Neill's 8-bit version of
// Bob Jenkins' small fast generator. It has too little state for a long sequence,
// and fails PractRand after 2^22 to 2^24 bytes. Its seeding is fine.
// (The library's version also replaced the 24 seeds, out of 4 billion, that start
// on the very shortest loops. That check is left out here.)
// https://www.pcg-random.org/posts/bob-jenkins-small-prng-passes-practrand.html
class SmallFast8 final{
	using u8 = std::uint8_t;
	u8 a, b, c, d;
public:
	using result_type = u8;

	explicit constexpr SmallFast8(std::uint64_t seed) noexcept : a(0), b(0), c(0), d(0){
		const std::uint32_t v = static_cast<std::uint32_t>(seed) ^ (static_cast<std::uint32_t>(seed >> 32) * 0x9E3779B9u);
		b = static_cast<u8>(v);
		c = static_cast<u8>(b ^ (v >> 8));
		d = static_cast<u8>(b ^ (v >> 16));
		a = static_cast<u8>(0xEDu ^ (v >> 24));
		for(int i = 0; i < 20; ++i){ next(); }
	}

	constexpr result_type next() noexcept{
		const u8 e = static_cast<u8>(a - rnd::detail::rotl(b, 1));
		a = static_cast<u8>(b ^ rnd::detail::rotl(c, 4));
		b = static_cast<u8>(c + d);
		c = static_cast<u8>(d + e);
		d = static_cast<u8>(e + a);
		return d;
	}
};

// Uses the seed as it is, and returns its whole state. Neighboring seeds
// therefore give related sequences, and the lowest bits repeat after a few draws.
class WeakSeeding final{
	std::uint64_t state;
public:
	using result_type = std::uint64_t;
	explicit constexpr WeakSeeding(std::uint64_t seed) noexcept : state(seed){}
	constexpr result_type next() noexcept{
		state = state * 0x5851F42D4C957F2DULL + 1;
		return state;
	}
};

} // namespace controls

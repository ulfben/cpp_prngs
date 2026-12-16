#pragma once
#include <stdint.h> // AVR-libc provides <stdint.h>, but not the C++ <cstdint> wrapper.

/*
  SplitMix64 by Sebastiano Vigna (public domain).
  https://prng.di.unimi.it/splitmix64.c

  Engines that need more state than one 64-bit seed use it to expand the seed:
  each call advances the counter and returns a well-mixed 64-bit value.
*/

namespace rnd::detail {
	[[nodiscard]] constexpr uint64_t splitmix64(uint64_t& state) noexcept{
		state += 0x9E3779B97F4A7C15ULL; // golden ratio increment
		uint64_t z = state;
		z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
		z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
		return z ^ (z >> 31);
	}
}

#pragma once
#include "detail/bit_operations.hpp"
#include <stddef.h>
#include <stdint.h> // AVR-libc provides <stdint.h>, but not the C++ <cstdint> wrapper.

#if defined(__has_include)
	#if __has_include(<string_view>)
		#include <string_view>
		#define RND_DETAIL_HAS_STRING_VIEW 1
	#endif
#endif
#ifndef RND_DETAIL_HAS_STRING_VIEW
	#define RND_DETAIL_HAS_STRING_VIEW 0
#endif

/*
  Turn text into a 64-bit seed: level names, shareable seed phrases, or a
  stable name for each subsystem's own generator ("loot", "weather", ...).

  The same text gives the same seed on every platform, at compile time and at
  runtime, in this and future versions of the library. Treat the output as
  part of your save data: it will not change.

  This is a hash, not a source of randomness. For a different game on every
  run, seed from std::random_device or another entropy source instead.

  Restored from this repository's own includes/seeding.hpp (last revised in
  commit 25deb4a, removed in 3159178), trimmed to the deterministic parts and
  made to work without <string_view> on AVR. Seeds computed with the earlier
  seed::from_text are unchanged.

  C++ implementation by Ulf Benjaminsson, 2025-2026.
  Licensed under the MIT License. See LICENSE.md for details.
  https://github.com/ulfben/cpp_prngs/
*/
namespace rnd::seed {

	// xNASAM mixing function by Pelle Evensen (2020).
	// https://mostlymangling.blogspot.com/2020/01/nasam-not-another-strange-acronym-mixer.html
	//
	// Strong mixer intended for seeding and stream derivation.
	// Compared to classic Murmur/SplitMix-style finalizers (including moremur),
	// xNASAM uses a NASAM-style (rotate/xor/multiply) structure which provides
	// stronger diffusion and fewer detectable correlations in permutation tests.
	//
	// The extra parameter `c` acts as a domain-separation key
	// allowing independent derivations (e.g. seeding vs. split streams) without
	// introducing simple linear offsets between streams. `c` must be non-zero.
	[[nodiscard]] constexpr uint64_t xnasam(uint64_t x, uint64_t c = 0x534545442D3031ULL) noexcept{
		x ^= c;
		x ^= rnd::detail::rotr(x, 25) ^ rnd::detail::rotr(x, 47);
		x *= 0x9E6C63D0676A9A99ULL;
		x ^= (x >> 23) ^ (x >> 51);
		x *= 0x9E6D62D06F6A9A9BULL;
		x ^= (x >> 23) ^ (x >> 51);
		return x;
	}

	// FNV1a for string hashing, finished with xNASAM so that similar texts
	// ("level1", "level2") give unrelated seeds. Bytes are hashed as unsigned
	// char, so the result does not depend on whether char is signed.
	[[nodiscard]] constexpr uint64_t from_text(const char* text, size_t length) noexcept{
		uint64_t hash = 14695981039346656037ULL;
		for(size_t i = 0; i < length; ++i){
			hash ^= static_cast<uint64_t>(static_cast<unsigned char>(text[i]));
			hash *= 1099511628211ULL;
		}
		return xnasam(hash);
	}

	// String literals and other char arrays. A terminating '\0' is not hashed,
	// so from_text("abc") equals from_text("abc", 3).
	template <size_t N>
	[[nodiscard]] constexpr uint64_t from_text(const char (&text)[N]) noexcept{
		return from_text(text, (N > 0 && text[N - 1] == '\0') ? N - 1 : N);
	}

#if RND_DETAIL_HAS_STRING_VIEW
	[[nodiscard]] constexpr uint64_t from_text(std::string_view text) noexcept{
		return from_text(text.data(), text.size());
	}
#endif

} // namespace rnd::seed

#pragma once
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
  runtime.

  For a different game on every run, seed from std::random_device or another
  entropy source instead.

  C++ implementation by Ulf Benjaminsson, 2025-2026.
  Licensed under the MIT License. See LICENSE.md for details.
  https://github.com/ulfben/cpp_prngs/
*/
namespace rnd::seed {

	/*
	  mx3h - a bijective 64-bit mixer, particularly useful for mixing regular
	  inputs such as sequential seeds.

	  Based on Jon Maiga's mx3 (CC0): https://github.com/jonmaiga/mx3

	  Maiga spent much of 2020 exploring how to empirically find good bit mixers,
	  searching billions of candidate programs and tuning their constants:
	  https://jonkagstrom.com/bit-mixer-construction/index.html
	  https://jonkagstrom.com/tuning-bit-mixers/index.html

	  His experiments suggested that three rounds of multiplication and xor-shift
	  (hence "mx3") offered excellent statistical quality without being
	  particularly sensitive to the choice of multiplier:
	  https://jonkagstrom.com/mx3/index.html
	  https://jonkagstrom.com/tuning-murmur3/index.html

	  Pelle Evensen got in touch with Maiga and introduced him to his more
	  demanding RRC (Rotate, Reverse, Complement) test, which exposed weaknesses
	  in the original mx3. Maiga addressed these by adding an initial xor-shift
	  and retuning the shift distances for revision 2:
	  https://jonkagstrom.com/mx3/mx3_rev2.html

	  Evensen went on to develop the mx3h variant implemented here, simplifying
	  the shifts and choosing a memorable multiplier (nineteen ones in decimal).
	  Used with his permission:
	  https://mostlymangling.blogspot.com/

	               shifts          multiplier (hex)    multiplier (dec)
	  mx3 rev 2    32, 29, 32, 29  0xbea225f9eb34556d  13736583568756594029
	  mx3h         32, 32, 32, 32  0x0f6b75ab2bc471c7   1111111111111111111

	  Shifting by 32, according to Evensen's testing, is often faster in practice
	  across many architectures where it amounts to moving whole words or bytes.

	  Note: Maiga's published statistical results are for mx3, not mx3h!
	*/
	inline constexpr uint64_t mx3h_multiplier = 1111111111111111111ULL;

	[[nodiscard]] constexpr uint64_t mx3h(uint64_t x) noexcept{
		// The loop compiles smaller than the unrolled form on AVR, thanks to better register use.
		for(int i = 0; i < 3; ++i){
			x ^= x >> 32;
			x *= mx3h_multiplier;
		}
		return x ^ (x >> 32);
	}

	// FNV1a for string hashing, finished with mx3h so that similar texts
	// ("level1", "level2") give unrelated seeds. Bytes are hashed as unsigned
	// char, so the result does not depend on whether char is signed.
	[[nodiscard]] constexpr uint64_t from_text(const char* text, size_t length) noexcept{
		uint64_t hash = 14695981039346656037ULL;
		for(size_t i = 0; i < length; ++i){
			hash ^= static_cast<uint64_t>(static_cast<unsigned char>(text[i]));
			hash *= 1099511628211ULL;
		}
		return mx3h(hash);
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

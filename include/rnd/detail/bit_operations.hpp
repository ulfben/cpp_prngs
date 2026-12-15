#pragma once
#include <limits.h>
#include <stdint.h> // AVR-libc provides <stdint.h>, but not the C++ <cstdint> wrapper.

#if __cplusplus >= 202002L || (defined(_MSVC_LANG) && _MSVC_LANG >= 202002L)
#include <bit>
#endif

namespace rnd::detail {
	template <class T>
	[[nodiscard]] constexpr T rotl(T value, unsigned shift) noexcept{
#if defined(__cpp_lib_bitops) && __cpp_lib_bitops >= 201907L
		return std::rotl(value, static_cast<int>(shift));
#else
		constexpr unsigned digits = sizeof(T) * CHAR_BIT;
		const unsigned amount = shift % digits;
		return amount == 0 ? value : static_cast<T>((value << amount) | (value >> (digits - amount)));
#endif
	}

	template <class T>
	[[nodiscard]] constexpr T rotr(T value, unsigned shift) noexcept{
#if defined(__cpp_lib_bitops) && __cpp_lib_bitops >= 201907L
		return std::rotr(value, static_cast<int>(shift));
#else
		constexpr unsigned digits = sizeof(T) * CHAR_BIT;
		const unsigned amount = shift % digits;
		return amount == 0 ? value : static_cast<T>((value >> amount) | (value << (digits - amount)));
#endif
	}

	// Fold a 64-bit seed into 32 bits for engines with a 32-bit state.
	// Seeds that already fit in 32 bits pass through unchanged. The upper half
	// is multiplied by an odd constant first, so seeds that differ in only one
	// half never fold to the same value, and patterns like (n << 32) | n do not
	// cancel out to zero the way a plain XOR of the halves would.
	[[nodiscard]] constexpr uint32_t fold_seed_to_32(uint64_t seed) noexcept{
		return static_cast<uint32_t>(seed) ^ (static_cast<uint32_t>(seed >> 32) * 0x9E3779B9u);
	}
}

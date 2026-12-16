#pragma once
#include <rnd/detail/portable_wide_multiply.hpp>
#include <cstdint>
#include <limits>

// Compile-time validation of the portable 64x64 -> 128-bit multiplication that
// Random<E> uses for range reduction on 64-bit engines.
namespace rnd::detail::validation {
	constexpr std::uint64_t MAX = std::numeric_limits<std::uint64_t>::max();

	consteval bool check_mul(std::uint64_t a, std::uint64_t b, std::uint64_t expected_lo, std::uint64_t expected_hi){
		const auto product = mul64_to_128_parts(a, b);
		return product.lo == expected_lo && product.hi == expected_hi;
	}

	static_assert(check_mul(0, 0, 0, 0));
	static_assert(check_mul(MAX, 1, MAX, 0));
	static_assert(check_mul(1ULL << 32, 1ULL << 32, 0, 1));
	static_assert(check_mul(MAX, MAX, 1, 0xFFFF'FFFF'FFFF'FFFEull));
	static_assert(check_mul(MAX, 1ULL << 32, 0xFFFF'FFFF'0000'0000ull, 0x0000'0000'FFFF'FFFFull));
	static_assert(check_mul(0x0000'0001'FFFF'FFFFull, 0x0000'0001'FFFF'FFFFull, 0xFFFF'FFFC'0000'0001ull, 3));
}

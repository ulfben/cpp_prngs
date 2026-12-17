#pragma once
#include <stdint.h> // AVR-libc provides <stdint.h>, but not the C++ <cstdint> wrapper.
#if defined(_MSC_VER) && !defined(__SIZEOF_INT128__)
#include <intrin.h> // _umul128 (x64) and __umulh (ARM64)
#endif

namespace rnd{
	namespace detail{
		struct u128_parts final{
			uint64_t lo;
			uint64_t hi;
		};

		// Portable 64x64 -> 128-bit multiplication using four 32-bit limbs.
		// Used where the compiler has no native 128-bit product (32-bit targets, AVR,
		// MSVC before VS 2019 16.5), and during constant evaluation on MSVC, whose
		// intrinsics only run at runtime.
		[[nodiscard]] constexpr u128_parts mul64_to_128_parts_portable(uint64_t a, uint64_t b) noexcept{
			const uint64_t a0 = static_cast<uint32_t>(a);
			const uint64_t a1 = a >> 32;
			const uint64_t b0 = static_cast<uint32_t>(b);
			const uint64_t b1 = b >> 32;

			const uint64_t p00 = a0 * b0;
			const uint64_t p01 = a0 * b1;
			const uint64_t p10 = a1 * b0;
			const uint64_t p11 = a1 * b1;

			const uint64_t mid = p01 + p10;
			const uint64_t mid_carry = mid < p01 ? (uint64_t{1} << 32) : uint64_t{0};
			const uint64_t mid_low = (mid & UINT32_MAX) << 32;
			const uint64_t low = p00 + mid_low;
			const uint64_t high = p11 + (mid >> 32) + mid_carry + (low < p00 ? 1u : 0u);
			return {low, high};
		}

		// 64x64 -> 128-bit multiplication. Uses the CPU's native wide multiply where
		// the compiler exposes it, and the portable version above everywhere else.
		// Every path computes the exact product, so results are the same on all platforms.
		[[nodiscard]] constexpr u128_parts mul64_to_128_parts(uint64_t a, uint64_t b) noexcept{
#if defined(__SIZEOF_INT128__)
			// GCC and Clang: the 128-bit type also works in constant evaluation.
			// __uint128_t is the same type as unsigned __int128 but doesn't trip -Wpedantic.
			const __uint128_t product = static_cast<__uint128_t>(a) * b;
			return {static_cast<uint64_t>(product), static_cast<uint64_t>(product >> 64)};
#elif defined(_MSC_VER) && _MSC_VER >= 1925 && (defined(_M_X64) || defined(_M_ARM64))
			// MSVC's intrinsics can't run at compile time. __builtin_is_constant_evaluated()
			// is the check that also works in C++17 mode, unlike std::is_constant_evaluated().
			// It arrived in VS 2019 16.5 (_MSC_VER 1925); older toolsets use the portable code.
			if(__builtin_is_constant_evaluated()){
				return mul64_to_128_parts_portable(a, b);
			}
#if defined(_M_ARM64) || defined(_M_ARM64EC)
			// ARM64EC also defines _M_X64, but there _umul128 calls an external helper
			// that would add a link dependency, so it takes the ARM64 path.
			return {a * b, __umulh(a, b)};
#else
			uint64_t hi = 0;
			const uint64_t lo = _umul128(a, b, &hi);
			return {lo, hi};
#endif
#else
			return mul64_to_128_parts_portable(a, b);
#endif
		}
	} // detail namespace
} // rnd namespace

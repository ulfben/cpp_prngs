#pragma once
#include "../detail/bit_operations.hpp"
#include "../detail/splitmix64.hpp"
#include <stdint.h> // AVR-libc provides <stdint.h>, but not the C++ <cstdint> wrapper.

/*
	Sirius64 - 64-bit output and 64-bit state.

	A single 64-bit counter visits every state once in 2^64 draws and lets
	us skip ahead in constant time. The mixer uses only 64-bit arithmetic.

	Two different states can produce the same 64-bit value (a collision).

	Why is that useful? With enough independent random draws, we'd expect
	occasional collisions. SmokeRand sampled 173 TiB of Sirius64 output and
	counted 690 collisions, very close to the 692 expected for independent,
	uniform draws. (the trade-off is that some values never occur)
	https://github.com/alvoskov/SmokeRand/blob/main/docs/results.md#64-bit-collision-test-results
	https://github.com/alvoskov/SmokeRand/issues/29
	https://github.com/lemire/testingRNG/issues/30#issuecomment-5759537181


	Original C implementation by Matteo Zapparoli:
	https://github.com/matteo65/Sirius64/blob/main/C/sirius64.c
	Copyright (C) 2026 Matteo Zapparoli - zapparoli.matteo@gmail.com

	Header-only C++ port with value semantics, state snapshots and
	constant-time discard by Ulf Benjaminsson, 2026.
	https://github.com/ulfben/cpp_prngs

	SPDX-License-Identifier: Apache-2.0
	Licensed under the Apache License, Version 2.0 (the "License");
	you may not use this file except in compliance with the License.
	You may obtain a copy of the License at

	    https://www.apache.org/licenses/LICENSE-2.0

	Unless required by applicable law or agreed to in writing, software
	distributed under the License is distributed on an "AS IS" BASIS,
	WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
	See the License for the specific language governing permissions and
	limitations under the License.
*/
namespace rnd {

class Sirius64 final{
	using u64 = uint64_t;
	static constexpr u64 DEFAULT_SEED = 0xFEEDFACECAFEBEEFULL;
	static constexpr u64 INCREMENT = 0x9E3779B97F4A7C15ULL;

	u64 state_;

	struct Direct final{}; // tag for from_state()
	// Private constructor to let from_state() bypass the seed mixing.
	constexpr Sirius64(u64 state, Direct) noexcept : state_(state){}

public:
	using result_type = u64;
	using seed_type = u64;
	struct state_type final{
		u64 state;
	};

	constexpr Sirius64() noexcept : Sirius64(DEFAULT_SEED){}

	// Every seed gives a different starting state, and all of them are valid.
	// The seed is mixed first, because Sirius64 gives related numbers for nearby
	// states such as 0, 1, 2. Use from_state() to set the counter directly.
	explicit constexpr Sirius64(seed_type value) noexcept : state_(rnd::detail::splitmix64(value)){}

	constexpr state_type state() const noexcept{
		return {state_};
	}

	static constexpr Sirius64 from_state(state_type snapshot) noexcept{
		return Sirius64{snapshot.state, Direct{}};
	}

	constexpr void seed() noexcept{
		seed(DEFAULT_SEED);
	}
	constexpr void seed(seed_type value) noexcept{
		*this = Sirius64{value};
	}

	constexpr result_type next() noexcept{
		state_ += INCREMENT;
		const u64 product = INCREMENT * (state_ ^ (state_ >> 17));
		const u64 rotated = rnd::detail::rotl(product, 32);
		return INCREMENT * (state_ ^ rotated ^ (rotated >> 17));
	}

	constexpr result_type operator()() noexcept{
		return next();
	}

	constexpr void discard(unsigned long long count) noexcept{
		// Each call to next() only advances the counter by INCREMENT,
		// so we can skip directly to the desired state in O(1).
		state_ += INCREMENT * count;
	}

	static constexpr result_type (min)() noexcept{ // Avoid Arduino's min macro.
		return result_type{0};
	}
	static constexpr result_type (max)() noexcept{ // Avoid Arduino's max macro.
		return static_cast<result_type>(~result_type{0});
	}

	constexpr bool operator==(const Sirius64& rhs) const noexcept{
		return state_ == rhs.state_;
	}
	constexpr bool operator!=(const Sirius64& rhs) const noexcept{
		return !(*this == rhs);
	}
};

} // namespace rnd

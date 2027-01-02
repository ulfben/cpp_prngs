#pragma once
#include <rnd/engines/konadare192.hpp>
#include <rnd/engines/mwc8.hpp>
#include <rnd/engines/mx3.hpp>
#include <rnd/engines/pcg32.hpp>
#include <rnd/engines/quarkburst64.hpp>
#include <rnd/engines/romuduojr.hpp>
#include <rnd/engines/sirius64.hpp>
#include <rnd/engines/small_fast16.hpp>
#include <rnd/engines/small_fast32.hpp>
#include <rnd/engines/small_fast64.hpp>
#include <rnd/engines/xoshiro256ss.hpp>
#include <stddef.h>
#include <stdint.h>

// Compile-time comparisons with the engines' reference implementations.
// Include this header in any translation unit that should perform validation.
namespace rnd::detail::validation {
	template <class T, size_t N>
	struct fixed_array{
		T values[N]{};

		constexpr T& operator[](size_t index) noexcept{ return values[index]; }
		constexpr const T& operator[](size_t index) const noexcept{ return values[index]; }
	};

	template <typename Engine, size_t N = 6>
	constexpr fixed_array<typename Engine::result_type, N> prng_outputs(Engine rng){
		fixed_array<typename Engine::result_type, N> out{};
		for(size_t i = 0; i < N; ++i) out[i] = rng();
		return out;
	}

	template <class T, class U, size_t N>
	constexpr bool arrays_equal(const fixed_array<T, N>& lhs, const fixed_array<U, N>& rhs){
		for(size_t i = 0; i < N; ++i){
			if(lhs[i] != rhs[i]) return false;
		}
		return true;
	}

	template <typename Engine>
	constexpr bool state_api_round_trip(){
		Engine original{typename Engine::seed_type{123}};
		for(size_t i = 0; i < 9; ++i) (void) original();
		const auto snapshot = original.state();
		Engine restored = Engine::from_state(snapshot);
		if(!(original == restored)) return false;
		for(size_t i = 0; i < 32; ++i){
			if(original() != restored()) return false;
		}
		return true;
	}

	static_assert(state_api_round_trip<RomuDuoJr>());
	static_assert(state_api_round_trip<Konadare192>());
	static_assert(state_api_round_trip<PCG32>());
	static_assert(state_api_round_trip<Mwc8>());
	static_assert(state_api_round_trip<SmallFast16>());
	static_assert(state_api_round_trip<SmallFast32>());
	static_assert(state_api_round_trip<SmallFast64>());
	static_assert(state_api_round_trip<Xoshiro256SS>());
	static_assert(state_api_round_trip<QuarkBurst64>());
	static_assert(state_api_round_trip<Sirius64>());
	static_assert(state_api_round_trip<Mx3>());

	constexpr fixed_array<uint32_t, 6> pcg32_reference{{
		0xa15c02b7, 0x7b47f409, 0xba1d3330,
		0x83d2f293, 0xbfa4784b, 0xcbed606e
	}};

	// Values published by the original PCG32 implementation for seed 42, stream 54.
	// https://www.pcg-random.org/using-pcg-c-basic.html
	// PCG32 mixes its seed and stream and the original doesn't, so repeat the original's seeding here.
	constexpr PCG32 pcg32_seeded_as_original(uint64_t seed, uint64_t stream) noexcept{
		const uint64_t inc = (stream << 1u) | 1u;
		return PCG32::from_state({(inc + seed) * 6364136223846793005ULL + inc, inc});
	}
	static_assert(arrays_equal(prng_outputs(pcg32_seeded_as_original(42u, 54u)), pcg32_reference));
	static_assert(PCG32{42u, 54u} == pcg32_seeded_as_original(rnd::seed::mix(42u + rnd::seed::mix(54u)), 54u));

	constexpr fixed_array<uint64_t, 6> quarkburst64_reference{{
		0x0000060020000002ULL, 0x0403F68CF7217209ULL,
		0xE1C95D285697B7AFULL, 0x394DE3E1A9574CE0ULL,
		0x717616275935DAEFULL, 0x03745D2F175D0105ULL
	}};

	static_assert(
		arrays_equal(prng_outputs(QuarkBurst64::from_state(QuarkBurst64::state_type{1, 2, 3})), quarkburst64_reference),
		"QuarkBurst64 output does not match the archived reference implementation"
	);

	// First six outputs of Matteo Zapparoli's C implementation with state zero.
	// https://github.com/matteo65/Sirius64/blob/main/C/sirius64.c
	constexpr fixed_array<uint64_t, 6> sirius64_reference{{
		0x957B2503714CA910ULL, 0x2A7FDE2E09C8941CULL,
		0xCE671D214E835218ULL, 0x930A3C5C13912838ULL,
		0xCEF2ED2585332F5EULL, 0x7243290EFB342F0BULL
	}};
	static_assert(arrays_equal(prng_outputs(Sirius64::from_state({0})), sirius64_reference));
	static_assert(Sirius64::from_state({UINT64_MAX})() == 0xABE5ED16009A2D58ULL);

	// Skipping 2^64 - 1 draws leaves one step to the initial state.
	static_assert([]{
		Sirius64 rng = Sirius64::from_state({0});
		rng.discard(UINT64_MAX);
		return rng.next() == 0 && rng.state().state == 0;
	}());

	// Mx3: skipping 2^64 - 1 draws leaves one step to the initial state.
	static_assert([]{
		const Mx3 start{0};
		Mx3 rng = start;
		rng.discard(UINT64_MAX);
		if(rng == start) return false;
		(void) rng.next();
		return rng == start;
	}());

	// Original RomuDuoJr transition from Mark Overton's 2020 reference code.
	// https://www.romu-random.org/code.c
	struct romu_state{
		uint64_t x;
		uint64_t y;
	};

	constexpr uint64_t romu_next(romu_state& state) noexcept{
		const uint64_t previous_x = state.x;
		state.x = 15241094284759029579ULL * state.y;
		state.y -= previous_x;
		state.y = (state.y << 27) | (state.y >> 37);
		return previous_x;
	}

	constexpr auto romu_reference_outputs(){
		romu_state state{123, 0};
		fixed_array<uint64_t, 6> out{};
		for(size_t i = 0; i < 6; ++i) out[i] = romu_next(state);
		return out;
	}

	static_assert(
		arrays_equal(prng_outputs(RomuDuoJr::from_state(RomuDuoJr::state_type{123, 0})), romu_reference_outputs()),
		"RomuDuoJr output does not match the original reference implementation"
	);

	// RomuDuoJr seeding, written independently of the engine: six steps of
	// Overton's transition, each after folding the upper half of y into the lower.
	constexpr RomuDuoJr expected_romuduojr(uint64_t seed) noexcept{
		romu_state state{0x9E3779B97F4A7C15ULL, seed};
		for(int i = 0; i < 6; ++i){
			state.y ^= state.y >> 32;
			(void) romu_next(state);
		}
		return RomuDuoJr::from_state({state.x, state.y});
	}

	// Run the seeding backwards to recover the seed. That this works shows that
	// no two seeds share a starting state.
	constexpr uint64_t romuduojr_recover_seed(RomuDuoJr::state_type state) noexcept{
		uint64_t inverse = 1; // of the multiplier, by Newton's method
		for(int i = 0; i < 6; ++i) inverse *= 2 - 15241094284759029579ULL * inverse;
		for(int i = 0; i < 6; ++i){
			const uint64_t previous_y = state.x * inverse;
			state.x = previous_y - ((state.y >> 27) | (state.y << 37));
			state.y = previous_y ^ (previous_y >> 32);
		}
		return state.x == 0x9E3779B97F4A7C15ULL ? state.y : ~state.y; // a wrong x must not pass
	}

	constexpr bool romuduojr_seed_maps_to_reference(uint64_t seed) noexcept{
		RomuDuoJr reseeded{};
		reseeded.seed(seed);
		return RomuDuoJr{seed} == expected_romuduojr(seed) && reseeded == RomuDuoJr{seed}
			&& romuduojr_recover_seed(RomuDuoJr{seed}.state()) == seed;
	}
	static_assert(romuduojr_seed_maps_to_reference(0));
	static_assert(romuduojr_seed_maps_to_reference(1));
	static_assert(romuduojr_seed_maps_to_reference(42));
	static_assert(romuduojr_seed_maps_to_reference(uint64_t{1} << 63));
	static_assert(romuduojr_seed_maps_to_reference(0xFEEDFACEFEEDFACEULL));
	static_assert(romuduojr_seed_maps_to_reference(UINT64_MAX));
	static_assert(RomuDuoJr{} == RomuDuoJr{0xFEEDFACEFEEDFACEULL});

	static_assert(RomuDuoJr{uint64_t{0}} != RomuDuoJr{UINT64_MAX});
	static_assert(RomuDuoJr{uint32_t{42}} == RomuDuoJr{uint64_t{42}});

	// Bob Jenkins' Small Fast reference implementation.
	// https://burtleburtle.net/bob/rand/smallprng.html
	struct jsf32_state{
		uint32_t a, b, c, d;
	};

	constexpr uint32_t jsf32_next(jsf32_state& state) noexcept{
		const uint32_t e = state.a - rnd::detail::rotl(state.b, 27);
		state.a = state.b ^ rnd::detail::rotl(state.c, 17);
		state.b = state.c + state.d;
		state.c = state.d + e;
		state.d = e + state.a;
		return state.d;
	}

	constexpr jsf32_state jsf32_init(uint32_t seed) noexcept{
		jsf32_state state{0xf1ea5eedu, seed, seed, seed};
		for(unsigned i = 0; i < 20; ++i) jsf32_next(state);
		return state;
	}

	constexpr auto jsf32_reference_outputs(){
		auto state = jsf32_init(123);
		fixed_array<uint32_t, 6> out{};
		for(size_t i = 0; i < 6; ++i) out[i] = jsf32_next(state);
		return out;
	}

	static_assert(
		arrays_equal(prng_outputs(SmallFast32{uint32_t{123}}), jsf32_reference_outputs()),
		"SmallFast32 output does not match Bob Jenkins' reference implementation"
	);

	// SmallFast32 seed-to-state mapping. These checks are separate from the
	// transition checks above: they pin how a numeric seed becomes raw state.
	// Seeds up to UINT32_MAX use Jenkins' {0xf1ea5eed, s, s, s}; wider seeds
	// use {0xf1ea5eed, lo, hi, lo ^ hi}. Both then discard 20 draws.
	constexpr jsf32_state jsf32_expected_seed_state(uint64_t seed) noexcept{
		const auto lo = static_cast<uint32_t>(seed);
		const auto hi = static_cast<uint32_t>(seed >> 32);
		jsf32_state state{0xf1ea5eedu, lo, hi != 0 ? hi : lo, lo ^ hi};
		for(unsigned i = 0; i < 20; ++i) jsf32_next(state);
		return state;
	}

	constexpr bool small_fast32_state_is(const SmallFast32& rng, jsf32_state expected) noexcept{
		const auto s = rng.state();
		return s.a == expected.a && s.b == expected.b && s.c == expected.c && s.d == expected.d;
	}

	constexpr bool small_fast32_seed_maps_to_reference(uint64_t seed) noexcept{
		SmallFast32 reseeded{};
		reseeded.seed(seed);
		return small_fast32_state_is(SmallFast32{seed}, jsf32_expected_seed_state(seed))
			&& reseeded == SmallFast32{seed};
	}

	static_assert(small_fast32_seed_maps_to_reference(0));
	static_assert(small_fast32_seed_maps_to_reference(1));
	static_assert(small_fast32_seed_maps_to_reference(42));
	static_assert(small_fast32_seed_maps_to_reference(UINT32_MAX));
	static_assert(small_fast32_seed_maps_to_reference(uint64_t{1} << 32));
	static_assert(small_fast32_seed_maps_to_reference((uint64_t{1} << 32) + 42));
	static_assert(small_fast32_seed_maps_to_reference(uint64_t{1} << 63));
	static_assert(small_fast32_seed_maps_to_reference(UINT64_MAX));

	// Equal numeric seeds give equal state regardless of the caller's width.
	static_assert(SmallFast32{uint8_t{42}} == SmallFast32{uint64_t{42}});
	static_assert(SmallFast32{uint16_t{42}} == SmallFast32{uint64_t{42}});
	static_assert(SmallFast32{uint32_t{42}} == SmallFast32{uint64_t{42}});
	static_assert(SmallFast32{uint32_t{UINT32_MAX}} == SmallFast32{uint64_t{UINT32_MAX}});
	static_assert(SmallFast32{} == SmallFast32{uint32_t{0xBADC0FFEu}});

	// Seeds that share a low half stay distinct, including across the 32-bit boundary.
	static_assert(SmallFast32{uint64_t{42}} != SmallFast32{(uint64_t{1} << 32) + 42});
	static_assert(SmallFast32{uint64_t{0}} != SmallFast32{uint64_t{1} << 32});
	static_assert(SmallFast32{uint64_t{1} << 63} != SmallFast32{uint64_t{1} << 62});
	// hi == lo is the one wide case where c equals the narrow mapping; d differs.
	static_assert(SmallFast32{uint64_t{42}} != SmallFast32{(uint64_t{42} << 32) | 42});

	// Pinned wide-seed sequence. A change here changes users' replayed sequences.
	constexpr fixed_array<uint32_t, 6> small_fast32_wide_seed_outputs{{
		0x87887920, 0xDBDF2B93, 0x76482E39,
		0x4D60BD6C, 0x0DA7634E, 0x0A2DB68D
	}};
	static_assert(arrays_equal(prng_outputs(SmallFast32{(uint64_t{1} << 32) + 42}), small_fast32_wide_seed_outputs));

	// First outputs from Melissa O'Neill's jsf16 reference implementation
	// after seeding with 123 and performing its 20 warm-up rounds.
	// https://gist.github.com/imneme/85cff47d4bad8de6bdeb671f9c76c814
	constexpr fixed_array<uint16_t, 6> jsf16_reference{{
		0x9d85, 0x0420, 0x9bf2, 0x9f3a, 0xbdab, 0x2bbe
	}};

	static_assert(
		arrays_equal(prng_outputs(SmallFast16{uint16_t{123}}), jsf16_reference),
		"SmallFast16 output does not match Melissa O'Neill's reference implementation"
	);


	// SmallFast16's seed-to-state mapping, written independently of the engine's
	// own helper: {0x5EED ^ w3, w0, w0 ^ w1, w0 ^ w2} over the seed's 16-bit words,
	// then 20 discards. The single seed that would give all zeros uses seed 0's state.
	constexpr SmallFast16 expected_small_fast16(uint64_t seed) noexcept{
		const auto w0 = static_cast<uint16_t>(seed);
		SmallFast16::state_type state{
			static_cast<uint16_t>(0x5eedu ^ (seed >> 48)), w0,
			static_cast<uint16_t>(w0 ^ static_cast<uint16_t>(seed >> 16)),
			static_cast<uint16_t>(w0 ^ static_cast<uint16_t>(seed >> 32))
		};
		if((state.a | state.b | state.c | state.d) == 0) state.a = 0x5eedu;
		auto rng = SmallFast16::from_state(state);
		rng.discard(20);
		return rng;
	}

	template <class Engine, class Expected>
	constexpr bool narrow_seed_maps_to_reference(uint64_t seed, Expected expected) noexcept{
		Engine reseeded{};
		reseeded.seed(seed);
		return Engine{seed} == expected(seed) && reseeded == Engine{seed};
	}

	constexpr uint64_t narrow_seed_cases[] = {
		0, 1, 123, 255, 256, 0xFFFF, 0x10000, UINT32_MAX,
		uint64_t{1} << 32, (uint64_t{1} << 32) + 42, uint64_t{1} << 63, UINT64_MAX,
		0x5EED000000000000ULL     // SmallFast16's all-zero case
	};

	constexpr bool narrow_seed_mappings_match(){
		for(const uint64_t seed : narrow_seed_cases){
			if(!narrow_seed_maps_to_reference<SmallFast16>(seed, expected_small_fast16)) return false;
		}
		return true;
	}
	static_assert(narrow_seed_mappings_match());

	// Small seeds keep the native reference initialization.
	static_assert(SmallFast16{uint64_t{123}} == SmallFast16{uint16_t{123}});

	// Equal numeric seeds give equal state regardless of the caller's width.
	static_assert(SmallFast16{uint16_t{UINT16_MAX}} == SmallFast16{uint64_t{UINT16_MAX}});
	static_assert(SmallFast16{uint32_t{0x12345678u}} == SmallFast16{uint64_t{0x12345678u}});

	// The default is unchanged: the reference seed 0xBADC.
	static_assert(SmallFast16{} == SmallFast16{uint16_t{0xBADC}});

	// Bits above the native seed width now reach the state.
	static_assert(SmallFast16{uint64_t{42}} != SmallFast16{uint64_t{42 + 65536}});
	static_assert(SmallFast16{uint64_t{42}} != SmallFast16{(uint64_t{1} << 48) + 42});

	// The all-zero case shares seed 0's state instead of producing a stuck engine.
	static_assert(SmallFast16{uint64_t{0x5EED000000000000ULL}} == SmallFast16{uint64_t{0}});

	// Pinned wide-seed sequence. A change here changes users' replayed sequences.
	static_assert(arrays_equal(prng_outputs(SmallFast16{(uint64_t{1} << 32) + 42}),
		fixed_array<uint16_t, 6>{{0x7984, 0x7BD6, 0x4261, 0xFB52, 0xB2A9, 0xD630}}));

	// Mwc8 against the same generator as one 48-bit number: the carry on top, then
	// the state bytes from newest to oldest. The seeds go through a check of their
	// own below, with values from a separate Python version.
	constexpr bool mwc8_matches_one_big_number(){
		Mwc8 rng{uint64_t{123}};
		const auto start = rng.state();
		uint64_t n = uint64_t{start.carry} << 40 | uint64_t{start.x0} << 32 | uint64_t{start.x1} << 24 |
			uint64_t{start.x2} << 16 | uint64_t{start.x3} << 8 | start.x4;
		for(int i = 0; i < 1000; ++i){
			const uint64_t product = 209 * (n & 0xFF);
			const auto expected = static_cast<uint8_t>(((n >> 16 ^ n >> 24) & 0xFF) + ((n >> 32 ^ product >> 8) & 0xFF));
			n = (n >> 8) + (product << 32);
			if(rng() != expected) return false;
		}
		return true;
	}
	static_assert(mwc8_matches_one_big_number());

	static_assert(arrays_equal(prng_outputs(Mwc8{uint64_t{0}}),
		fixed_array<uint8_t, 6>{{0xB8, 0x4A, 0x2E, 0xC1, 0xFD, 0x8D}}));
	static_assert(arrays_equal(prng_outputs(Mwc8{uint64_t{123}}),
		fixed_array<uint8_t, 6>{{0xBA, 0xE8, 0x15, 0x1E, 0xB9, 0x9D}}));
	static_assert(arrays_equal(prng_outputs(Mwc8{(uint64_t{1} << 32) + 42}),
		fixed_array<uint8_t, 6>{{0xA6, 0x44, 0x1D, 0x87, 0xE5, 0xC3}}));
	static_assert(arrays_equal(prng_outputs(Mwc8{UINT64_MAX}),
		fixed_array<uint8_t, 6>{{0x10, 0x19, 0x46, 0xF2, 0x72, 0x32}}));

	struct jsf64_state{
		uint64_t a, b, c, d;
	};

	constexpr uint64_t jsf64_next(jsf64_state& state) noexcept{
		const uint64_t e = state.a - rnd::detail::rotl(state.b, 7);
		state.a = state.b ^ rnd::detail::rotl(state.c, 13);
		state.b = state.c + rnd::detail::rotl(state.d, 37);
		state.c = state.d + e;
		state.d = e + state.a;
		return state.d;
	}

	constexpr jsf64_state jsf64_init(uint64_t seed) noexcept{
		jsf64_state state{0xf1ea5eedu, seed, seed, seed};
		for(unsigned i = 0; i < 20; ++i) jsf64_next(state);
		return state;
	}

	constexpr auto jsf64_reference_outputs(){
		auto state = jsf64_init(123);
		fixed_array<uint64_t, 6> out{};
		for(size_t i = 0; i < 6; ++i) out[i] = jsf64_next(state);
		return out;
	}

	static_assert(
		arrays_equal(prng_outputs(SmallFast64{123}), jsf64_reference_outputs()),
		"SmallFast64 output does not match Bob Jenkins' reference implementation"
	);

	// Original xoshiro256** 1.0 transition by David Blackman and Sebastiano Vigna.
	// https://prng.di.unimi.it/xoshiro256starstar.c
	constexpr uint64_t xoshiro_next(fixed_array<uint64_t, 4>& state) noexcept{
		const uint64_t result = rnd::detail::rotl(state[1] * 5, 7) * 9;
		const uint64_t shifted = state[1] << 17;
		state[2] ^= state[0];
		state[3] ^= state[1];
		state[1] ^= state[2];
		state[0] ^= state[3];
		state[2] ^= shifted;
		state[3] = rnd::detail::rotl(state[3], 45);
		return result;
	}

	constexpr fixed_array<uint64_t, 4> xoshiro_initial_state{{
		0xFEEDFACECAFEBEEFULL, 0, 0, 0
	}};

	constexpr auto xoshiro_reference_outputs(){
		auto state = xoshiro_initial_state;
		fixed_array<uint64_t, 6> out{};
		for(size_t i = 0; i < 6; ++i) out[i] = xoshiro_next(state);
		return out;
	}

	static_assert(
		arrays_equal(prng_outputs(Xoshiro256SS::from_state(Xoshiro256SS::state_type{
			xoshiro_initial_state[0], xoshiro_initial_state[1],
			xoshiro_initial_state[2], xoshiro_initial_state[3]
		})), xoshiro_reference_outputs()),
		"Xoshiro256SS output does not match the original reference implementation"
	);

	// Reference transcription of Pelle Evensen's konadare192px++ transition
	// and the seed expansion used by this port.
	struct konadare_state{
		uint64_t a, b, c;
	};

	constexpr uint64_t konadare_mix(uint64_t x, uint64_t c) noexcept{
		for(uint64_t i = 0; i < 5; ++i){
				x ^= rnd::detail::rotr(x, 25) ^ rnd::detail::rotr(x, 49);
			c += 0xBB67AE8584CAA73BULL + (c << 15) + (c << 7) + i;
			c ^= (c >> 47) ^ (c >> 23);
			x += c;
			x ^= (x >> 11) ^ (x >> 3);
		}
		return x;
	}

	constexpr konadare_state konadare_init(uint64_t seed) noexcept{
		konadare_state state{seed, seed + 1, seed + 2};
		for(int round = 0; round < 2; ++round){
			const uint64_t a = konadare_mix(state.a, state.c);
			const uint64_t b = konadare_mix(state.b, state.a);
			const uint64_t c = konadare_mix(state.c, state.b);
			state = {a, b, c};
		}
		if((state.a | state.b | state.c) == 0) state.a = 0x3C6EF372FE94F82BULL;
		return state;
	}

	constexpr uint64_t konadare_next(konadare_state& state) noexcept{
		const uint64_t output = state.b ^ state.c;
		const uint64_t a = state.a ^ (state.a >> 32);
		state.a += 0xBB67AE8584CAA73BULL;
		state.b = rnd::detail::rotr(state.b + a, 11);
		state.c = rnd::detail::rotl(state.c + state.b, 8);
		return output;
	}

	constexpr auto konadare_reference_outputs(){
		auto state = konadare_init(123);
		fixed_array<uint64_t, 6> out{};
		for(size_t i = 0; i < 6; ++i) out[i] = konadare_next(state);
		return out;
	}

	static_assert(
		arrays_equal(prng_outputs(Konadare192{123}), konadare_reference_outputs()),
		"Konadare192 output does not match its reference transcription"
	);
}

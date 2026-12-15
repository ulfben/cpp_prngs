#pragma once
#include <rnd/engines/konadare192.hpp>
#include <rnd/engines/pcg32.hpp>
#include <rnd/engines/quarkburst64.hpp>
#include <rnd/engines/romuduojr.hpp>
#include <rnd/engines/sirius64.hpp>
#include <rnd/engines/small_fast8.hpp>
#include <rnd/engines/small_fast16.hpp>
#include <rnd/engines/small_fast32.hpp>
#include <rnd/engines/small_fast64.hpp>
#include <rnd/engines/xorshift32star8.hpp>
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
	static_assert(state_api_round_trip<SmallFast8>());
	static_assert(state_api_round_trip<SmallFast16>());
	static_assert(state_api_round_trip<SmallFast32>());
	static_assert(state_api_round_trip<SmallFast64>());
	static_assert(state_api_round_trip<XorShift32Star8>());
	static_assert(state_api_round_trip<Xoshiro256SS>());
	static_assert(state_api_round_trip<QuarkBurst64>());
	static_assert(state_api_round_trip<Sirius64>());

	constexpr fixed_array<uint32_t, 6> pcg32_reference{{
		0xa15c02b7, 0x7b47f409, 0xba1d3330,
		0x83d2f293, 0xbfa4784b, 0xcbed606e
	}};

	// Values published by the original PCG32 implementation for seed 42, stream 54.
	// https://www.pcg-random.org/using-pcg-c-basic.html
	static_assert(arrays_equal(prng_outputs(PCG32{42u, 54u}), pcg32_reference));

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
	static_assert(arrays_equal(prng_outputs(Sirius64{0}), sirius64_reference));
	static_assert(Sirius64{UINT64_MAX}() == 0xABE5ED16009A2D58ULL);

	// Skipping 2^64 - 1 draws leaves one step to the initial state.
	static_assert([]{
		Sirius64 rng{0};
		rng.discard(UINT64_MAX);
		return rng.next() == 0 && rng.state().state == 0;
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

	// RomuDuoJr seeding, transcribed from Rhet Butler's xromu2jr initializer:
	// https://github.com/Almightygir/rhet_RNG/blob/main/xromu2jr.h
	constexpr RomuDuoJr expected_romuduojr(uint64_t s) noexcept{
		uint64_t x = 0x9E6C63D0676A9A99ULL;
		uint64_t y = static_cast<uint64_t>(!s) - s;
		y *= x;
		y ^= y >> 23 ^ y >> 51;
		y *= x;
		x *= y << 27 | y >> 37;
		y ^= y >> 23 ^ y >> 51;
		return RomuDuoJr::from_state({x, y});
	}

	constexpr bool romuduojr_seed_maps_to_butler(uint64_t seed) noexcept{
		RomuDuoJr reseeded{};
		reseeded.seed(seed);
		return RomuDuoJr{seed} == expected_romuduojr(seed) && reseeded == RomuDuoJr{seed};
	}
	static_assert(romuduojr_seed_maps_to_butler(0));
	static_assert(romuduojr_seed_maps_to_butler(1));
	static_assert(romuduojr_seed_maps_to_butler(42));
	static_assert(romuduojr_seed_maps_to_butler(uint64_t{1} << 63));
	static_assert(romuduojr_seed_maps_to_butler(0xFEEDFACEFEEDFACEULL));
	static_assert(romuduojr_seed_maps_to_butler(UINT64_MAX));
	static_assert(RomuDuoJr{} == RomuDuoJr{0xFEEDFACEFEEDFACEULL});

	// Seeds that differ only in the top bit stay distinct; 0 and UINT64_MAX
	// are the one documented pair that shares a state.
	static_assert(RomuDuoJr{uint64_t{1}} != RomuDuoJr{(uint64_t{1} << 63) | 1});
	static_assert(RomuDuoJr{uint64_t{0}} != RomuDuoJr{uint64_t{1} << 63});
	static_assert(RomuDuoJr{uint64_t{0}} == RomuDuoJr{UINT64_MAX});
	static_assert(RomuDuoJr{uint32_t{42}} == RomuDuoJr{uint64_t{42}});

	// Pinned sequence. A change here changes users' replayed sequences.
	static_assert(arrays_equal(prng_outputs(RomuDuoJr{uint64_t{42}}), fixed_array<uint64_t, 6>{{
		0x4674A0BDB89BD55CULL, 0xB10C1A5B4C225231ULL, 0xCBC636854492769DULL,
		0xED7522F8509CBFA0ULL, 0x169C6E8EF63E5DA1ULL, 0x25BF1A175720816BULL
	}}));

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

	// First outputs from Melissa O'Neill's jsf8 reference implementation
	// after seeding with 123 and performing its 20 warm-up rounds.
	// https://gist.github.com/imneme/85cff47d4bad8de6bdeb671f9c76c814
	constexpr fixed_array<uint8_t, 6> jsf8_reference{{
		0xca, 0xca, 0xdf, 0x62, 0xeb, 0x38
	}};

	static_assert(
		arrays_equal(prng_outputs(SmallFast8{uint8_t{123}}), jsf8_reference),
		"SmallFast8 output does not match Melissa O'Neill's reference implementation"
	);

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

	// First outputs from M.E. O'Neill's xorshift32star8 parameter set A,
	// starting from raw state 123. Output is multiplied before state advances.
	// https://gist.github.com/imneme/9b769cefccac1f2bd728596da3a856dd
	constexpr fixed_array<uint8_t, 6> xorshift32star8_reference{{
		0xf2, 0x72, 0x37, 0x2e, 0xd4, 0x80
	}};

	static_assert(
		arrays_equal(prng_outputs(XorShift32Star8::from_state(XorShift32Star8::state_type{123})), xorshift32star8_reference),
		"XorShift32Star8 output does not match M.E. O'Neill's reference implementation"
	);
	static_assert(XorShift32Star8{uint32_t{0}} == XorShift32Star8{});

	// Seed-to-state mappings for the narrow engines, written independently of
	// the engines' own helpers. SmallFast8 and XorShift32Star8 first fold the
	// 64-bit seed to 32 bits: lo ^ hi * 0x9E3779B9.
	constexpr uint32_t expected_fold(uint64_t seed) noexcept{
		return static_cast<uint32_t>(seed) ^ (static_cast<uint32_t>(seed >> 32) * 0x9E3779B9u);
	}

	// SmallFast8: {0xED ^ v3, v0, v0 ^ v1, v0 ^ v2} over the folded bytes, then
	// 20 discards. The single seed that would give all zeros uses seed 0's state.
	constexpr SmallFast8 expected_small_fast8(uint64_t seed) noexcept{
		const uint32_t v = expected_fold(seed);
		const auto v0 = static_cast<uint8_t>(v);
		SmallFast8::state_type state{
			static_cast<uint8_t>(0xEDu ^ (v >> 24)), v0,
			static_cast<uint8_t>(v0 ^ static_cast<uint8_t>(v >> 8)),
			static_cast<uint8_t>(v0 ^ static_cast<uint8_t>(v >> 16))
		};
		if((state.a | state.b | state.c | state.d) == 0) state.a = 0xEDu;
		auto rng = SmallFast8::from_state(state);
		const auto start = rng;
		for(int i = 0; i < 20; ++i){
			rng.next();
			if(rng == start) return expected_small_fast8(0); // loop of 20 states or fewer
		}
		return rng;
	}

	// SmallFast16: the same layout over 16-bit words of the unfolded seed.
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

	// XorShift32Star8: the folded seed, scrambled by Wellons' lowbias32, is the
	// state; zero uses the default.
	constexpr uint32_t expected_lowbias32(uint32_t x) noexcept{
		x ^= x >> 16;
		x *= 0x7feb352du;
		x ^= x >> 15;
		x *= 0x846ca68bu;
		x ^= x >> 16;
		return x;
	}

	constexpr XorShift32Star8 expected_xorshift32star8(uint64_t seed) noexcept{
		const uint32_t v = expected_lowbias32(expected_fold(seed));
		return v != 0 ? XorShift32Star8::from_state({v}) : XorShift32Star8{};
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
		0xED000000u,              // SmallFast8's all-zero case
		0x5EED000000000000ULL,    // SmallFast16's all-zero case
		(uint64_t{1} << 32) | 0x9E3779B9u // folds to zero
	};

	constexpr bool narrow_seed_mappings_match(){
		for(const uint64_t seed : narrow_seed_cases){
			if(!narrow_seed_maps_to_reference<SmallFast8>(seed, expected_small_fast8)) return false;
			if(!narrow_seed_maps_to_reference<SmallFast16>(seed, expected_small_fast16)) return false;
			if(!narrow_seed_maps_to_reference<XorShift32Star8>(seed, expected_xorshift32star8)) return false;
		}
		return true;
	}
	static_assert(narrow_seed_mappings_match());

	// Small seeds keep the native reference initialization (SmallFast engines);
	// XorShift32Star8 scrambles every seed.
	static_assert(SmallFast8{uint64_t{123}} == SmallFast8{uint8_t{123}});
	static_assert(SmallFast16{uint64_t{123}} == SmallFast16{uint16_t{123}});
	static_assert(XorShift32Star8{uint64_t{123}} == XorShift32Star8::from_state({expected_lowbias32(123)}));

	// Equal numeric seeds give equal state regardless of the caller's width.
	static_assert(SmallFast8{uint8_t{200}} == SmallFast8{uint64_t{200}});
	static_assert(SmallFast8{uint32_t{UINT32_MAX}} == SmallFast8{uint64_t{UINT32_MAX}});
	static_assert(SmallFast16{uint16_t{UINT16_MAX}} == SmallFast16{uint64_t{UINT16_MAX}});
	static_assert(SmallFast16{uint32_t{0x12345678u}} == SmallFast16{uint64_t{0x12345678u}});
	static_assert(XorShift32Star8{uint16_t{0xBEEF}} == XorShift32Star8{uint64_t{0xBEEF}});
	static_assert(XorShift32Star8{uint32_t{UINT32_MAX}} == XorShift32Star8{uint64_t{UINT32_MAX}});

	// Defaults are unchanged: the reference seeds 0xDC, 0xBADC and O'Neill's default state.
	static_assert(SmallFast8{} == SmallFast8{uint8_t{0xDC}});
	static_assert(SmallFast16{} == SmallFast16{uint16_t{0xBADC}});

	// Bits above the native seed width now reach the state.
	static_assert(SmallFast8{uint64_t{42}} != SmallFast8{uint64_t{42 + 256}});
	static_assert(SmallFast8{uint64_t{42}} != SmallFast8{(uint64_t{1} << 32) + 42});
	static_assert(SmallFast8{uint64_t{0}} != SmallFast8{(uint64_t{1} << 32) | 1});
	static_assert(SmallFast16{uint64_t{42}} != SmallFast16{uint64_t{42 + 65536}});
	static_assert(SmallFast16{uint64_t{42}} != SmallFast16{(uint64_t{1} << 48) + 42});
	static_assert(XorShift32Star8{uint64_t{42}} != XorShift32Star8{(uint64_t{1} << 32) + 42});
	static_assert(XorShift32Star8{uint64_t{0}} != XorShift32Star8{(uint64_t{1} << 32) | 1});

	// SmallFast8 seeds on loops of 10 states or fewer, found by mapping all 2^32
	// states. Bounded draws could reject every value on such a loop and never
	// return, so these seeds use seed 0's state. The first is a fixed point
	// that would output 0xB4 forever.
	constexpr uint32_t small_fast8_tiny_loop_seeds[] = {
		0x56D5CC61u,
		0x193D3808u, 0xE68A7C65u,
		0x9A4E7DCCu, 0x3A865333u, 0xD8B33315u,
		0xBE1C6C80u, 0xA3286688u, 0x8B2D538Eu,
		0x6589BBDDu, 0x56329BBAu, 0x454767A9u, 0xA826FFBCu,
		0x2C162D54u, 0x2E67E0BBu, 0xE36D1F37u, 0x58D77882u, 0xC0924A4Fu,
		0xF24C8EE2u, 0xC964121Au, 0x770CE886u, 0x8D15EFF8u, 0x64FC5804u
	};

	constexpr bool small_fast8_tiny_loops_use_seed_zero(){
		for(const uint32_t seed : small_fast8_tiny_loop_seeds){
			if(SmallFast8{uint64_t{seed}} != SmallFast8{uint64_t{0}}) return false;
			if(SmallFast8{uint64_t{seed}} != expected_small_fast8(seed)) return false;
		}
		return true;
	}
	static_assert(small_fast8_tiny_loops_use_seed_zero());

	// The all-zero cases share seed 0's state instead of producing a stuck engine.
	static_assert(SmallFast8{uint64_t{0xED000000u}} == SmallFast8{uint64_t{0}});
	static_assert(SmallFast16{uint64_t{0x5EED000000000000ULL}} == SmallFast16{uint64_t{0}});
	static_assert(XorShift32Star8{(uint64_t{1} << 32) | 0x9E3779B9u} == XorShift32Star8{});
	static_assert(XorShift32Star8{uint64_t{0}} == XorShift32Star8{});

	// Pinned wide-seed sequences. A change here changes users' replayed sequences.
	static_assert(arrays_equal(prng_outputs(SmallFast8{(uint64_t{1} << 32) + 42}),
		fixed_array<uint8_t, 6>{{0x06, 0xF3, 0x10, 0xCA, 0x50, 0x26}}));
	static_assert(arrays_equal(prng_outputs(SmallFast16{(uint64_t{1} << 32) + 42}),
		fixed_array<uint16_t, 6>{{0x7984, 0x7BD6, 0x4261, 0xFB52, 0xB2A9, 0xD630}}));
	static_assert(arrays_equal(prng_outputs(XorShift32Star8{(uint64_t{1} << 32) + 42}),
		fixed_array<uint8_t, 6>{{0xAF, 0xCE, 0x61, 0xD8, 0x08, 0x9B}}));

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

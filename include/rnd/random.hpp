#pragma once

#include "detail/compat.hpp"
#include "detail/contract.hpp"
#include "detail/portable_wide_multiply.hpp" //for constexpr and portable 128-bit multiplication
#include <assert.h> // internal invariants only; preconditions use RND_DETAIL_REQUIRE
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

// This is an RNG interface that wraps around any engine that meets the RandomBitEngine requirements.
// It provides useful functions for generating values, including integers, floating-point numbers, weighted picks,
// as well as methods for Gaussian distribution, coin flips (with odds), picking from collections (index or element), etc.
//
// detail::compat isolates the small portability differences needed to keep this
// implementation shared between full standard-library environments and more
// constrained C++17 environments such as Arduino AVR. Where the standard library
// provides the required facilities, the compatibility layer simply forwards to
// them; otherwise it supplies the minimal equivalents needed by Random.
//
// Source: https://github.com/ulfben/cpp_prngs/
// Demo is available on Compiler Explorer: https://compiler-explorer.com/z/v65Wd594M
// Benchmarks: https://github.com/ulfben/cpp_prngs/#performance-benchmarks

#include "concepts.hpp" // RandomBitEngine in C++20; empty in C++17

namespace rnd {

	template <class E>
	class Random final{
		using engine_result_type = typename E::result_type;
		static constexpr unsigned value_bits = detail::bit_width<engine_result_type>(); //same as: std::numeric_limits<typename E::result_type>::digits;

		// The fast range reduction below assumes that every bit pattern is a possible
		// engine result. These assertions say that contract directly and, unlike a
		// C++20 concept, still give a useful message when this header is used as C++17.
		static_assert(detail::supported_uint<engine_result_type>, "Random<E> requires an 8-, 16-, 32-, or 64-bit unsigned result_type");
		static_assert((E::min)() == engine_result_type{0},
			"Random<E> requires an engine whose minimum is zero");
		static_assert((E::max)() == static_cast<engine_result_type>(~engine_result_type{0}), // Set every bit to 1, equivalent to std::numeric_limits<engine_result_type>::max().
			"Random<E> requires an engine spanning its complete result_type");

		template <class T>
		static constexpr bool valid_weight_type = detail::supported_uint<T>;

		template <auto Bound>
		static constexpr uint64_t bounded_result_max =
			Bound > 0 ? static_cast<uint64_t>(Bound - 1) : uint64_t{0};

		template <auto Bound>
		using default_bounded_result_type = detail::conditional_t<
			bounded_result_max<Bound> <= detail::integral_max<engine_result_type>(),
			engine_result_type,
			detail::minimal_uint_t<bounded_result_max<Bound>>
		>;

	public:
		using engine_type = E;
		using result_type = typename E::result_type;
		using seed_type = typename E::seed_type;

		constexpr Random() noexcept = default; //the engine supplies its own sensible default seed.
		explicit constexpr Random(seed_type seed_value) noexcept : _engine(seed_value){}
		explicit constexpr Random(engine_type engine) noexcept : _engine(engine){}

		constexpr bool operator==(const Random& rhs) const noexcept{ return _engine == rhs._engine; }
		constexpr bool operator!=(const Random& rhs) const noexcept{ return !(*this == rhs); }

		// Direct engine access enables engine-specific operations and diagnostics.
		// For portable snapshots, use engine().state() and E::from_state(...);
		// never serialize the engine object's representation.
		constexpr const engine_type& engine() const noexcept{ return _engine; }
		constexpr engine_type& engine() noexcept{ return _engine; }

		constexpr void seed() noexcept{ _engine.seed(); } //restore the default-constructed state.
		constexpr void seed(seed_type value) noexcept{ _engine.seed(value); }

		// Advance the random engine n steps.
		// Some engines (like PCG32) can do this faster than linear time
		constexpr void discard(unsigned long long count) noexcept{ _engine.discard(count); }

		// Parentheses prevent expansion of Arduino's unfortunately common min/max macros... :/
		static constexpr result_type (min)() noexcept{
			return result_type{0};
		}

		static constexpr result_type (max)() noexcept{
			return (E::max)();
		}

		// --- raw values/bits ---

		// Produce one raw engine value in [min(), max()], inclusive.
		constexpr result_type next() noexcept{ return _engine(); }
		constexpr result_type operator()() noexcept{ return next(); }

		// Runtime bit extraction. Returns n random bits in the low end of T.
		// We take high bits from the engine because those are the bits most
		// small PRNGs are designed to make strongest. If T is wider than one engine
		// result, gather_high_bits() stitches together as many draws as are needed.
		template <class T = result_type>
		constexpr T bits(unsigned n) noexcept{
			static_assert(detail::supported_uint<T>, "Random::bits<T>() requires an 8-, 16-, 32-, or 64-bit unsigned type");
			RND_DETAIL_REQUIRE(n > 0 && n <= detail::bit_width<T>(), "Random::bits(n): n must be in [1, bit width of T].");
			if(n <= value_bits){
				return take_high_bits<T>(next(), n);
			}
			return gather_high_bits<T>(n);
		}

		// Bit extraction with a compile-time bit count.
		// Returns N random bits in the low end of T, with N known at compile time.
		// This can be more efficient than bits(unsigned), because the compiler can
		// specialize the code for the exact bit count and eliminate unused branches.
		template <unsigned N, class T = result_type>
		constexpr T bits() noexcept{
			static_assert(N > 0, "Random::bits<N>() needs at least one bit");
			static_assert(detail::supported_uint<T>, "Random::bits<N, T>() requires an 8-, 16-, 32-, or 64-bit unsigned type");
			static_assert(N <= detail::bit_width<T>(), "T cannot hold N bits");
			if constexpr(N <= value_bits){
				return take_high_bits<T>(next(), N);
			}else{
				return gather_high_bits<T, N>();
			}
		}

		// Convenience spelling for "fill a T with random bits".
		template <class T>
		constexpr T bits_as() noexcept{
			return bits<detail::bit_width<T>(), T>();
		}

		// Fill a buffer with random bit patterns, using the engine output efficiently
		// across the whole batch. This is useful when many raw random values are
		// needed and can avoid discarding unused bits from individual engine draws.
		// see normal_approx(mean, stddev) for an example use case.
		// 
		// The implementation looks branchy, but all width comparisons are compile-time
		// constants. For any given engine/T combination, if constexpr discards all but
		// one path, leaving simple fixed-width loops that compilers can optimize well.
		template <class T>
		constexpr void fill_bits(T* buffer, size_t count) noexcept{
			static_assert(detail::supported_uint<T>, "Random::fill_bits<T>() requires an 8-, 16-, 32-, or 64-bit unsigned type");
			if(count == 0){
				return;
			}
			RND_DETAIL_REQUIRE(buffer != nullptr, "Random::fill_bits(buffer, count): null buffer.");
			constexpr unsigned target_bits = detail::bit_width<T>();

			if constexpr(value_bits == target_bits){
				for(size_t i = 0; i < count; ++i){
					buffer[i] = static_cast<T>(next());
				}
			}else if constexpr(value_bits > target_bits){
				static_assert(value_bits % target_bits == 0, "Random::fill_bits<T>() requires evenly divisible bit widths");
				constexpr unsigned values_per_draw = value_bits / target_bits;
				size_t i{};
				while(i < count){
					const result_type value = next();
					for(unsigned part = 0; part < values_per_draw && i < count; ++part){
						const unsigned shift = value_bits - target_bits * (part + 1);
						buffer[i++] = static_cast<T>(value >> shift);
					}
				}
			}else{
				static_assert(target_bits % value_bits == 0, "Random::fill_bits<T>() requires evenly divisible bit widths");
				constexpr unsigned draws_per_value = target_bits / value_bits;
				for(size_t i = 0; i < count; ++i){
					T value{};
					for(unsigned part = 0; part < draws_per_value; ++part){
						value = static_cast<T>((value << value_bits) | static_cast<T>(next()));
					}
					buffer[i] = value;
				}
			}
		}

		// Derive a deterministic child generator by consuming enough parent output
		// to fill one seed. This generic operation does not promise independent or
		// non-overlapping streams; engines with stronger facilities expose those
		// operations separately.
		[[nodiscard]] constexpr Random child() noexcept{
			return Random{bits_as<seed_type>()};
		}

		// --- integers ---

		// Produce [0, bound) and return it as the bound's own type, so next(6)
		// gives an int and next(6u) an unsigned. Bounds are never converted to
		// another type on the way in: a conversion could silently shrink a bound
		// (300 becomes 44 in a uint8_t) or turn -1 into a huge positive one.
		// Instead, a zero or negative bound fails the check below, and a type
		// that isn't a fixed-width integer doesn't compile.
		//
		// Uses Lemire's multiply-high range reduction with its rejection step.
		// The rejection is necessary for non-power-of-two bounds: multiply-high
		// alone maps some source values to one result more often than others,
		// which is especially visible for narrow engines. The reduction width
		// depends only on bound and the engine (see reduction_bits()), so a wider
		// type does not force unnecessarily wide gathering.
		// See: https://lemire.me/blog/2016/06/27/a-fast-alternative-to-the-modulo-reduction/
		// The nearly-divisionless fast/slow-path arrangement is Lemire's runtime
		// algorithm. Finch's explanation is relevant to the constant-bound
		// specialization below: https://dotat.at/@/2025-03-05-lemire-inline.html
		template <class I, detail::enable_if_t<detail::supported_integer<I>, int> = 0>
		constexpr I next(I bound) noexcept{
			RND_DETAIL_REQUIRE(bound > 0, "Random::next(bound): bound must be positive.");
			using U = detail::unsigned_t<I>;
			return static_cast<I>(runtime_bounded_next(static_cast<U>(bound)));
		}

		template <class I, detail::enable_if_t<detail::supported_integer<I>, int> = 0>
		constexpr I operator()(I bound) noexcept{ return next(bound); }

		// Bounded generation with a bound known at compile time and an optional result type.
		// This lets the compiler specialize for Bound: 1 needs no random draw, powers of two
		// can use exact bit extraction, and other constant bounds use a rejection threshold
		// that is computed at compile time.
		template <auto Bound, class T = default_bounded_result_type<Bound>>
		constexpr T next() noexcept{
			static_assert(Bound > 0, "Random::next<Bound>(): bound must be positive");
			static_assert(detail::supported_integer<T>, "Random::next<Bound, T>() requires a supported fixed-width integer type");
			static_assert(bounded_result_max<Bound> <= detail::integral_max<T>(), "Bound is too large for return type T");
			if constexpr(Bound > 0){
				using U = detail::unsigned_t<T>;
				constexpr uint64_t wide_bound = static_cast<uint64_t>(Bound);
				if constexpr(Bound == 1){
					return T{0}; // The only possible result is 0, so no random draw is needed.
				}else if constexpr((wide_bound & (wide_bound - 1)) == 0){ // if Bound is a power of two, we can use a mask / bit-extract.
					return static_cast<T>(bits<detail::power_of_two_exponent(wide_bound), U>());
				}else{
					// Finch's constant-bound specialization: Bound is known here, so
					// the rejection threshold is folded at compile time and the loop
					// contains only the product, comparison, and occasional redraw.
					// It reduces at the same width as next(bound), whatever T is, so
					// both return the same values.
					using R = reduction_uint_t<reduction_bits(wide_bound)>;
					return static_cast<T>(bounded_next<R, static_cast<R>(Bound)>());
				}
			}else{
				// Keep invalid calls focused on the precondition diagnostic above.
				return T{0};
			}
		}

		// Integer in [lo, hi). between(x, x) returns x without drawing, which keeps
		// ranges like between(min_damage, max_damage) valid when both are equal.
		template <class I, detail::enable_if_t<detail::supported_integer<I>, int> = 0>
		constexpr I between(I lo, I hi) noexcept{
			if(!(lo < hi)){
				RND_DETAIL_REQUIRE(lo == hi, "Random::between(lo, hi): inverted range.");
				return lo; // between(x, x) is x
			}
			using U = detail::unsigned_t<I>; // (portable but) equivalent to std::make_unsigned_t<I>;
			const U bound = static_cast<U>(hi) - static_cast<U>(lo);
			const U offset = runtime_bounded_next(bound); // bound > 0 is already established above
			if constexpr(detail::supported_uint<I>){
				return static_cast<I>(static_cast<U>(lo) + offset);
			}else{
				return reconstruct_signed(lo, hi, offset);
			}
		}

		// --- floating point ---

		// Real in [0.0,1.0). We generate exactly the number of random bits that fit in
		// F's mantissa, so desktop binary64 double keeps its full precision while AVR's
		// 32-bit double naturally follows the binary32 path.
		//
		// Turning those bits into a real number is the platform-sensitive part. The
		// compatibility layer documents and selects among constexpr std::bit_cast,
		// runtime memcpy, and exact power-of-two scaling. Random only has to supply the
		// right bits—which keeps the actual RNG algorithm pleasantly easy to follow.
		template <class F = float>
		RND_DETAIL_FLOAT_CONSTEXPR F normalized() noexcept{
			static_assert(detail::supported_float<F>,
				"Random floating-point functions require IEEE-754 binary32 float or binary32/binary64 double");
			using real_type = detail::remove_cvref_t<F>; // What type of float are we really dealing with?
			using UInt = detail::unsigned_t<real_type>; // Pick wide enough unsigned int type for F
			constexpr unsigned mantissa_bits = detail::float_traits<real_type>::mantissa_bits; // Number of mantissa bits for F (e.g., 23 for float)
			const UInt mantissa = bits<mantissa_bits, UInt>();  // get random bits to fill the mantissa field
			return detail::unit_float_from_mantissa<real_type>(mantissa);
		}

		// Real in [-1.0, 1.0).
		template <class F = float>
		RND_DETAIL_FLOAT_CONSTEXPR F signed_norm() noexcept{
			static_assert(detail::supported_float<F>,
				"Random::signed_norm() requires a supported floating-point type");
			return F{2} * normalized<F>() - F{1}; // scale to [0.0, 2.0), then shift to [-1.0, 1.0)
		}

		// Real in [lo, hi). between(x, x) returns x.
		//
		// Even though normalized() is below 1, rounding can land the result on
		// exactly hi when the range is small next to the size of its numbers,
		// such as between(1000.0f, 1000.5f). Those rare draws return lo instead.
		template <class F, detail::enable_if_t<detail::supported_float<F>, int> = 0>
		RND_DETAIL_FLOAT_CONSTEXPR F between(F lo, F hi) noexcept{
			RND_DETAIL_REQUIRE(lo <= hi, "Random::between(lo, hi): inverted range or NaN.");
			const F value = lo + (hi - lo) * normalized<F>();
			return value == hi ? lo : value; // Rounding can land on hi.
		}

		// --- probability/distributions ---

		// A fair coin from the high bit of one engine result.
		constexpr bool coin_flip() noexcept{
			return bits<1, unsigned>() != 0;
		}

		// A weighted coin: true with the given probability. Values at or below 0
		// never come up true and values at or above 1 always do, so computed odds
		// that drift slightly out of range need no clamping.
		template <class F = float>
		RND_DETAIL_FLOAT_CONSTEXPR bool coin_flip(F probability) noexcept{
			static_assert(detail::supported_float<F>, "Random::coin_flip(probability) requires a supported floating-point type");
			return normalized<F>() < probability;
		}

		// This is the pleasantly simple Irwin-Hall approximation to a normal
		// distribution. The sum of twelve U(0,1) samples has mean 6 and variance
		// 1, so subtracting 6 and applying mean/stddev gives an approximate normal.
		// Its support is roughly six standard deviations on either side of mean.
		// See: https://en.wikipedia.org/wiki/Irwin-Hall_distribution
		//
		// Narrow engines use a 16-bit integer form to avoid repeatedly
		// constructing floating-point values from multiple engine draws. 
		// fill_bits() produces twelve 16-bit lanes, which are summed as integers
		// and converted to floating point only once. Benchmarks showed this to be
		// substantially faster for 8- and 16-bit engines, but slower for engines
		// 32 bits and wider.
		// 
		// 8-bit engine => 2.9x faster 
		// SmallFast16 => 3.9x faster 
		// SmallFast32 / QuarkBurst64 => ~1.5x slower
		template <class F = float>
		RND_DETAIL_FLOAT_CONSTEXPR F normal_approx(F mean, F stddev) noexcept{
			static_assert(detail::supported_float<F>, "Random::normal_approx() requires a supported floating-point type");
			RND_DETAIL_REQUIRE(stddev >= F{0}, "Random::normal_approx(mean, stddev): standard deviation must be non-negative.");
			if constexpr(value_bits >= 32){
				// On desktop-width engines this direct form was faster in my benchmarks.
				F sum{};
				for(unsigned i = 0; i < 12; ++i){
					sum += normalized<F>();
				}
				return mean + (sum - F{6}) * stddev;
			}else{				
				uint16_t lanes[12]{};
				fill_bits<uint16_t>(lanes, 12);
				uint32_t sum{};
				for(const uint16_t lane : lanes){
					sum += static_cast<uint32_t>(lane);
				}
				// 6 is 12 midpoint corrections of 0.5; 65536 is 2^16, the number of equally likely values in a uint16_t lane.
				const F normalized_sum = (static_cast<F>(sum) + F{6}) / F{65536};
				return mean + (normalized_sum - F{6}) * stddev;
			}
		}

		// --- collections ---
		//
		// data() and size() define the supported contiguous storage model. begin()
		// is used only when iterator() must return the collection's native iterator.
		//
		// std::span looks like the natural parameter type here, but a function such
		// as element(std::span<T>) cannot deduce T from a vector or array: template
		// deduction does not consider the conversion to span. Callers would have to
		// write rng.element(std::span{items}) themselves. These overloads preserve
		// the friendly element(items) spelling, while pointer-and-size remains the
		// baseline API.

		// Pick an index in [0, size).
		[[nodiscard]] constexpr size_t index(size_t size) noexcept{
			RND_DETAIL_REQUIRE(size != 0, "Random::index(): empty collection.");
			using U = detail::uint_of_size<sizeof(size_t)>::type;
			return static_cast<size_t>(runtime_bounded_next(static_cast<U>(size))); // size != 0 checked above
		}

		template <class C,
			detail::enable_if_t<detail::contiguous_collection<const C>::value, int> = 0> // equivalent to 'requires contiguous_collection<const C>' in C++20
		[[nodiscard]] constexpr size_t index(const C& collection) noexcept{
			return index(static_cast<size_t>(detail::collection_size(collection)));
		}

		// Get an iterator to a random element. Const collections naturally return a
		// const iterator; pointer-defined ranges naturally return a pointer.
		template <class T>
		[[nodiscard]] constexpr T* iterator(T* collection, size_t size) noexcept{
			RND_DETAIL_REQUIRE(collection != nullptr, "Random::iterator(): null collection.");
			return collection + index(size);
		}

		template <class C,
			detail::enable_if_t<detail::contiguous_collection<C>::value, int> = 0> // equivalent to 'requires contiguous_collection<C>' in C++20
		[[nodiscard]] constexpr auto iterator(C& collection) noexcept{
			return detail::collection_begin(collection) +
				index(static_cast<size_t>(detail::collection_size(collection)));
		}

		// Return the selected element by reference, preserving constness.
		template <class T>
		[[nodiscard]] constexpr T& element(T* collection, size_t size) noexcept{
			return *iterator(collection, size);
		}

		template <class C,
			detail::enable_if_t<detail::contiguous_collection<C>::value, int> = 0> // equivalent to 'requires contiguous_collection<C>' in C++20
		[[nodiscard]] constexpr decltype(auto) element(C& collection) noexcept{
			return *iterator(collection);
		}

		// --- weighted collections ---
		//
		// Zero weights exclude an item. At least one weight must be positive, and the
		// sum must fit in the checked uint64_t accumulator. Narrow engines gather
		// enough bits for wider totals only when the total actually needs them.

		// Pick an index proportionally to a simple array of unsigned weights.
		template <class W, detail::enable_if_t<valid_weight_type<W>, int> = 0>
		[[nodiscard]] constexpr size_t weighted_index(const W* weights, size_t size) noexcept{
			RND_DETAIL_REQUIRE(weights != nullptr, "Random::weighted_index(): null weight collection.");
			auto weight_at = [weights](size_t i) constexpr -> decltype(auto){ return weights[i]; };
			return weighted_offset(size, weight_at);
		}

		template <class C,
			detail::enable_if_t<detail::valid_weight_collection<C, result_type>::value, int> = 0>
		[[nodiscard]] constexpr size_t weighted_index(const C& weights) noexcept{
			return weighted_index(
				detail::collection_data(weights),
				static_cast<size_t>(detail::collection_size(weights)));
		}

		// Select from objects by projecting each object to its weight. A projection
		// may be a lambda, a pointer to a member function, or a pointer to a data
		// member. It must be noexcept and return a supported unsigned weight type.
		// See README.md and examples/compiler_explorer_demo.cpp for examples
		template <class T, class Projection,
			detail::enable_if_t<detail::valid_projection<T, Projection, result_type>::value, int> = 0>
		[[nodiscard]] constexpr T* weighted_iterator(
			T* collection, size_t size, Projection projection) noexcept{
			return collection + projected_weighted_offset(collection, size, projection);
		}

		template <class C, class Projection,
			detail::enable_if_t<detail::valid_projected_collection<C, Projection, result_type>::value, int> = 0>
		[[nodiscard]] constexpr auto weighted_iterator(C& collection, Projection projection) noexcept{
			const size_t offset = projected_weighted_offset(
				detail::collection_data(collection),
				static_cast<size_t>(detail::collection_size(collection)),
				projection);
			return detail::collection_begin(collection) + offset;
		}

		template <class T, class Projection,
			detail::enable_if_t<detail::valid_projection<T, Projection, result_type>::value, int> = 0>
		[[nodiscard]] constexpr T& weighted_element(
			T* collection, size_t size, Projection projection) noexcept{
			return *weighted_iterator(collection, size, projection);
		}

		template <class C, class Projection,
			detail::enable_if_t<detail::valid_projected_collection<C, Projection, result_type>::value, int> = 0>
		[[nodiscard]] constexpr decltype(auto) weighted_element(C& collection, Projection projection) noexcept{
			return *weighted_iterator(collection, projection);
		}

	private:
		engine_type _engine{}; //the small engine that supplies all of our random bits.

		// Mask the low n bits without ever shifting by the full width of T (which
		// would be undefined behavior). n == width therefore gets the all-ones path.
		template <class T>
		static constexpr T low_bits_mask(unsigned n) noexcept{
			return n >= detail::bit_width<T>()
				? static_cast<T>(~T{0})
				: static_cast<T>((T{1} << n) - T{1});
		}

		// Move the strongest n bits down to the low end of the requested result type.
		template <class T>
		static constexpr T take_high_bits(result_type value, unsigned n) noexcept{
			assert(n > 0 && n <= value_bits && n <= detail::bit_width<T>());
			return static_cast<T>(value >> (value_bits - n)) & low_bits_mask<T>(n);
		}

		// Fill T one engine-width chunk at a time, for a bit count known only at runtime.
		template <class T>
		constexpr T gather_high_bits(unsigned n) noexcept{
			assert(value_bits < n && n <= detail::bit_width<T>());

			T result{};
			unsigned filled{};
			while(filled < n){
				const unsigned remaining = n - filled;
				const unsigned take = remaining < value_bits ? remaining : value_bits;
				const T chunk = take_high_bits<T>(next(), take);

				// filled is always less than detail::bit_width<T>(), so this shift is safe.
				result = static_cast<T>(result | static_cast<T>(chunk << filled));
				filled += take;
			}

			// When n == detail::bit_width<T>(), low_bits_mask() returns all ones.
			return static_cast<T>(result & low_bits_mask<T>(n));
		}

		// The same, for a bit count known at compile time. Same draws, same result.
		//
		// The loop above is simpler and would work here too, but it measured badly
		// on hardware. Its shift distance changes every round, and AVR can only
		// shift one bit at a time, so each shift becomes a loop of its own. Here
		// every distance is a constant, and the compiler can move whole bytes.
		//
		// 8-bit engine, ATmega32U4 at 16 MHz:     loop    constant shifts
		//   bits<32>()                            68 us   11 us
		//   normalized<float>()                   70 us   21 us
		template <class T, unsigned N, unsigned Filled = 0>
		constexpr T gather_high_bits() noexcept{
			static_assert(Filled < N && N <= detail::bit_width<T>());
			constexpr unsigned remaining = N - Filled;
			constexpr unsigned take = remaining < value_bits ? remaining : value_bits;

			const T chunk = static_cast<T>(next() >> (value_bits - take));
			const T placed = static_cast<T>(chunk << Filled);
			if constexpr(take < remaining){
				return static_cast<T>(placed | gather_high_bits<T, N, Filled + take>());
			}else{
				return placed;
			}
		}

		// Reconstruct a signed value from an unsigned offset without converting an
		// out-of-range unsigned value to I. Such a conversion is implementation-
		// defined in C++17, which matters for the negative half of ranges crossing
		// zero and for ranges beginning at the signed minimum.
		template <class I>
		static constexpr I reconstruct_signed(
			I lo, I hi, detail::unsigned_t<I> offset) noexcept{
			using U = detail::unsigned_t<I>;

			// In a one-sided range, offset is always representable as I. The
			// precondition offset < (hi - lo) makes the addition itself safe.
			if(hi <= I{0} || lo >= I{0}){
				return static_cast<I>(lo + static_cast<I>(offset));
			}

			// For a range crossing zero, first consume the negative portion. The
			// count is representable in U even when lo is the signed minimum.
			const U negative_count = static_cast<U>(U{0} - static_cast<U>(lo));
			if(offset < negative_count){
				// offset is at most the signed maximum here, so this conversion is
				// well-defined and the resulting signed addition remains negative.
				return static_cast<I>(lo + static_cast<I>(offset));
			}

			// The remainder is non-negative and below hi, hence representable in I.
			return static_cast<I>(offset - negative_count);
		}

		// First pass of weighted selection: validate and add the weights without ever
		// allowing the sum to wrap.
		template <class WeightAt>
		constexpr uint64_t total_weight(size_t size, WeightAt& weight_at) noexcept{
			using weight_type = detail::remove_cvref_t<decltype(weight_at(size_t{}))>;
			static_assert(valid_weight_type<weight_type>, "Weights must be non-boolean unsigned integers");
			uint64_t total{};
			for(size_t i = 0; i < size; ++i){
				const uint64_t weight = static_cast<uint64_t>(weight_at(i));
				RND_DETAIL_REQUIRE(weight <= detail::integral_max<uint64_t>() - total,
					"Random::weighted_index(): total weight exceeds uint64_t.");
				total += weight;
			}
			return total;
		}

		// Turn a projection into the same index-based callable used by plain weights.
		template <class T, class Projection>
		constexpr size_t projected_weighted_offset(T* collection, size_t size, Projection& projection) noexcept{
			RND_DETAIL_REQUIRE(collection != nullptr, "Random::weighted_iterator(): null collection.");
			static_assert(detail::valid_projection<T, Projection, result_type>::value, "Projection must be noexcept and return a valid unsigned weight type");
			auto weight_at = [collection, &projection](size_t i) constexpr noexcept -> decltype(auto){
				return detail::invoke(projection, collection[i]);
			};
			return weighted_offset(size, weight_at);
		}

		// Weighted selection is deliberately two-pass: one pass computes total, one
		// random draw chooses a target in [0,total), and the second pass locates it.
		// Projections must therefore return stable weights during both passes.
		template <class WeightAt>
		constexpr size_t weighted_offset(size_t size, WeightAt& weight_at) noexcept{
			RND_DETAIL_REQUIRE(size != 0, "Random::weighted_index(): empty weight collection.");
			const uint64_t total = total_weight(size, weight_at);
			RND_DETAIL_REQUIRE(total != 0, "Random::weighted_index(): at least one weight must be positive.");
			return weighted_offset_with_target<uint64_t>(size, weight_at, total);
		}

		template <class U, class WeightAt>
		constexpr size_t weighted_offset_with_target(
			size_t size, WeightAt& weight_at, U total) noexcept{
			U target = next(total);
			for(size_t i = 0; i < size; ++i){
				const uint64_t weight = static_cast<uint64_t>(weight_at(i));
				if(static_cast<uint64_t>(target) < weight){
					return i;
				}
				target = static_cast<U>(target - static_cast<U>(weight));
			}
			// Only reachable if a projection returned different weights in the two passes.
			RND_DETAIL_REQUIRE(false, "Random::weighted_index(): weights changed during selection.");
			return 0;
		}

		// Multiply in the next wider integer type and retain both halves of the
		// full-width product. A 64-bit engine has no wider built-in type, so it uses
		// the 64x64->128 helper, which uses the CPU's native wide multiply where the
		// compiler exposes it and portable 32-bit arithmetic elsewhere (e.g. AVR).
		template <class U>
		static constexpr detail::u128_parts multiply_parts(U value, U bound) noexcept{
			if constexpr(sizeof(U) == 1){
				const uint16_t product = uint16_t{value} * uint16_t{bound};
				return {static_cast<uint64_t>(static_cast<U>(product)),
					static_cast<uint64_t>(product >> 8)};
			}else if constexpr(sizeof(U) == 2){
				const uint32_t product = uint32_t{value} * uint32_t{bound};
				return {static_cast<uint64_t>(static_cast<U>(product)),
					static_cast<uint64_t>(product >> 16)};
			}else if constexpr(sizeof(U) == 4){
				const uint64_t product = uint64_t{value} * uint64_t{bound};
				return {product & UINT32_MAX, product >> 32};
			}else{
				return detail::mul64_to_128_parts(value, bound);
			}
		}

		template <class U>
		static constexpr U rejection_threshold(U bound) noexcept{
			return static_cast<U>(U{0} - bound) % bound;
		}

		template <class U>
		constexpr U uniform_bits() noexcept{
			static_assert(detail::supported_uint<U>);
			constexpr unsigned target_bits = detail::bit_width<U>();
			if constexpr(target_bits == value_bits){
				return static_cast<U>(next());
			}else if constexpr(target_bits < value_bits){
				return take_high_bits<U>(next(), target_bits);
			}else{
				return gather_high_bits<U, target_bits>();
			}
		}

		// How many bits the bounded reduction works with for bound. It depends only
		// on bound and the engine's width, never on the platform, so the same seed
		// gives the same bounded values everywhere.
		//
		// A wide engine can supply 16 or 32 bits from the top of a single draw at
		// no extra cost, and a narrower multiply is much cheaper on targets
		// without fast 64-bit arithmetic, such as AVR. Those widths keep 8 bits of
		// headroom above the bound, so fewer than 1 draw in 256 is rejected.
		//
		// Otherwise the reduction uses the smallest width that is at least the
		// engine's and can hold bound. For narrow engines every extra bit costs
		// another draw, so they never reduce wider than necessary.
		static constexpr unsigned reduction_bits(uint64_t bound) noexcept{
			if(value_bits > 16 && bound <= (uint64_t{1} << 8)){
				return 16;
			}
			if(value_bits > 32 && bound <= (uint64_t{1} << 24)){
				return 32;
			}
			if(bound <= detail::integral_max<engine_result_type>()){
				return value_bits;
			}
			if(bound <= UINT16_MAX){
				return 16;
			}
			if(bound <= UINT32_MAX){
				return 32;
			}
			return 64;
		}

		// The unsigned type for a reduction width of 8, 16, 32 or 64 bits.
		template <unsigned Bits>
		using reduction_uint_t = detail::minimal_uint_t<(UINT64_MAX >> (64 - Bits))>;

		template <class W, class U>
		constexpr U reduce_at(U bound) noexcept{
			return static_cast<U>(bounded_next<W>(static_cast<W>(bound)));
		}

		// Runtime bounds pick their width with reduction_bits(). Only the widths
		// that can actually be chosen for this engine and U are instantiated,
		// which keeps code size down on small targets.
		template <class U>
		constexpr U runtime_bounded_next(U bound) noexcept{
			static_assert(detail::supported_uint<U>);
			using Widest = detail::conditional_t<(sizeof(U) > sizeof(engine_result_type)), U, engine_result_type>;
			constexpr unsigned widest_bits = detail::bit_width<Widest>();
			const unsigned bits = reduction_bits(static_cast<uint64_t>(bound));

			if constexpr(value_bits == 8 && widest_bits > 8){
				if(bits == 8) return reduce_at<uint8_t>(bound);
			}
			if constexpr(widest_bits > 16){
				if(bits == 16) return reduce_at<uint16_t>(bound);
			}
			if constexpr(widest_bits > 32){
				if(bits == 32) return reduce_at<uint32_t>(bound);
			}
			return reduce_at<Widest>(bound);
		}

		template <class U>
		constexpr U bounded_next(U bound) noexcept{
			U value = uniform_bits<U>();
			auto product = multiply_parts(value, bound);
			if(static_cast<U>(product.lo) >= bound){
				return static_cast<U>(product.hi);
			}

			// Only the small low-product region needs the threshold. Keeping
			// this modulo out of the common path is important for engines where
			// integer division costs more than generating the next value.
			const U threshold = rejection_threshold(bound);
			while(static_cast<U>(product.lo) < threshold){
				value = uniform_bits<U>();
				product = multiply_parts(value, bound);
			}
			return static_cast<U>(product.hi);
		}

		template <class U, U Bound>
		constexpr U bounded_next() noexcept{
			static_assert(Bound > 0, "Random::bounded_next(): bound must be positive");
			constexpr U threshold = rejection_threshold(Bound);
			auto product = multiply_parts(uniform_bits<U>(), Bound);
			while(static_cast<U>(product.lo) < threshold){
				product = multiply_parts(uniform_bits<U>(), Bound);
			}
			return static_cast<U>(product.hi);
		}
	};

} // namespace rnd

#undef RND_DETAIL_FLOAT_CONSTEXPR

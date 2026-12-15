#include "engine_reference_validation.hpp"
#include "seeding_validation.hpp"
#include <rnd/random.hpp>

using namespace rnd;

volatile uint64_t output;
volatile float float_output;
volatile double double_output;

// Read a volatile seed so the AVR compiler has to generate code for each
// engine instead of folding its first draw into a compile-time constant.
volatile uint16_t seed_input = 0x8000;

template <class Generator>
Generator make_seeded(){
	return Generator{static_cast<typename Generator::seed_type>(seed_input)};
}

struct LootDrop{
	uint8_t id;
	uint8_t weight;
	constexpr uint8_t get_weight() const noexcept{ return weight; }
};

template <class T, size_t N>
struct TinyArray{
	T values[N];
	constexpr T* data() noexcept{ return values; }
	constexpr const T* data() const noexcept{ return values; }
	constexpr size_t size() const noexcept{ return N; }
	constexpr T* begin() noexcept{ return values; }
	constexpr const T* begin() const noexcept{ return values; }
};

static_assert(rnd::detail::supported_uint<uint8_t>);
static_assert(rnd::detail::supported_uint<uint16_t>);
static_assert(rnd::detail::supported_uint<uint32_t>);
static_assert(rnd::detail::supported_uint<uint64_t>);
static_assert(rnd::detail::supported_integer<int8_t>);
static_assert(rnd::detail::supported_integer<int16_t>);
static_assert(rnd::detail::supported_integer<int32_t>);
static_assert(rnd::detail::supported_integer<int64_t>);
static_assert(!rnd::detail::supported_integer<bool>);
static_assert(!rnd::detail::supported_integer<char>);
static_assert(rnd::detail::bit_width<uint8_t>() == 8);
static_assert(rnd::detail::bit_width<uint64_t>() == 64);
static_assert(rnd::detail::integral_max<int16_t>() == INT16_MAX);
static_assert(rnd::detail::power_of_two_exponent(uint16_t{1024}) == 10);

#ifndef RND_FAST_FLOAT
constexpr bool validate_constexpr_double(){
	rnd::Random<SmallFast8> random;
	const double value = random.normalized<double>();
	return value >= 0.0 && value < 1.0;
}

static_assert(validate_constexpr_double(), "binary32 double must support constexpr generation");
#endif

void setup(){
	auto pcg = make_seeded<PCG32>();
	auto konadare = make_seeded<Konadare192>();
	auto quarkburst = make_seeded<QuarkBurst64>();
	auto romu = make_seeded<RomuDuoJr>();
	auto sirius = make_seeded<Sirius64>();
	auto small_fast_8 = make_seeded<SmallFast8>();
	auto small_fast_16 = make_seeded<SmallFast16>();
	auto small_fast_32 = make_seeded<SmallFast32>();
	auto small_fast_64 = make_seeded<SmallFast64>();
	auto xorshift_32_star_8 = make_seeded<XorShift32Star8>();
	auto xoshiro = make_seeded<Xoshiro256SS>();

	output = pcg() ^ konadare() ^ quarkburst() ^ romu() ^ sirius() ^
		small_fast_8() ^ small_fast_16() ^ small_fast_32() ^ small_fast_64() ^
		xorshift_32_star_8() ^ xoshiro();

	// Exercise the shared Random<E> frontend across all supported result widths.
	auto random_32 = make_seeded<rnd::Random<PCG32>>();
	auto random_64 = make_seeded<rnd::Random<RomuDuoJr>>();
	auto random_8 = make_seeded<rnd::Random<SmallFast8>>();
	auto random_16 = make_seeded<rnd::Random<SmallFast16>>();
	uint8_t values[]{1, 2, 3, 4};
	const uint8_t weights[]{0, 2, 0, 6};
	TinyArray<uint8_t, 4> fixed_values{{1, 2, 3, 4}};
	const TinyArray<uint8_t, 4> fixed_weights{{0, 2, 0, 6}};
	LootDrop loot[]{
		{1, 0},
		{2, 2},
		{3, 0},
		{4, 6}
	};
	output ^= random_8.next(uint8_t{100});
	output ^= random_8.next<16, uint8_t>();
	output ^= random_16.next(uint16_t{1000});
	output ^= random_32.next(uint32_t{100});
	output ^= random_32.between(int16_t{-10}, int16_t{20});
	output ^= random_32.bits<8, uint8_t>();
	output ^= random_32.coin_flip();
	output ^= *random_32.iterator(values, 4);
	output ^= random_32.element(values);
	output ^= random_32.element(fixed_values);
	output ^= random_32.weighted_index(weights);
	output ^= random_32.weighted_index(fixed_weights);
	output ^= random_32.weighted_element(loot, &LootDrop::weight).id;
	output ^= random_32.weighted_element(loot, 4, &LootDrop::get_weight).id;
	output ^= random_64.next(uint64_t{1000});

	float_output = random_32.normalized<float>();
	float_output += random_32.signed_norm<float>();
	float_output += random_32.between(-10.0f, 20.0f);
	float_output += random_32.coin_flip(0.75f);
	float_output += random_32.normal_approx(10.0f, 2.0f);
	double_output = random_32.normalized<double>();
}

void loop(){}

// Bounded integers in [0, 1000): Random<E>::next(bound) against
// std::uniform_int_distribution and C's rand() % bound. Lower is faster.
// rand() % bound is biased; it is here as the familiar baseline, not as an equal.
// Run on https://godbolt.org: Templates -> Google Benchmark, paste this file,
// x86-64 gcc 16.2, flags: -std=c++23 -O2
// Compiler Explorer downloads only the URLs listed here. The library's own
// relative includes then find these copies, so list every header it needs.
#include <https://raw.githubusercontent.com/ulfben/cpp_prngs/refs/heads/main/include/rnd/concepts.hpp>
#include <https://raw.githubusercontent.com/ulfben/cpp_prngs/refs/heads/main/include/rnd/detail/bit_operations.hpp>
#include <https://raw.githubusercontent.com/ulfben/cpp_prngs/refs/heads/main/include/rnd/detail/compat.hpp>
#include <https://raw.githubusercontent.com/ulfben/cpp_prngs/refs/heads/main/include/rnd/detail/contract.hpp>
#include <https://raw.githubusercontent.com/ulfben/cpp_prngs/refs/heads/main/include/rnd/detail/portable_wide_multiply.hpp>
#include <https://raw.githubusercontent.com/ulfben/cpp_prngs/refs/heads/main/include/rnd/detail/splitmix64.hpp>
#include <https://raw.githubusercontent.com/ulfben/cpp_prngs/refs/heads/main/include/rnd/engines/konadare192.hpp>
#include <https://raw.githubusercontent.com/ulfben/cpp_prngs/refs/heads/main/include/rnd/engines/quarkburst64.hpp>
#include <https://raw.githubusercontent.com/ulfben/cpp_prngs/refs/heads/main/include/rnd/engines/romuduojr.hpp>
#include <https://raw.githubusercontent.com/ulfben/cpp_prngs/refs/heads/main/include/rnd/engines/sirius64.hpp>
#include <https://raw.githubusercontent.com/ulfben/cpp_prngs/refs/heads/main/include/rnd/random.hpp>
#include <benchmark/benchmark.h>
#include <cstdint>
#include <cstdlib>
#include <random>

namespace {

constexpr std::int64_t values_per_iteration = 1024;
constexpr std::uint64_t seed = 1234567890ULL;
constexpr std::uint64_t bound = 1000;

template<class Engine>
void BM_RandomNext(benchmark::State& state){
	rnd::Random<Engine> rng{seed};
	std::uint64_t sum = 0;
	for([[maybe_unused]] auto _ : state){
		for(std::int64_t i = 0; i < values_per_iteration; ++i){
			sum += rng.next(bound);
		}
	}
	benchmark::DoNotOptimize(sum);
	state.SetItemsProcessed(state.iterations() * values_per_iteration);
}

template<class Engine>
void BM_UniformIntDistribution(benchmark::State& state){
	Engine rng{static_cast<typename Engine::result_type>(seed)};
	std::uniform_int_distribution<std::uint64_t> distribution{0, bound - 1};
	std::uint64_t sum = 0;
	for([[maybe_unused]] auto _ : state){
		for(std::int64_t i = 0; i < values_per_iteration; ++i){
			sum += distribution(rng);
		}
	}
	benchmark::DoNotOptimize(sum);
	state.SetItemsProcessed(state.iterations() * values_per_iteration);
}

void BM_CstdlibRandModulo(benchmark::State& state){
	std::srand(static_cast<unsigned>(seed));
	std::uint64_t sum = 0;
	for([[maybe_unused]] auto _ : state){
		for(std::int64_t i = 0; i < values_per_iteration; ++i){
			sum += static_cast<unsigned>(std::rand()) % bound;
		}
	}
	benchmark::DoNotOptimize(sum);
	state.SetItemsProcessed(state.iterations() * values_per_iteration);
}

} // namespace

BENCHMARK_TEMPLATE(BM_RandomNext, rnd::Sirius64);
BENCHMARK_TEMPLATE(BM_RandomNext, rnd::QuarkBurst64);
BENCHMARK_TEMPLATE(BM_RandomNext, rnd::RomuDuoJr);
BENCHMARK_TEMPLATE(BM_RandomNext, rnd::Konadare192);
BENCHMARK_TEMPLATE(BM_UniformIntDistribution, std::mt19937_64);
BENCHMARK_TEMPLATE(BM_UniformIntDistribution, std::mt19937);
BENCHMARK_TEMPLATE(BM_UniformIntDistribution, std::minstd_rand);
BENCHMARK(BM_CstdlibRandModulo);

BENCHMARK_MAIN();

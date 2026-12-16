// Raw engine throughput: the fastest cpp_prngs engines against the standard
// library's engines and C's rand(). Lower is faster.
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

template<class Engine>
void BM_Engine(benchmark::State& state){
	Engine rng{static_cast<typename Engine::result_type>(seed)};
	std::uint64_t sum = 0;
	for([[maybe_unused]] auto _ : state){
		for(std::int64_t i = 0; i < values_per_iteration; ++i){
			sum += static_cast<std::uint64_t>(rng());
		}
	}
	benchmark::DoNotOptimize(sum);
	state.SetItemsProcessed(state.iterations() * values_per_iteration);
}

void BM_CstdlibRand(benchmark::State& state){
	std::srand(static_cast<unsigned>(seed));
	std::uint64_t sum = 0;
	for([[maybe_unused]] auto _ : state){
		for(std::int64_t i = 0; i < values_per_iteration; ++i){
			sum += static_cast<std::uint64_t>(std::rand());
		}
	}
	benchmark::DoNotOptimize(sum);
	state.SetItemsProcessed(state.iterations() * values_per_iteration);
}

} // namespace

BENCHMARK_TEMPLATE(BM_Engine, rnd::Sirius64);
BENCHMARK_TEMPLATE(BM_Engine, rnd::QuarkBurst64);
BENCHMARK_TEMPLATE(BM_Engine, rnd::RomuDuoJr);
BENCHMARK_TEMPLATE(BM_Engine, rnd::Konadare192);
BENCHMARK_TEMPLATE(BM_Engine, std::mt19937_64);
BENCHMARK_TEMPLATE(BM_Engine, std::mt19937);
BENCHMARK_TEMPLATE(BM_Engine, std::minstd_rand);
BENCHMARK(BM_CstdlibRand);

BENCHMARK_MAIN();

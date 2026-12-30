#pragma once
// Everything the tests can run, for the feeder and the SmokeRand plugins.
#include "controls.hpp"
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
#include <cstdint>

// One seed, and the "seed" picks the stream instead. For testing neighboring streams.
struct PCG32Streams final{
	using result_type = rnd::PCG32::result_type;
	rnd::PCG32 engine;
	explicit constexpr PCG32Streams(std::uint64_t stream) noexcept : engine(42, stream){}
	constexpr result_type next() noexcept{ return engine.next(); }
};

// X(name, type). When you add an engine to the library, add it here, and to
// ENGINES in CMakeLists.txt and run.py.
#define FOR_EACH_ENGINE(X) \
	X(Konadare192, rnd::Konadare192) \
	X(Mwc8, rnd::Mwc8) \
	X(Mx3, rnd::Mx3) \
	X(PCG32, rnd::PCG32) \
	X(QuarkBurst64, rnd::QuarkBurst64) \
	X(RomuDuoJr, rnd::RomuDuoJr) \
	X(Sirius64, rnd::Sirius64) \
	X(SmallFast16, rnd::SmallFast16) \
	X(SmallFast32, rnd::SmallFast32) \
	X(SmallFast64, rnd::SmallFast64) \
	X(Xoshiro256SS, rnd::Xoshiro256SS) \
	X(PCG32Streams, PCG32Streams) \
	X(SmallFast8, controls::SmallFast8) \
	X(WeakSeeding, controls::WeakSeeding)

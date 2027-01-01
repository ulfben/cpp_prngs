// One engine as a SmokeRand plugin. BigCrush uses the same plugins, through TestU01-threads.
// CMakeLists.txt compiles this once per engine, with ENGINE set to its name in engines.hpp.
#include "engines.hpp"
#include <cstddef>
#include <new>
extern "C" {
#include "smokerand/cinterface.h"
}

#define TEXT_OF_(x) #x
#define TEXT_OF(x) TEXT_OF_(x)
#define DECLARE(NAME, TYPE) using Engine_##NAME = TYPE;
FOR_EACH_ENGINE(DECLARE)
#define JOIN_(a, b) a##b
#define JOIN(a, b) JOIN_(a, b)
using Engine = JOIN(Engine_, ENGINE);

extern "C" {
PRNG_CMODULE_PROLOG

// SmokeRand takes 32 or 64 bits at a time. Narrower engines are packed into 32 bits,
// first draw lowest, which is the order PractRand reads them in.
static inline uint64_t get_bits_raw(void* state){
	Engine& engine = *static_cast<Engine*>(state);
	constexpr unsigned width = 8 * sizeof(Engine::result_type);
	if constexpr(width >= 32){
		return engine.next();
	} else{
		uint64_t out = 0;
		for(unsigned shift = 0; shift < 32; shift += width){ out |= static_cast<uint64_t>(engine.next()) << shift; }
		return out;
	}
}

static void* create(const CallerAPI* intf){
	void* memory = intf->malloc(sizeof(Engine));
	return new(memory) Engine{intf->get_seed64()};
}

MAKE_UINT_PRNG(TEXT_OF(ENGINE), NULL, (sizeof(Engine::result_type) == 8 ? 64 : 32))
}

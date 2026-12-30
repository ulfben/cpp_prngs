/*
  Writes raw generator output to stdout until the reader closes the pipe. For PractRand:

    feed sequence ENGINE SEED        one long sequence
    feed first ENGINE                the first draw from seed 0, then from seed 1, 2, 3...
    feed turns ENGINE                256 generators with seeds 0 to 255, one draw each in turn
    feed mixer MIXER REV ROT INV     a seed mixer alone, fed one of the 256 RRC patterns
    feed pattern ENGINE REV ROT INV  the first draw from each seed in an RRC pattern
    feed widths                      lists every engine and its output size in bits, then stops

  The RRC patterns are Pelle Evensen's: a counter from 0, optionally bit-reversed (REV, 0 or 1),
  rotated right (ROT, 0 to 63), and optionally inverted (INV, 0 or 1).
  https://mostlymangling.blogspot.com/2019/01/better-stronger-mixer-and-test-procedure.html
*/
#include "engines.hpp"
#include <rnd/detail/splitmix64.hpp>
#include <rnd/seeding.hpp>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string_view>
#include <vector>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

using u64 = std::uint64_t;

// Calls draw() for every value to write. Returns when the reader has had enough.
template<class T, class Draw>
int write_all(Draw draw){
#ifdef _WIN32
	_setmode(_fileno(stdout), _O_BINARY); // or Windows would change every byte 10 to two bytes
#endif
	std::vector<T> buffer(65536 / sizeof(T));
	for(;;){
		for(T& value : buffer){ value = draw(); }
		if(std::fwrite(buffer.data(), sizeof(T), buffer.size(), stdout) != buffer.size()){ return 0; }
	}
}

struct Pattern final{
	bool reverse;
	int rotate;
	u64 invert;

	Pattern(char** arg) : reverse(arg[0][0] == '1'), rotate(std::atoi(arg[1]) & 63), invert(arg[2][0] == '1' ? ~u64{0} : 0){}

	u64 operator()(u64 x) const noexcept{
		if(reverse){
			x = (x >> 1 & 0x5555555555555555) | (x & 0x5555555555555555) << 1;
			x = (x >> 2 & 0x3333333333333333) | (x & 0x3333333333333333) << 2;
			x = (x >> 4 & 0x0F0F0F0F0F0F0F0F) | (x & 0x0F0F0F0F0F0F0F0F) << 4;
			x = (x >> 8 & 0x00FF00FF00FF00FF) | (x & 0x00FF00FF00FF00FF) << 8;
			x = (x >> 16 & 0x0000FFFF0000FFFF) | (x & 0x0000FFFF0000FFFF) << 16;
			x = x >> 32 | x << 32;
		}
		if(rotate != 0){ x = x >> rotate | x << (64 - rotate); }
		return x ^ invert;
	}
};

template<class Engine>
int feed_engine(std::string_view mode, int argc, char** argv){
	using T = typename Engine::result_type;
	if(mode == "sequence" && argc == 4){
		Engine engine{static_cast<u64>(std::strtoull(argv[3], nullptr, 0))};
		return write_all<T>([&]{ return engine.next(); });
	}
	if(mode == "first" && argc == 3){
		u64 seed = 0;
		return write_all<T>([&]{ return Engine{seed++}.next(); });
	}
	if(mode == "turns" && argc == 3){
		std::vector<Engine> all;
		for(u64 seed = 0; seed < 256; ++seed){ all.push_back(Engine{seed}); }
		std::uint8_t turn = 0; // wraps around after 255
		return write_all<T>([&]{ return all[turn++].next(); });
	}
	if(mode == "pattern" && argc == 6){
		const Pattern pattern{argv + 3};
		u64 counter = 0;
		return write_all<T>([&]{ return Engine{pattern(counter++)}.next(); });
	}
	return 2;
}

template<class Mixer>
int feed_mixer(Pattern pattern, Mixer mix){
	u64 counter = 0;
	return write_all<u64>([&]{ return mix(pattern(counter++)); });
}

int run_mixer(std::string_view name, Pattern pattern){
	// The library's mixers, and for engines that mix the seed themselves, each word of the state they start from.
	if(name == "mx3"){ return feed_mixer(pattern, [](u64 x){ return rnd::seed::mx3(x); }); }
	if(name == "splitmix64"){ return feed_mixer(pattern, [](u64 x){ return rnd::detail::splitmix64(x); }); }
	if(name == "RomuDuoJr-x"){ return feed_mixer(pattern, [](u64 x){ return rnd::RomuDuoJr{x}.state().x; }); }
	if(name == "RomuDuoJr-y"){ return feed_mixer(pattern, [](u64 x){ return rnd::RomuDuoJr{x}.state().y; }); }
	if(name == "Konadare192-a"){ return feed_mixer(pattern, [](u64 x){ return rnd::Konadare192{x}.state().a; }); }
	if(name == "Konadare192-b"){ return feed_mixer(pattern, [](u64 x){ return rnd::Konadare192{x}.state().b; }); }
	if(name == "Konadare192-c"){ return feed_mixer(pattern, [](u64 x){ return rnd::Konadare192{x}.state().c; }); }
	// For comparison with published results: splitmix64 without its added constant, and MurmurHash3's mixer.
	if(name == "variant13"){
		return feed_mixer(pattern, [](u64 x){
			x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ULL;
			x = (x ^ (x >> 27)) * 0x94D049BB133111EBULL;
			return x ^ (x >> 31);
		});
	}
	if(name == "murmur3"){
		return feed_mixer(pattern, [](u64 x){
			x = (x ^ (x >> 33)) * 0xFF51AFD7ED558CCDULL;
			x = (x ^ (x >> 33)) * 0xC4CEB9FE1A85EC53ULL;
			return x ^ (x >> 33);
		});
	}
	return 2;
}

int main(int argc, char** argv){
	const std::string_view mode = argc > 1 ? argv[1] : "";
	const std::string_view name = argc > 2 ? argv[2] : "";
	int result = 2;
	if(mode == "widths"){
#define PRINT_WIDTH(NAME, TYPE) std::printf(#NAME " %d\n", static_cast<int>(8 * sizeof(TYPE::result_type)));
		FOR_EACH_ENGINE(PRINT_WIDTH)
		return 0;
	}
	if(mode == "mixer" && argc == 6){ result = run_mixer(name, Pattern{argv + 3}); }
#define RUN_ENGINE(NAME, TYPE) else if(name == #NAME){ result = feed_engine<TYPE>(mode, argc, argv); }
	FOR_EACH_ENGINE(RUN_ENGINE)
	if(result == 2){ std::fprintf(stderr, "feed: wrong arguments, see the top of feed.cpp\n"); }
	return result;
}

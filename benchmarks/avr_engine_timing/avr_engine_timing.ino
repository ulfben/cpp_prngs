// Times the small engines, QuarkBurst64 and RomuDuoJr on a classic AVR board
// (ATmega32U4 or ATmega328P at 16 MHz), next to the C library's rand() and
// Arduino's random(). To time another engine, include it and change run_all().
//
// Results go to the serial port at 115200 baud whenever a serial monitor is
// connected, and to the screen on an Arduboy (needs the Arduboy2 library; set
// HAS_SCREEN to 0 below for other boards). On an Arduboy, A runs it again
// and B switches pages.
//
// Compile as C++17 with the library's include folder on the path, e.g.:
//   arduino-cli compile --fqbn arduino:avr:leonardo --upload --port COM3
//     --build-property "compiler.cpp.extra_flags=-std=gnu++17 -I/path/to/cpp_prngs/include"
//     benchmarks/avr_engine_timing
//
// The generators return different widths per call (8 to 64 bits), so the results
// also show the time per random byte. The bounded tests draw a value below
// 100 (a typical "roll a percentage" call) and below 64 (a power of two), with
// the bound passed at runtime, next(100), and fixed at compile time,
// next<100>(). For rand() the same tests are rand() % 100 and so on, and for
// random() they are random(100).

#include <rnd/engines/mwc8.hpp>
#include <rnd/engines/quarkburst64.hpp>
#include <rnd/engines/romuduojr.hpp>
#include <rnd/engines/small_fast16.hpp>
#include <rnd/random.hpp>

// Set to 0 on boards without an Arduboy screen. The Arduino build only adds a
// library when the sketch includes it directly, so this can't be detected.
#define HAS_SCREEN 1

#if HAS_SCREEN
#include <Arduboy2.h>
Arduboy2 arduboy;
#endif

constexpr uint16_t draws = 2000;
constexpr uint8_t engine_count = 6;

// Read the seed from a volatile so the compiler can't precompute the draws,
// and write results to one so it can't drop them.
volatile uint16_t seed_input = 1234;
volatile uint8_t sink;

struct Result{
	const char* name; // short enough for one screen line
	uint8_t bits;
	float per_call;   // microseconds
	float per_byte;   // microseconds
	float next_100;   // microseconds per call, for each bounded case
	float next_100_fixed;
	float next_64;
	float next_64_fixed;
};

Result results[engine_count];

// Microseconds per call of draw(), averaged over a batch. micros() has 4 us
// resolution, so time the whole batch and divide.
template <class Draw>
float time_draws(Draw draw){
	uint8_t combined = 0;
	const unsigned long start = micros();
	for(uint16_t i = 0; i < draws; ++i){
		combined ^= static_cast<uint8_t>(draw());
	}
	const unsigned long elapsed = micros() - start;
	sink = combined;
	return float(elapsed) / draws;
}

// The runtime bounds come from volatiles so the compiler can't treat them as
// constants.
volatile uint8_t bound_100 = 100;
volatile uint8_t bound_64 = 64;

template <class Engine>
Result time_engine(const char* name){
	using result = typename Engine::result_type;

	Engine engine{seed_input};
	const float per_call = time_draws([&]{ return engine(); });

	rnd::Random<Engine> random{seed_input};
	const uint8_t runtime_100 = bound_100;
	const uint8_t runtime_64 = bound_64;
	Result r{name, uint8_t(sizeof(result) * 8), per_call, per_call / sizeof(result), 0, 0, 0, 0};
	r.next_100 = time_draws([&]{ return random.next(runtime_100); });
	r.next_100_fixed = time_draws([&]{ return random.template next<100>(); });
	r.next_64 = time_draws([&]{ return random.next(runtime_64); });
	r.next_64_fixed = time_draws([&]{ return random.template next<64>(); });
	return r;
}

// rand() returns 15 random bits on AVR and random() returns 31.
Result time_rand(){
	srand(seed_input);
	const uint8_t runtime_100 = bound_100;
	const uint8_t runtime_64 = bound_64;
	Result r{"rand()", 15, time_draws([]{ return rand(); }), 0, 0, 0, 0, 0};
	r.per_byte = r.per_call * 8 / r.bits;
	r.next_100 = time_draws([&]{ return rand() % runtime_100; });
	r.next_100_fixed = time_draws([]{ return rand() % 100; });
	r.next_64 = time_draws([&]{ return rand() % runtime_64; });
	r.next_64_fixed = time_draws([]{ return rand() % 64; });
	return r;
}

Result time_arduino_random(){
	randomSeed(seed_input);
	const uint8_t runtime_100 = bound_100;
	const uint8_t runtime_64 = bound_64;
	Result r{"random()", 31, time_draws([]{ return random(); }), 0, 0, 0, 0, 0};
	r.per_byte = r.per_call * 8 / r.bits;
	r.next_100 = time_draws([&]{ return random(runtime_100); });
	r.next_100_fixed = time_draws([]{ return random(100); });
	r.next_64 = time_draws([&]{ return random(runtime_64); });
	r.next_64_fixed = time_draws([]{ return random(64); });
	return r;
}

void run_all(){
	results[0] = time_engine<rnd::Mwc8>("Mwc8");
	results[1] = time_engine<rnd::SmallFast16>("SmallF16");
	results[2] = time_engine<rnd::QuarkBurst64>("QuarkB64");
	results[3] = time_engine<rnd::RomuDuoJr>("RomuDJr");
	results[4] = time_rand();
	results[5] = time_arduino_random();
}

void print_serial(){
	Serial.print(F("F_CPU "));
	Serial.print(F_CPU / 1000000UL);
	Serial.print(F(" MHz, "));
	Serial.print(draws);
	Serial.println(F(" draws each, times in microseconds"));
	Serial.println(F("engine\tbits\tper call\tper byte\tnext(100)\tnext<100>\tnext(64)\tnext<64>"));
	for(const Result& r : results){
		Serial.print(r.name);
		Serial.print('\t');
		Serial.print(r.bits);
		Serial.print('\t');
		Serial.print(r.per_call, 2);
		Serial.print('\t');
		Serial.print(r.per_byte, 2);
		Serial.print('\t');
		Serial.print(r.next_100, 2);
		Serial.print('\t');
		Serial.print(r.next_100_fixed, 2);
		Serial.print('\t');
		Serial.print(r.next_64, 2);
		Serial.print('\t');
		Serial.println(r.next_64_fixed, 2);
	}
}

#if HAS_SCREEN
uint8_t screen_page = 0;

// The screen fits 21 characters by 8 lines: a name (8 characters) and two
// numbers (6 and 7) per line. Page 0 shows the time per random byte and per
// next(100); pages 1 and 2 compare runtime and compile-time bounds.
void print_screen(){
	char number[8];
	arduboy.clear();
	arduboy.setCursor(0, 0);
	arduboy.print(F("AVR "));
	arduboy.print(F_CPU / 1000000UL);
	arduboy.print(F("MHz, microsecs"));
	arduboy.setCursor(0, 8);
	if(screen_page == 0){
		arduboy.print(F("engine   byte n(100)"));
	} else if(screen_page == 1){
		arduboy.print(F("engine  n(100)n<100>"));
	} else{
		arduboy.print(F("engine   n(64) n<64>"));
	}
	for(uint8_t i = 0; i < engine_count; ++i){
		const Result& r = results[i];
		float left = r.per_byte;
		float right = r.next_100;
		if(screen_page == 1){
			left = r.next_100;
			right = r.next_100_fixed;
		} else if(screen_page == 2){
			left = r.next_64;
			right = r.next_64_fixed;
		}
		arduboy.setCursor(0, 16 + i * 8);
		arduboy.print(r.name);
		arduboy.setCursor(8 * 6, 16 + i * 8);
		arduboy.print(dtostrf(left, 6, 1, number));
		arduboy.print(dtostrf(right, 7, 1, number));
	}
	arduboy.display();
}

void show_running(){
	arduboy.clear();
	arduboy.setCursor(0, 28);
	arduboy.print(F("Timing engines..."));
	arduboy.display();
}
#endif

bool sent_to_serial = false;

void setup(){
#if HAS_SCREEN
	arduboy.begin();
	show_running();
#endif
	Serial.begin(115200);
	run_all();
#if HAS_SCREEN
	print_screen();
#endif
}

void loop(){
	// Print once each time a serial monitor connects.
	const bool connected = static_cast<bool>(Serial);
	if(connected && !sent_to_serial){
		print_serial();
	}
	sent_to_serial = connected;
#if HAS_SCREEN
	// A runs the timings again.
	arduboy.pollButtons();
	if(arduboy.justPressed(A_BUTTON)){
		show_running();
		run_all();
		print_screen();
		sent_to_serial = false;
	}
	// B switches to the next page of results.
	if(arduboy.justPressed(B_BUTTON)){
		screen_page = (screen_page + 1) % 3;
		print_screen();
	}
	delay(50);
#endif
}

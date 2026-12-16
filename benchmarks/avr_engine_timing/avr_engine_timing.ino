// Times the small engines, Sirius64 and RomuDuoJr on a classic AVR board
// (ATmega32U4 or ATmega328P at 16 MHz).
//
// Results go to the serial port at 115200 baud whenever a serial monitor is
// connected, and to the screen on an Arduboy (needs the Arduboy2 library; set
// HAS_SCREEN to 0 below for other boards). On an Arduboy, A runs it again.
//
// Compile as C++17 with the library's include folder on the path, e.g.:
//   arduino-cli compile --fqbn arduino:avr:leonardo --upload --port COM3
//     --build-property "compiler.cpp.extra_flags=-std=gnu++17 -I/path/to/cpp_prngs/include"
//     benchmarks/avr_engine_timing
//
// Engines return different widths per call (8 to 64 bits), so the results
// also show the time per random byte. The bounded test draws next(100), a
// typical "roll a percentage" call.

#include <rnd/engines/romuduojr.hpp>
#include <rnd/engines/sirius64.hpp>
#include <rnd/engines/small_fast16.hpp>
#include <rnd/engines/small_fast8.hpp>
#include <rnd/engines/xorshift32star8.hpp>
#include <rnd/random.hpp>

// Set to 0 on boards without an Arduboy screen. The Arduino build only adds a
// library when the sketch includes it directly, so this can't be detected.
#define HAS_SCREEN 1

#if HAS_SCREEN
#include <Arduboy2.h>
Arduboy2 arduboy;
#endif

constexpr uint16_t draws = 2000;
constexpr uint8_t engine_count = 5;

// Read the seed from a volatile so the compiler can't precompute the draws,
// and write results to one so it can't drop them.
volatile uint16_t seed_input = 1234;
volatile uint8_t sink;

struct Result{
	const char* name; // short enough for one screen line
	uint8_t bits;
	float per_call;   // microseconds
	float per_byte;   // microseconds
	float bounded;    // microseconds per next(100)
};

Result results[engine_count];

// micros() has 4 us resolution, so time a full batch and divide.
template <class Engine>
Result time_engine(const char* name){
	using result = typename Engine::result_type;

	Engine engine{seed_input};
	result raw = 0;
	const unsigned long raw_start = micros();
	for(uint16_t i = 0; i < draws; ++i){
		raw ^= engine();
	}
	const unsigned long raw_us = micros() - raw_start;
	sink = static_cast<uint8_t>(raw);

	rnd::Random<Engine> random{seed_input};
	uint8_t bounded = 0;
	const unsigned long bounded_start = micros();
	for(uint16_t i = 0; i < draws; ++i){
		bounded ^= random.next(uint8_t{100});
	}
	const unsigned long bounded_us = micros() - bounded_start;
	sink = bounded;

	const float per_call = float(raw_us) / draws;
	return Result{name, uint8_t(sizeof(result) * 8), per_call,
		per_call / sizeof(result), float(bounded_us) / draws};
}

void run_all(){
	results[0] = time_engine<rnd::SmallFast8>("SmallF8");
	results[1] = time_engine<rnd::XorShift32Star8>("XorSh8");
	results[2] = time_engine<rnd::SmallFast16>("SmallF16");
	results[3] = time_engine<rnd::Sirius64>("Sirius64");
	results[4] = time_engine<rnd::RomuDuoJr>("RomuDJr");
}

void print_serial(){
	Serial.print(F("F_CPU "));
	Serial.print(F_CPU / 1000000UL);
	Serial.print(F(" MHz, "));
	Serial.print(draws);
	Serial.println(F(" draws each, times in microseconds"));
	Serial.println(F("engine\tbits\tper call\tper byte\tnext(100)"));
	for(const Result& r : results){
		Serial.print(r.name);
		Serial.print('\t');
		Serial.print(r.bits);
		Serial.print('\t');
		Serial.print(r.per_call, 2);
		Serial.print('\t');
		Serial.print(r.per_byte, 2);
		Serial.print('\t');
		Serial.println(r.bounded, 2);
	}
}

#if HAS_SCREEN
// The screen fits 21 characters by 8 lines. Columns: name (8), time per
// random byte (6), time per next(100) (7).
void print_screen(){
	char number[8];
	arduboy.clear();
	arduboy.setCursor(0, 0);
	arduboy.print(F("AVR "));
	arduboy.print(F_CPU / 1000000UL);
	arduboy.print(F("MHz, microsecs"));
	arduboy.setCursor(0, 12);
	arduboy.print(F("engine   byte n(100)"));
	for(uint8_t i = 0; i < engine_count; ++i){
		const Result& r = results[i];
		arduboy.setCursor(0, 22 + i * 8);
		arduboy.print(r.name);
		arduboy.setCursor(8 * 6, 22 + i * 8);
		arduboy.print(dtostrf(r.per_byte, 6, 2, number));
		arduboy.print(dtostrf(r.bounded, 7, 1, number));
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
	delay(50);
#endif
}

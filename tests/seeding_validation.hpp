#pragma once
#include <rnd/seeding.hpp>
#include <stdint.h>

// Compile-time checks for rnd::seed. Include this header in any translation
// unit that should perform validation, including the AVR sketch.
namespace rnd::detail::validation {
	// Fixed values, so a change to how from_text turns text into seeds is never
	// silent: if these fail, the release notes must say that named seeds changed.
	// Computed with a separate Python implementation of FNV-1a and mx3.
	static_assert(rnd::seed::from_text("") == 0x28537E752AC065D7ULL);
	static_assert(rnd::seed::from_text("a") == 0xA60F34E5C48AC96BULL);
	static_assert(rnd::seed::from_text("my_game_seed") == 0xB656E6537959284BULL);
	static_assert(rnd::seed::from_text("level1") == 0xE5300DB06FDDE3A2ULL);
	static_assert(rnd::seed::from_text("level2") == 0x547333FB522317BFULL);
	static_assert(rnd::seed::from_text("forest_spawns") == 0xBD57AAD262070C0EULL);

	// Bytes above 0x7F hash the same whether char is signed (x86, AVR) or
	// unsigned (ARM). Written as escapes so the source encoding cannot matter.
	static_assert(rnd::seed::from_text("\xC3\xA5\xC3\xA4\xC3\xB6") == 0x5C0F3C2673B56D39ULL);
	static_assert(rnd::seed::from_text("\xFF") == 0x8CE285B62942AF0FULL);

	// The literal overload stops before the terminating '\0'; the pointer and
	// length overload hashes exactly the bytes it is given.
	static_assert(rnd::seed::from_text("level1") == rnd::seed::from_text("level1", 6));
	static_assert(rnd::seed::from_text("level1") != rnd::seed::from_text("level1", 7));
	constexpr char unterminated[] = {'a', 'b', 'c'};
	static_assert(rnd::seed::from_text(unterminated) == rnd::seed::from_text("abc"));
}

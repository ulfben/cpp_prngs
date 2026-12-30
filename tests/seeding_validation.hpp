#pragma once
#include <rnd/seeding.hpp>
#include <stdint.h>

// Compile-time checks for rnd::seed. Include this header in any translation
// unit that should perform validation, including the AVR sketch.
namespace rnd::detail::validation {
	// Fixed values, so a change to how from_text turns text into seeds is never
	// silent: if these fail, the release notes must say that named seeds changed.
	// Computed with a separate Python implementation of FNV-1a and mix.
	static_assert(rnd::seed::from_text("") == 0xF5056426BF0F4164ULL);
	static_assert(rnd::seed::from_text("a") == 0x6056062300932A85ULL);
	static_assert(rnd::seed::from_text("my_game_seed") == 0xB2F31DEF3A9DEF9DULL);
	static_assert(rnd::seed::from_text("level1") == 0xA663E5778C2B93C5ULL);
	static_assert(rnd::seed::from_text("level2") == 0xAEDEA16882B8CAA6ULL);
	static_assert(rnd::seed::from_text("forest_spawns") == 0x94BD200C469ECE3AULL);

	// Bytes above 0x7F hash the same whether char is signed (x86, AVR) or
	// unsigned (ARM). Written as escapes so the source encoding cannot matter.
	static_assert(rnd::seed::from_text("\xC3\xA5\xC3\xA4\xC3\xB6") == 0x417223410E6F99A7ULL);
	static_assert(rnd::seed::from_text("\xFF") == 0xAF9C4AD1DC032273ULL);

	// The literal overload stops before the terminating '\0'; the pointer and
	// length overload hashes exactly the bytes it is given.
	static_assert(rnd::seed::from_text("level1") == rnd::seed::from_text("level1", 6));
	static_assert(rnd::seed::from_text("level1") != rnd::seed::from_text("level1", 7));
	constexpr char unterminated[] = {'a', 'b', 'c'};
	static_assert(rnd::seed::from_text(unterminated) == rnd::seed::from_text("abc"));
}

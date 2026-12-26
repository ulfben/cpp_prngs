#pragma once
#include <rnd/seeding.hpp>
#include <stdint.h>

// Compile-time checks for rnd::seed. Include this header in any translation
// unit that should perform validation, including the AVR sketch.
namespace rnd::detail::validation {
	// Fixed values, so a change to how from_text turns text into seeds is never
	// silent: if these fail, the release notes must say that named seeds changed.
	// Computed with a separate Python implementation of FNV-1a and mx3h.
	static_assert(rnd::seed::from_text("") == 0x8A4A0EAD5646312BULL);
	static_assert(rnd::seed::from_text("a") == 0x77800339E3BB29ECULL);
	static_assert(rnd::seed::from_text("my_game_seed") == 0x3B549F160ACD6816ULL);
	static_assert(rnd::seed::from_text("level1") == 0xD1BB39934C4C778DULL);
	static_assert(rnd::seed::from_text("level2") == 0xB2EC916CAC58608FULL);
	static_assert(rnd::seed::from_text("forest_spawns") == 0x1D48361BD8767350ULL);

	// Bytes above 0x7F hash the same whether char is signed (x86, AVR) or
	// unsigned (ARM). Written as escapes so the source encoding cannot matter.
	static_assert(rnd::seed::from_text("\xC3\xA5\xC3\xA4\xC3\xB6") == 0x837168D2E5C1F5F0ULL);
	static_assert(rnd::seed::from_text("\xFF") == 0x9BD7295500FCD5A6ULL);

	// The literal overload stops before the terminating '\0'; the pointer and
	// length overload hashes exactly the bytes it is given.
	static_assert(rnd::seed::from_text("level1") == rnd::seed::from_text("level1", 6));
	static_assert(rnd::seed::from_text("level1") != rnd::seed::from_text("level1", 7));
	constexpr char unterminated[] = {'a', 'b', 'c'};
	static_assert(rnd::seed::from_text(unterminated) == rnd::seed::from_text("abc"));
}

#pragma once
#include <rnd/seeding.hpp>
#include <stdint.h>

// Compile-time checks for rnd::seed. Include this header in any translation
// unit that should perform validation, including the AVR sketch.
namespace rnd::detail::validation {
	// Fixed values, so a change to how from_text turns text into seeds is never
	// silent: if these fail, the release notes must say that named seeds changed.
	// Computed with a separate Python implementation of FNV-1a and mx3h.
	static_assert(rnd::seed::from_text("") == 0x24CE920DD81B6694ULL);
	static_assert(rnd::seed::from_text("a") == 0x8D0576ABC491948FULL);
	static_assert(rnd::seed::from_text("my_game_seed") == 0xFA815F853ECB47D7ULL);
	static_assert(rnd::seed::from_text("level1") == 0x07F6747282760C1EULL);
	static_assert(rnd::seed::from_text("level2") == 0x6B3274CEE66FE6F3ULL);
	static_assert(rnd::seed::from_text("forest_spawns") == 0x0247626CA3F9D753ULL);

	// Bytes above 0x7F hash the same whether char is signed (x86, AVR) or
	// unsigned (ARM). Written as escapes so the source encoding cannot matter.
	static_assert(rnd::seed::from_text("\xC3\xA5\xC3\xA4\xC3\xB6") == 0x328BB67F43EBBC93ULL);
	static_assert(rnd::seed::from_text("\xFF") == 0x0968D7FAF551F7C0ULL);

	// The literal overload stops before the terminating '\0'; the pointer and
	// length overload hashes exactly the bytes it is given.
	static_assert(rnd::seed::from_text("level1") == rnd::seed::from_text("level1", 6));
	static_assert(rnd::seed::from_text("level1") != rnd::seed::from_text("level1", 7));
	constexpr char unterminated[] = {'a', 'b', 'c'};
	static_assert(rnd::seed::from_text(unterminated) == rnd::seed::from_text("abc"));
}

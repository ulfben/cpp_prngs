#pragma once
#include <rnd/seeding.hpp>
#include <stdint.h>

// Compile-time checks for rnd::seed. Include this header in any translation
// unit that should perform validation, including the AVR sketch.
namespace rnd::detail::validation {
	// Fixed values, so a change to how from_text turns text into seeds is never
	// silent: if these fail, the release notes must say that named seeds changed.
	// They match the original seed::from_text from commit 25deb4a.
	static_assert(rnd::seed::from_text("") == 0x9EA80575CCEE9CA6ULL);
	static_assert(rnd::seed::from_text("a") == 0x53EA4D6E37A40DB1ULL);
	static_assert(rnd::seed::from_text("my_game_seed") == 0x479BCF4D2B43CE46ULL);
	static_assert(rnd::seed::from_text("level1") == 0xE0BC3E5016EBEB85ULL);
	static_assert(rnd::seed::from_text("level2") == 0xAC9ECBB2DB68A028ULL);
	static_assert(rnd::seed::from_text("forest_spawns") == 0xCE71F3ECDB0527C7ULL);

	// Bytes above 0x7F hash the same whether char is signed (x86, AVR) or
	// unsigned (ARM). Written as escapes so the source encoding cannot matter.
	static_assert(rnd::seed::from_text("\xC3\xA5\xC3\xA4\xC3\xB6") == 0xE69B7828C9BA82FDULL);
	static_assert(rnd::seed::from_text("\xFF") == 0x9C853DE8D46D3DE9ULL);

	// The literal overload stops before the terminating '\0'; the pointer and
	// length overload hashes exactly the bytes it is given.
	static_assert(rnd::seed::from_text("level1") == rnd::seed::from_text("level1", 6));
	static_assert(rnd::seed::from_text("level1") != rnd::seed::from_text("level1", 7));
	constexpr char unterminated[] = {'a', 'b', 'c'};
	static_assert(rnd::seed::from_text(unterminated) == rnd::seed::from_text("abc"));
}

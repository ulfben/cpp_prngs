#pragma once
#include <assert.h>
#include <stdlib.h> // abort(); AVR-libc provides it too.

// Every documented precondition in the library is checked through
// RND_DETAIL_REQUIRE, so a broken precondition behaves the same everywhere:
//
// - Debug builds: assert() reports the condition, the message, the file and
//   the line, and on MSVC breaks into the debugger at the faulty call.
// - Release builds (NDEBUG): abort() stops the program at the faulty call
//   instead of continuing into undefined behaviour or an endless loop.
// - Constant evaluation: either call makes the expression non-constant, so
//   the mistake becomes a compile error.
//
// abort() is not constexpr, but C++17 allows a constexpr function to contain
// it: only reaching it during constant evaluation is an error.
#define RND_DETAIL_REQUIRE(condition, message) \
	do{ \
		if(!(condition)){ \
			assert(false && message); \
			abort(); \
		} \
	}while(false)

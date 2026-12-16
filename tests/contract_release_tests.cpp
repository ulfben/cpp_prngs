// Built with NDEBUG, so assert() is compiled out: this checks that broken
// preconditions still stop the program through abort() in release builds.
#ifndef NDEBUG
#error "contract_release_tests.cpp must be compiled with NDEBUG"
#endif
#include "gtest/gtest.h"
#include <rnd/engines/small_fast8.hpp>
#include <rnd/engines/small_fast32.hpp>
#include <rnd/random.hpp>
#include <cstdint>
#include <vector>
#if defined(_MSC_VER)
#include <stdlib.h>
#endif

TEST(ReleaseContractDeathTest, BrokenPreconditionsAbortWithoutAsserts){
	rnd::Random<rnd::SmallFast32> rng{};
	std::vector<int> empty;
	const std::uint8_t zero_weights[]{0, 0};

	EXPECT_DEATH((void) rng.next(0u), "");
	EXPECT_DEATH((void) rng.next(-1), "");
	EXPECT_DEATH((void) rng.bits(0), "");
	EXPECT_DEATH((void) rng.between(5, 4), "");
	EXPECT_DEATH((void) rng.element(empty), ""); // would read past the end without the check
	EXPECT_DEATH((void) rng.weighted_index(zero_weights), "");
	EXPECT_DEATH((void) rnd::SmallFast8::from_state({0, 0, 0, 0}), "");
}

int main(int argc, char** argv){
#if defined(_MSC_VER)
	_set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT); // no dialog box
#endif
	::testing::InitGoogleTest(&argc, argv);
	return RUN_ALL_TESTS();
}

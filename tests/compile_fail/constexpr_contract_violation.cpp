// A broken precondition during constant evaluation must be a compile error.
// CMake builds this file twice: without RND_EXPECT_COMPILE_ERROR it must
// compile (proving the file itself is fine), and with it the build must fail.
#include <rnd/engines/small_fast32.hpp>
#include <rnd/random.hpp>

constexpr unsigned draw(unsigned bound){
	rnd::Random<rnd::SmallFast32> rng{};
	return rng.next(bound);
}

static_assert(draw(10u) < 10u);

#ifdef RND_EXPECT_COMPILE_ERROR
static_assert(draw(0u) == 0u); // next(0) breaks a precondition: not a constant expression
#endif

int main(){}

#pragma once
#include "../seeding.hpp" // the mx3h mixer
#include <stdint.h> // AVR-libc provides <stdint.h>, but not the C++ <cstdint> wrapper.

/*
  Mx3h - 64-bit output and 64-bit state.

  A 64-bit counter, hashed on every draw. It visits every state once in 2^64
  draws and lets us skip ahead in constant time.

  The mixer can be undone, so every 64-bit value appears exactly once per
  period. All seeds share one cycle, but the seed is hashed, so nearby seeds
  start far apart.

  The mixer is Pelle Evensen's mx3h, a variant of Jon Maiga's mx3. For where
  it comes from and how it differs, see ../seeding.hpp.

  The counter and seeding follow the random class in mx3 (CC0):
  https://github.com/jonmaiga/mx3

  C++ implementation by Ulf Benjaminsson, 2026
  https://github.com/ulfben/cpp_prngs

  Licensed under the MIT License. See LICENSE.md for details.
*/
namespace rnd {

class Mx3h final{
    using u64 = uint64_t;
    static constexpr u64 DEFAULT_SEED = 0xFEEDFACECAFEBEEFULL;

    u64 state_;

    // mx3h maps zero to zero, so without the added constant, seed 0 would
    // start at state 0 and return 0 first.
    static constexpr u64 hash_seed(u64 value) noexcept{
        return rnd::seed::mx3h(value + rnd::seed::mx3h_multiplier);
    }

    struct Direct final{}; // tag for from_state()
    // Private constructor to let from_state() bypass the seed hashing.
    constexpr Mx3h(u64 state, Direct) noexcept : state_(state){}

public:
    using result_type = u64;
    using seed_type = u64;
    struct state_type final{
        u64 state;
    };

    constexpr Mx3h() noexcept : Mx3h(DEFAULT_SEED){}

    // Every seed, including zero, gets its own starting position.
    explicit constexpr Mx3h(seed_type value) noexcept : state_(hash_seed(value)){}

    constexpr state_type state() const noexcept{
        return {state_};
    }

    // Continues from a snapshot, bypassing the seed hashing.
    static constexpr Mx3h from_state(state_type snapshot) noexcept{
        return Mx3h{snapshot.state, Direct{}};
    }

    constexpr void seed() noexcept{
        seed(DEFAULT_SEED);
    }
    constexpr void seed(seed_type value) noexcept{
        state_ = hash_seed(value);
    }

    constexpr result_type next() noexcept{
        return rnd::seed::mx3h(state_++);
    }

    constexpr result_type operator()() noexcept{
        return next();
    }

    constexpr void discard(unsigned long long n) noexcept{
        // Each call to next() only advances the counter by one,
        // so we can skip directly to the desired state in O(1).
        state_ += n;
    }

    static constexpr result_type (min)() noexcept{ // Parentheses prevent expansion of Arduino's min macro.
        return result_type{0};
    }
    static constexpr result_type (max)() noexcept{ // Parentheses prevent expansion of Arduino's max macro.
        // Equivalent to std::numeric_limits<result_type>::max(), but <limits> is not available on AVR-libc.
        return static_cast<result_type>(~result_type{0});
    }

    constexpr bool operator==(const Mx3h& rhs) const noexcept{
        return state_ == rhs.state_;
    }
    constexpr bool operator!=(const Mx3h& rhs) const noexcept{
        return !(*this == rhs);
    }
};

} // namespace rnd

#pragma once
#include "../detail/bit_operations.hpp"
#include "../detail/contract.hpp"
#include <stdint.h> // AVR-libc provides <stdint.h>, but not the C++ <cstdint> wrapper.
/*
  RomuDuoJr - Modern C++ Port

  Based on "xromu2jr.h" by Rhet Butler (public domain):
  https://github.com/Almightygir/rhet_RNG/blob/main/xromu2jr.h

  "xromu2jr.h" is based on Mark Overton's Romu family:
  https://romu-random.org/

  Featured as a top performer in Rhet Butler's "RNG Battle Royale" (2020):
  https://web.archive.org/web/20220704174727/https://rhet.dev/wheel/rng-battle-royale-47-prngs-9-consoles/

  Butler's "Finer init" borrows the first multiplier and the 23/51 XOR-shifts
  from Pelle Evensen's NASAM mixer. This port uses the same mixing steps.
  https://mostlymangling.blogspot.com/2020/01/nasam-not-another-strange-acronym-mixer.html

  C++ port and modifications by Ulf Benjaminsson, 2025
  https://github.com/ulfben/cpp_prngs/

  Licensed under the MIT License. See LICENSE.md for details.
*/
namespace rnd {

class RomuDuoJr final{
   using u64 = uint64_t;
   u64 x;
   u64 y;

   struct Direct final{}; //tag for from_state()
   //private constructor to allow factory function from_state() to bypass the seeding routines.
   constexpr RomuDuoJr(u64 xstate, u64 ystate, Direct) noexcept
      : x(xstate), y(ystate){
      RND_DETAIL_REQUIRE((x | y) != 0, "RomuDuoJr all-zero state is invalid");
   }
public:
   using result_type = u64;
   using seed_type = u64;   
   struct state_type final{
      u64 x;
      u64 y;
   };

   constexpr RomuDuoJr() noexcept : RomuDuoJr(0xFEEDFACEFEEDFACEULL){}

   // Seeding follows Rhet Butler's initializer, which he tested for short
   // cycles: https://github.com/Almightygir/rhet_RNG/blob/main/xromu2jr.h
   // Every seed gets its own starting state, except that 0 and UINT64_MAX
   // share one. The steps below then scramble that start, so nearby seeds
   // produce unrelated sequences.
   explicit constexpr RomuDuoJr(seed_type seed) noexcept
      : x(0x9E6C63D0676A9A99ULL), y(static_cast<u64>(seed == 0) - seed){ // Butler's !seed - seed
      y *= x;
      y = y ^ (y >> 23) ^ (y >> 51);
      y *= x;
      x *= rnd::detail::rotl(y, 27);
      y = y ^ (y >> 23) ^ (y >> 51);
   }

   constexpr void seed() noexcept{
      *this = RomuDuoJr{};
   }

   constexpr void seed(seed_type seed) noexcept{
      *this = RomuDuoJr{seed};
   }

   //factory function to create a RomuDuoJr from a state, bypassing the seeding routines.
   constexpr state_type state() const noexcept{
      return {x, y};
   }

   static constexpr RomuDuoJr from_state(state_type state) noexcept{
      return RomuDuoJr{state.x, state.y, Direct{}};
   }

   constexpr result_type next() noexcept{
      const u64 old_x = x;
      x = y * 15241094284759029579ULL;
      y = rnd::detail::rotl(y - old_x, 27);
      return old_x;
   }

   constexpr result_type operator()() noexcept{
      return next();
   }

   constexpr void discard(result_type n) noexcept{
      while(n--){
         next();
      }
   }

   static constexpr result_type (min)() noexcept{ // Parentheses prevent expansion of Arduino's min macro.
       return result_type{0};
   }

   static constexpr result_type (max)() noexcept{ // Parentheses prevent expansion of Arduino's max macro.
      // Equivalent to std::numeric_limits<result_type>::max(), but <limits> is not available on AVR-libc.
      return static_cast<result_type>(~result_type{0});
   }

   constexpr bool operator==(const RomuDuoJr& rhs) const noexcept{
      return x == rhs.x && y == rhs.y;
   }
   constexpr bool operator!=(const RomuDuoJr& rhs) const noexcept{
      return !(*this == rhs);
   }
};

} // namespace rnd

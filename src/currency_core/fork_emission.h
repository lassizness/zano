#pragma once

#include <cstdint>

namespace fork_emission
{
// Devnet v2 consensus profile. Height zero is the one-time genesis allocation.
using amount = std::uint64_t;
using height_type = std::uint64_t;

inline constexpr amount atomic_units_per_coin = 100'000'000ULL;
inline constexpr amount premine = 5'000'000ULL * atomic_units_per_coin;
inline constexpr amount initial_reward = 4 * atomic_units_per_coin;
inline constexpr amount tail_reward = atomic_units_per_coin;
inline constexpr height_type blocks_per_epoch = 525'600;

constexpr amount scheduled_base_reward(height_type height) noexcept
{
  if (height == 0)
    return premine;
  const height_type epoch = (height - 1) / blocks_per_epoch;
  // Bound the shift for every uint64 height.
  return epoch >= 2 ? tail_reward : initial_reward >> epoch;
}
} // namespace fork_emission

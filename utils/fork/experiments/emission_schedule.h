#pragma once

#include <cstdint>

namespace fork_emission_experiment
{
// Candidate profile only. Not included by the consensus implementation.
// Height 0 belongs to genesis and is deliberately NOT rewarded here.
using amount = std::uint64_t;
using height_type = std::uint64_t;

inline constexpr amount atomic_units_per_coin = 1'000'000'000'000ULL;
inline constexpr amount initial_reward = 12 * atomic_units_per_coin;
inline constexpr amount tail_reward = atomic_units_per_coin;
inline constexpr height_type blocks_per_epoch = 131'400;

constexpr amount scheduled_base_reward(height_type height) noexcept
{
  if (height == 0)
    return 0;
  // Genesis does not consume any of the first epoch's 131,400 blocks.
  const height_type epoch = (height - 1) / blocks_per_epoch;
  // Guard before shifting: valid for every uint64 height, including its max.
  if (epoch >= 4)
    return tail_reward;
  return initial_reward >> epoch;
}
} // namespace fork_emission_experiment

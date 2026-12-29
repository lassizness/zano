#pragma once

#include <cstdint>

namespace fork_pos_policy
{
// Local wallet policy only. The existing consensus rule is
// candidate_height - max_related_block_height - 1 >= min_age.
constexpr bool legacy_age_ready(std::uint64_t candidate_height,
                                std::uint64_t related_height,
                                std::uint64_t min_age) noexcept
{
  return related_height < candidate_height &&
         candidate_height - related_height - 1 >= min_age;
}

struct scan_range
{
  std::uint64_t first = 0;
  std::uint64_t last = 0;
};

// Valid aligned timestamps strictly after the median, no later than now,
// and no more than window seconds in the past. No future-dated minting.
constexpr bool local_scan_range(std::uint64_t median, std::uint64_t now,
                                std::uint64_t window, std::uint64_t step,
                                scan_range& range) noexcept
{
  range = {};
  if (!step || median >= now)
    return false;
  const auto last = now - now % step;
  const auto recent = now > window ? now - window : 0;
  if (last <= median || recent > last)
    return false;

  // last > median and last is aligned, so advancing to the next tick
  // cannot overflow. The same applies to rounding recent upwards.
  const auto after_median = median - median % step + step;
  const auto recent_tick = recent % step ? recent - recent % step + step : recent;
  const auto first = after_median > recent_tick ? after_median : recent_tick;
  if (first > last)
    return false;
  range = {first, last};
  return true;
}
}

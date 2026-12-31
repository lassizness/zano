#pragma once
#include <cstdint>

namespace currency::native_ring_policy
{
  constexpr bool age_at_least(uint64_t candidate_height, uint64_t source_height, uint64_t required)
  {
    return source_height < candidate_height && candidate_height - source_height >= required;
  }

  constexpr bool decoy_count_allowed(bool forced_no_mix, uint64_t decoys, uint64_t minimum_decoys)
  {
    return forced_no_mix ? decoys == 0 : decoys >= minimum_decoys;
  }

  // Independent of the chain on which an output was found.
  constexpr bool reference_allowed(uint64_t candidate_height, uint64_t source_height,
    bool coinbase, uint64_t coinbase_age, bool check_coinage, uint64_t minimum_coinage,
    bool forced_no_mix, uint64_t ring_size, uint64_t minimum_decoys)
  {
    return ring_size != 0 && decoy_count_allowed(forced_no_mix, ring_size - 1, minimum_decoys) &&
      age_at_least(candidate_height, source_height, check_coinage ? minimum_coinage : 0) &&
      (!coinbase || age_at_least(candidate_height, source_height, coinbase_age));
  }
}

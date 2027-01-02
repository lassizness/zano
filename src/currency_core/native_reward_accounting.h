// Native block subsidy reporting; independent of confidential output amounts.
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace currency
{
  namespace native_reward_accounting
  {
    // Calculate against the predecessor window of the requested height, not
    // the current chain tip. The caller must hold a consistent chain snapshot.
    template<class ReadBlockSize, class CalculateReward>
    bool from_history(uint64_t height, uint64_t chain_size, size_t cumulative_size,
      size_t window, ReadBlockSize read_block_size, CalculateReward calculate,
      uint64_t& reward)
    {
      reward = 0;
      if (height > chain_size)
        return false;
      const uint64_t count = std::min<uint64_t>(height, window);
      std::vector<size_t> sizes;
      sizes.reserve(static_cast<size_t>(count));
      for (uint64_t i = height - count; i < height; ++i)
        sizes.push_back(read_block_size(i));

      reward = calculate(height, cumulative_size, sizes);
      return reward != 0;
    }

    struct reward_report
    {
      bool known;
      uint64_t reward;
      uint64_t penalty;
    };

    // Fees are burned; neither fees nor other burns are part of the subsidy.
    // Unknown (e.g. not yet fully validated alternative blocks) is explicit.
    inline reward_report report(uint64_t base_reward, uint64_t reward, bool known)
    {
      if (!known || reward == 0 || reward > base_reward)
        return {false, 0, 0};
      return {true, reward, base_reward - reward};
    }
  }
}

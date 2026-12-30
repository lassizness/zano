// Standalone regression test; does not need Boost or the node runtime.
#include "../../../src/currency_core/native_reward_accounting.h"
#include <cassert>

using namespace currency::native_reward_accounting;
int main()
{
  const std::vector<size_t> blocks{10, 20, 30, 40, 50};
  auto read = [&](uint64_t h) { return blocks.at(h); };
  uint64_t reward = 0;
  auto check = [&](uint64_t h, std::vector<size_t> expected)
  {
    auto calculate = [&](uint64_t height, size_t size, const std::vector<size_t>& history)
    {
      assert(height == h && size == 99);
      assert(history == expected);
      return uint64_t{75};
    };
    assert(from_history(h, blocks.size(), 99, 2, read, calculate, reward));
    assert(reward == 75);
  };
  check(0, {});
  check(1, {10});
  check(3, {20,30});
  check(5, {40,50});
  auto invalid = [](uint64_t, size_t, const std::vector<size_t>&) { return uint64_t{0}; };
  assert(!from_history(6, blocks.size(), 99, 2, read, invalid, reward));
  assert(reward == 0);
  assert(!from_history(3, blocks.size(), 99, 2, read, invalid, reward));
  auto r = report(100, 75, true);
  assert(r.known && r.reward == 75 && r.penalty == 25);
  r = report(100, 100, true);
  assert(r.known && r.reward == 100 && r.penalty == 0);
  for (auto unknown : {report(100, 75, false), report(100, 0, true), report(100, 101, true)})
    assert(!unknown.known && unknown.reward == 0 && unknown.penalty == 0);
}

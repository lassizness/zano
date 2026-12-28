#include "../../../src/wallet/fork_pos_policy.h"
#include <cassert>
#include <cstdint>
#include <iostream>
#include <limits>

using namespace fork_pos_policy;

static_assert(!legacy_age_ready(104, 94, 10));
static_assert(legacy_age_ready(105, 94, 10));
static_assert(!legacy_age_ready(0, 0, 10));
static_assert(!legacy_age_ready(1, 2, 10));
static_assert(legacy_age_ready(11, 0, 10));

int main()
{
  scan_range r;
  assert(!local_scan_range(1798479082, 1798478628, 600, 15, r));
  assert(local_scan_range(1798479082, 1798479105, 600, 15, r));
  assert(r.first == 1798479090 && r.last == 1798479105);
  assert(local_scan_range(10, 10005, 600, 15, r));
  assert(r.first == 9405 && r.last == 10005);
  assert(local_scan_range(100, 105, 600, 15, r));
  assert(r.first == 105 && r.last == 105); // single valid tick
  assert(!local_scan_range(100, 104, 600, 15, r));
  assert(!local_scan_range(1, 30, 600, 0, r));
  assert(local_scan_range(0, 15, 600, 15, r));
  assert(r.first == 15 && r.last == 15);
  const auto top = std::numeric_limits<std::uint64_t>::max();
  assert(local_scan_range(top - 30, top, 600, 15, r));
  assert(r.last <= top && r.first > top-30);
  for (std::uint64_t now = 0; now < 300; ++now)
    for (std::uint64_t median = 0; median < 350; ++median)
      if (local_scan_range(median, now, 60, 15, r))
      {
        assert(r.first <= r.last && r.first > median && r.last <= now);
        assert(r.first % 15 == 0 && r.last % 15 == 0);
        assert(now - r.first <= 60);
      }
  std::cout << "fork PoS wallet policy tests passed\n";
}

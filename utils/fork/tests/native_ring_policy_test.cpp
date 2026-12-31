#include "../../../src/currency_core/native_ring_policy.h"
#include <cassert>
#include <cstdint>
#include <limits>

using namespace currency::native_ring_policy;

int main()
{
  // Exactly one real reference plus fifteen decoys for confidential outputs.
  assert(!reference_allowed(100, 90, false, 10, true, 10, false, 0, 15));
  assert(!reference_allowed(100, 90, false, 10, true, 10, false, 15, 15));
  assert(reference_allowed(100, 90, false, 10, true, 10, false, 16, 15));
  assert(reference_allowed(100, 90, false, 10, true, 10, false, 17, 15));

  // Auditable/no-mix outputs must never appear in a mixed ring.
  assert(reference_allowed(100, 90, false, 10, true, 10, true, 1, 15));
  assert(!reference_allowed(100, 90, false, 10, true, 10, true, 16, 15));

  // First fork block, source from ancestor versus younger source from alt branch.
  // Same rule and exact boundary on both branches; no extra confirmation.
  assert(reference_allowed(100, 90, false, 10, true, 10, false, 16, 15));
  assert(!reference_allowed(100, 91, false, 10, true, 10, false, 16, 15));
  assert(!reference_allowed(100, 100, false, 10, true, 10, false, 16, 15));
  assert(!reference_allowed(100, 101, false, 10, false, 10, false, 16, 15));
  assert(!reference_allowed(0, std::numeric_limits<uint64_t>::max(), true, 10, true, 10, false, 16, 15));
  assert(age_at_least(std::numeric_limits<uint64_t>::max(), std::numeric_limits<uint64_t>::max() - 10, 10));

  // Pending mempool transactions may wait for coinage. Coinbase maturity and
  // ring size are mandatory even when the ordinary coinage gate is deferred.
  assert(reference_allowed(100, 99, false, 10, false, 10, false, 16, 15));
  assert(!reference_allowed(100, 99, true, 10, false, 10, false, 16, 15));
  assert(!reference_allowed(100, 90, true, 12, true, 10, false, 16, 15));
  assert(reference_allowed(100, 88, true, 12, true, 10, false, 16, 15));
}

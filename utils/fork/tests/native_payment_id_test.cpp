#include "../../../src/currency_core/native_payment_id.h"
#include <cassert>
#include <limits>

using namespace currency::native_payment_id;

int main()
{
  uint64_t value = 123;
  assert(decode({}, value) && value == 0);
  assert(encode(0).empty());

  // A fixed vector guards against platform-dependent byte ordering.
  const std::string bytes("\x01\x23\x45\x67\x89\xab\xcd\xef", 8);
  assert(decode(bytes, value) && value == UINT64_C(0xefcdab8967452301));
  assert(encode(value) == bytes);

  for (uint64_t id : {UINT64_C(1), UINT64_C(0x100), UINT64_C(0x8000000000000000), UINT64_MAX})
  {
    auto encoded = encode(id);
    assert(encoded.size() == wire_size);
    assert(decode(encoded, value) && value == id);
  }

  for (std::size_t n : {1u, 7u, 9u, 128u})
  {
    value = 123;
    assert(!decode(std::string(n, 'a'), value) && value == 0);
  }
  assert(!valid(std::string(wire_size, '\0')));
  assert(valid(bytes));
}

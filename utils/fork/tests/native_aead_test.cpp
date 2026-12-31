#include "../../../src/crypto/native_aead.h"
#include <cassert>
using namespace crypto::native_aead;

int main()
{
  const std::string key(32, 'k'), wrong(32, 'w'), clear("private\0payload", 15), aad("bound context");
  const purpose domains[] = {purpose::unsigned_tx, purpose::signed_tx, purpose::ionic_context,
    purpose::comment, purpose::service_body, purpose::isolated_body, purpose::isolated_sender_key,
    purpose::sender_derivation, purpose::seed_backup};
  for (auto domain : domains)
  {
    std::string frame, another, output = "untouched";
    assert(seal(clear, key, domain, frame, aad));
    assert(seal(clear, key, domain, another, aad) && frame != another);
    assert(has_frame(frame) && frame.size() == clear.size() + overhead);
    for (auto other : domains)
      if (other != domain) assert(!open(frame, key, other, output, aad));
    assert(!open(frame, wrong, domain, output, aad));
    assert(!open(frame, key, domain, output, "other context"));
    assert(output == "untouched");
    for (size_t i = 0; i < frame.size(); ++i)
    {
      auto corrupted = frame;
      corrupted[i] ^= 1;
      assert(!open(corrupted, key, domain, output, aad));
      assert(output == "untouched");
      assert(!open(std::string_view(frame).substr(0, i), key, domain, output, aad));
    }
    assert(open(frame, key, domain, output, aad) && output == clear);
    assert(seal(output, key, domain, output, aad));
    assert(open(output, key, domain, output, aad) && output == clear);
    assert(seal({}, key, domain, output, aad));
    assert(open(output, key, domain, output, aad) && output.empty());
    assert(!open(clear, key, domain, output, aad));
    assert(!seal(clear, "short", domain, output, aad));
  }
  std::string seed(32, 's'), encrypted, second, result;
  assert(seal_seed(seed, "password", aad, encrypted));
  assert(encrypted.size() == 80);
  assert(seal_seed(seed, "password", aad, second) && second != encrypted);
  assert(open_seed(encrypted, "password", aad, result) && result == seed);
  assert(!open_seed(encrypted, "wrong", aad, result));
  assert(!open_seed(encrypted, "password", "changed metadata", result));
  encrypted[0] ^= 1;
  assert(!open_seed(encrypted, "password", aad, result));
  assert(!open_seed(seed, "password", aad, result));
  assert(!seal_seed(seed, "", aad, result));
}

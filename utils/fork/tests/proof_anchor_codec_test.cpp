#include "../../../src/currency_core/proof_anchor_codec.h"
#include <cassert>

using namespace currency::proof_anchor_codec;

int main()
{
  root_type root{};
  std::string encoded;
  assert(!encode(root, encoded));
  assert(decode("ordinary miner metadata", root) == status::absent);
  assert(decode("CPPA", root) == status::malformed);
  assert(!from_hex(std::string(64, '0'), root));
  assert(!from_hex(std::string(64, 'g'), root));
  assert(!from_hex("abcd", root));
  const std::string hex = "000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f";
  assert(from_hex(hex, root));
  assert(to_hex(root) == hex);
  assert(encode(root, encoded));
  assert(encoded.size() == 37 && encoded.substr(0, 4) == "CPPA");
  assert(static_cast<uint8_t>(encoded[4]) == 1);
  root_type decoded{};
  assert(decode(encoded, decoded) == status::present && decoded == root);
  auto wrong_version = encoded;
  wrong_version[4] = 2;
  assert(decode(wrong_version, decoded) == status::malformed);
  assert(decode(encoded + "x", decoded) == status::malformed);
  encoded.pop_back();
  assert(decode(encoded, decoded) == status::malformed);
  encoded = std::string("CPPA\x01", 5) + std::string(32, '\0');
  assert(decode(encoded, decoded) == status::malformed);
}

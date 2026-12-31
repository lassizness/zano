#include "../../../src/crypto/native_aead.h"
#include <cassert>
#include <sstream>
using namespace crypto::native_aead;

int main()
{
  const std::string key(32, 'k'), wrong(32, 'w'), clear("private\0payload", 15), aad("bound context");
  const purpose domains[] = {purpose::unsigned_tx, purpose::signed_tx, purpose::ionic_context,
    purpose::comment, purpose::service_body, purpose::isolated_body, purpose::isolated_sender_key,
    purpose::sender_derivation, purpose::seed_backup, purpose::wallet_keys,
    purpose::wallet_body, purpose::app_config, purpose::wallet_data};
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

  // Multi-record authenticated wallet body: a valid final record is mandatory.
  const std::string large(archive_chunk_size * 2 + 17, 'L');
  std::ostringstream stream(std::ios::binary);
  assert(seal_archive(large, key, aad, stream));
  const auto archive = stream.str();
  auto read = [&](const std::string& data, std::string_view secret, std::string_view context, std::string& out) {
    std::istringstream input(data, std::ios::binary);
    return open_archive(input, secret, context, out);
  };
  assert(read(archive, key, aad, result) && result == large);
  result = "untouched";
  assert(!read(archive, wrong, aad, result));
  assert(!read(archive, key, "wrong header", result));
  assert(!read(archive + "x", key, aad, result));
  assert(!read(archive.substr(0, archive.size() - 1), key, aad, result));
  auto changed = archive;
  changed[0] ^= 1;
  assert(!read(changed, key, aad, result));
  changed = archive;
  changed[12345] ^= 1;
  assert(!read(changed, key, aad, result));
  const auto record_size = archive_chunk_size + overhead + 4;
  changed = archive.substr(record_size, record_size) + archive.substr(0, record_size) + archive.substr(2 * record_size);
  assert(!read(changed, key, aad, result));
  assert(result == "untouched");
  std::ostringstream empty(std::ios::binary);
  assert(seal_archive({}, key, aad, empty));
  assert(read(empty.str(), key, aad, result) && result.empty());

  secret_key a, b;
  assert(!password_key("", std::string(salt_size, 'a'), a));
  assert(password_key("", std::string(salt_size, 'a'), a, true));
  assert(password_key("", std::string(salt_size, 'b'), b, true));
  assert(bytes(a.data) != bytes(b.data));
  assert(!password_key("pw", "short salt", a));
}

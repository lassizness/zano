// CryptoPlatform native encrypted payload format. OpenSSL provides all primitives.
#pragma once

#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/kdf.h>
#include <openssl/rand.h>
#include <array>
#include <cstddef>
#include <climits>
#include <memory>
#include <string>
#include <string_view>
#include <type_traits>
#include <cstdint>
#include <istream>
#include <ostream>
#include <limits>

namespace crypto::native_aead
{
inline constexpr std::string_view magic = "CPA1";
inline constexpr size_t nonce_size = 12;
inline constexpr size_t tag_size = 16;
inline constexpr size_t overhead = magic.size() + nonce_size + tag_size;
inline constexpr size_t salt_size = 16;
inline constexpr size_t max_payload = 64 * 1024 * 1024;

enum class purpose { unsigned_tx, signed_tx, ionic_context, comment, service_body,
                     isolated_body, isolated_sender_key, sender_derivation, seed_backup,
                     wallet_keys, wallet_body, app_config, wallet_data };

inline std::string_view label(purpose p)
{
  switch (p)
  {
    case purpose::unsigned_tx: return "CryptoPlatform/v1/unsigned-tx";
    case purpose::signed_tx: return "CryptoPlatform/v1/signed-tx";
    case purpose::ionic_context: return "CryptoPlatform/v1/ionic-context";
    case purpose::comment: return "CryptoPlatform/v1/comment";
    case purpose::service_body: return "CryptoPlatform/v1/service-body";
    case purpose::isolated_body: return "CryptoPlatform/v1/isolated-body";
    case purpose::isolated_sender_key: return "CryptoPlatform/v1/isolated-sender-key";
    case purpose::sender_derivation: return "CryptoPlatform/v1/sender-derivation";
    case purpose::seed_backup: return "CryptoPlatform/v1/seed-backup";
    case purpose::wallet_keys: return "CryptoPlatform/v1/wallet-keys";
    case purpose::wallet_body: return "CryptoPlatform/v1/wallet-body";
    case purpose::app_config: return "CryptoPlatform/v1/app-config";
    case purpose::wallet_data: return "CryptoPlatform/v1/wallet-data";
  }
  return {};
}

using cipher_ptr = std::unique_ptr<EVP_CIPHER_CTX, decltype(&EVP_CIPHER_CTX_free)>;
using kdf_ptr = std::unique_ptr<EVP_PKEY_CTX, decltype(&EVP_PKEY_CTX_free)>;

struct secret_key
{
  std::array<unsigned char, 32> data{};
  ~secret_key() { OPENSSL_cleanse(data.data(), data.size()); }
};

template<typename T>
std::string_view bytes(const T& pod)
{
  static_assert(std::is_trivially_copyable_v<T>, "raw key/context must be trivially copyable");
  return {reinterpret_cast<const char*>(&pod), sizeof(T)};
}

inline bool derive_key(std::string_view material, purpose p, secret_key& key)
{
  static constexpr std::string_view salt = "CryptoPlatform/native-aead/v1";
  const auto domain = label(p);
  if (material.size() != key.data.size() || domain.empty())
    return false;
  kdf_ptr ctx(EVP_PKEY_CTX_new_id(EVP_PKEY_HKDF, nullptr), EVP_PKEY_CTX_free);
  size_t len = key.data.size();
  return ctx && EVP_PKEY_derive_init(ctx.get()) == 1
    && EVP_PKEY_CTX_set_hkdf_md(ctx.get(), EVP_sha256()) == 1
    && EVP_PKEY_CTX_set1_hkdf_salt(ctx.get(), reinterpret_cast<const unsigned char*>(salt.data()), static_cast<int>(salt.size())) == 1
    && EVP_PKEY_CTX_set1_hkdf_key(ctx.get(), reinterpret_cast<const unsigned char*>(material.data()), static_cast<int>(material.size())) == 1
    && EVP_PKEY_CTX_add1_hkdf_info(ctx.get(), reinterpret_cast<const unsigned char*>(domain.data()), static_cast<int>(domain.size())) == 1
    && EVP_PKEY_derive(ctx.get(), key.data.data(), &len) == 1 && len == key.data.size();
}

// CPA1 | random 96-bit nonce | ciphertext | 128-bit authentication tag.
// AAD binds the header, protocol purpose and caller-supplied context.
inline bool has_frame(std::string_view frame)
{
  return frame.size() >= overhead && frame.size() - overhead <= max_payload
    && frame.substr(0, magic.size()) == magic;
}

inline bool seal(std::string_view plaintext, std::string_view material, purpose p,
                 std::string& output, std::string_view context = {})
{
  if (plaintext.size() > max_payload || context.size() > max_payload)
    return false;
  secret_key key;
  if (!derive_key(material, p, key))
    return false;
  std::string frame(magic);
  frame.resize(overhead + plaintext.size());
  auto* raw = reinterpret_cast<unsigned char*>(frame.data());
  auto* nonce = raw + magic.size();
  auto* body = nonce + nonce_size;
  auto* tag = body + plaintext.size();
  cipher_ptr ctx(EVP_CIPHER_CTX_new(), EVP_CIPHER_CTX_free);
  const auto domain = label(p);
  int n = 0, written = 0, tail = 0;
  if (!ctx || RAND_bytes(nonce, nonce_size) != 1
    || EVP_EncryptInit_ex(ctx.get(), EVP_chacha20_poly1305(), nullptr, nullptr, nullptr) != 1
    || EVP_CIPHER_CTX_ctrl(ctx.get(), EVP_CTRL_AEAD_SET_IVLEN, nonce_size, nullptr) != 1
    || EVP_EncryptInit_ex(ctx.get(), nullptr, nullptr, key.data.data(), nonce) != 1
    || EVP_EncryptUpdate(ctx.get(), nullptr, &n, raw, magic.size()) != 1
    || EVP_EncryptUpdate(ctx.get(), nullptr, &n, reinterpret_cast<const unsigned char*>(domain.data()), static_cast<int>(domain.size())) != 1
    || (!context.empty() && EVP_EncryptUpdate(ctx.get(), nullptr, &n, reinterpret_cast<const unsigned char*>(context.data()), static_cast<int>(context.size())) != 1)
    || (!plaintext.empty() && EVP_EncryptUpdate(ctx.get(), body, &written, reinterpret_cast<const unsigned char*>(plaintext.data()), static_cast<int>(plaintext.size())) != 1)
    || EVP_EncryptFinal_ex(ctx.get(), body + written, &tail) != 1
    || static_cast<size_t>(written + tail) != plaintext.size()
    || EVP_CIPHER_CTX_ctrl(ctx.get(), EVP_CTRL_AEAD_GET_TAG, tag_size, tag) != 1)
    return false;
  output.swap(frame);
  if (!frame.empty()) OPENSSL_cleanse(frame.data(), frame.size());
  return true;
}

inline bool open(std::string_view frame, std::string_view material, purpose p,
                 std::string& output, std::string_view context = {})
{
  if (!has_frame(frame) || context.size() > max_payload)
    return false;
  secret_key key;
  if (!derive_key(material, p, key))
    return false;
  const auto* raw = reinterpret_cast<const unsigned char*>(frame.data());
  const auto* nonce = raw + magic.size();
  const auto* body = nonce + nonce_size;
  const auto size = frame.size() - overhead;
  const auto* tag = body + size;
  std::string decoded(size + 16, '\0'); // no caller-visible data before successful authentication
  auto* dst = reinterpret_cast<unsigned char*>(decoded.data());
  cipher_ptr ctx(EVP_CIPHER_CTX_new(), EVP_CIPHER_CTX_free);
  const auto domain = label(p);
  int n = 0, written = 0, tail = 0;
  if (!ctx
    || EVP_DecryptInit_ex(ctx.get(), EVP_chacha20_poly1305(), nullptr, nullptr, nullptr) != 1
    || EVP_CIPHER_CTX_ctrl(ctx.get(), EVP_CTRL_AEAD_SET_IVLEN, nonce_size, nullptr) != 1
    || EVP_DecryptInit_ex(ctx.get(), nullptr, nullptr, key.data.data(), nonce) != 1
    || EVP_DecryptUpdate(ctx.get(), nullptr, &n, raw, magic.size()) != 1
    || EVP_DecryptUpdate(ctx.get(), nullptr, &n, reinterpret_cast<const unsigned char*>(domain.data()), static_cast<int>(domain.size())) != 1
    || (!context.empty() && EVP_DecryptUpdate(ctx.get(), nullptr, &n, reinterpret_cast<const unsigned char*>(context.data()), static_cast<int>(context.size())) != 1)
    || (size && EVP_DecryptUpdate(ctx.get(), dst, &written, body, static_cast<int>(size)) != 1)
    || EVP_CIPHER_CTX_ctrl(ctx.get(), EVP_CTRL_AEAD_SET_TAG, tag_size, const_cast<unsigned char*>(tag)) != 1
    || EVP_DecryptFinal_ex(ctx.get(), dst + written, &tail) != 1
    || static_cast<size_t>(written + tail) != size)
  {
    OPENSSL_cleanse(decoded.data(), decoded.size());
    return false;
  }
  decoded.resize(size);
  output.swap(decoded);
  if (!decoded.empty()) OPENSSL_cleanse(decoded.data(), decoded.size());
  return true;
}

inline bool password_key(std::string_view password, std::string_view salt, secret_key& key, bool allow_empty = false)
{
  return (allow_empty || !password.empty()) && salt.size() == salt_size
    && EVP_PBE_scrypt(password.data(), password.size(),
      reinterpret_cast<const unsigned char*>(salt.data()), salt.size(),
      32768, 8, 1, 64ULL * 1024 * 1024, key.data.data(), key.data.size()) == 1;
}

// Salt is random for each backup. The complete mnemonic payload is
// salt | CPA1 frame, with timestamp and address flags authenticated in context.
inline bool seal_seed(std::string_view seed, std::string_view password, std::string_view context, std::string& output)
{
  std::string salt(salt_size, '\0'), frame;
  secret_key key;
  if (RAND_bytes(reinterpret_cast<unsigned char*>(salt.data()), salt_size) != 1
      || !password_key(password, salt, key)
      || !seal(seed, bytes(key.data), purpose::seed_backup, frame, context))
    return false;
  output = salt + frame;
  return true;
}

inline bool open_seed(std::string_view encrypted, std::string_view password, std::string_view context, std::string& output)
{
  if (encrypted.size() < salt_size + overhead || !has_frame(encrypted.substr(salt_size)))
    return false;
  secret_key key;
  return password_key(password, encrypted.substr(0, salt_size), key)
    && open(encrypted.substr(salt_size), bytes(key.data), purpose::seed_backup, output, context);
}

// Archive records use independently authenticated CPA1 chunks. The record index
// and length are bound to the encrypted wallet header; an authenticated empty
// terminal record is mandatory. Chunks may not be reordered, spliced or truncated.
inline constexpr size_t archive_chunk_size = 1024 * 1024;
inline std::string archive_record_context(std::string_view header, uint64_t index, uint32_t length)
{
  std::string result(header);
  for (unsigned i = 0; i < 8; ++i) result.push_back(static_cast<char>(index >> (8 * i)));
  for (unsigned i = 0; i < 4; ++i) result.push_back(static_cast<char>(length >> (8 * i)));
  return result;
}

inline bool seal_archive(std::string_view plaintext, std::string_view material,
                         std::string_view header, std::ostream& out)
{
  uint64_t index = 0;
  do
  {
    const uint32_t size = static_cast<uint32_t>(plaintext.size() < archive_chunk_size ? plaintext.size() : archive_chunk_size);
    const auto context = archive_record_context(header, index, size);
    std::string frame;
    if (!seal(plaintext.substr(0, size), material, purpose::wallet_body, frame, context)) return false;
    out.write(context.data() + context.size() - 4, 4);
    out.write(frame.data(), static_cast<std::streamsize>(frame.size()));
    if (!out) return false;
    if (!size) return true;
    plaintext.remove_prefix(size);
    if (index == std::numeric_limits<uint64_t>::max()) return false;
    ++index;
  } while (true);
}

inline bool open_archive(std::istream& in, std::string_view material,
                         std::string_view header, std::string& output)
{
  uint64_t index = 0;
  std::string decoded;
  struct wipe_on_exit { std::string& s; ~wipe_on_exit() { if (!s.empty()) OPENSSL_cleanse(s.data(), s.size()); } } wipe{decoded};
  for (;;)
  {
    unsigned char length[4]{};
    if (!in.read(reinterpret_cast<char*>(length), sizeof(length))) return false;
    uint32_t size = 0;
    for (unsigned i = 0; i < 4; ++i) size |= static_cast<uint32_t>(length[i]) << (8 * i);
    if (size > archive_chunk_size) return false;
    std::string frame(size + overhead, '\0'), chunk;
    wipe_on_exit wipe_chunk{chunk};
    if (!in.read(frame.data(), static_cast<std::streamsize>(frame.size())) ||
        !open(frame, material, purpose::wallet_body, chunk, archive_record_context(header, index, size)) || chunk.size() != size)
      return false;
    if (!size)
    {
      if (in.peek() != std::char_traits<char>::eof() || in.bad()) return false;
      output.swap(decoded);
      return true;
    }
    if (size > decoded.max_size() - decoded.size() || index == std::numeric_limits<uint64_t>::max()) return false;
    decoded.append(chunk);
    ++index;
  }
}

}

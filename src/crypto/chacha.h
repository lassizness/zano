// Copyright (c) 2018-2025 Zano Project
// Copyright (c) 2012-2013 The Cryptonote developers
// Distributed under the MIT/X11 software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#pragma once

#include <stdint.h>
#include <stddef.h>

#define CHACHA_KEY_SIZE 32
#define CHACHA_IV_SIZE 8

#if defined(__cplusplus)
#include <memory.h>
namespace crypto
{
  // all C function share the same space of names regardless of 'namespace', but here we put it into crypto just for convenience -- sowle
  extern "C"
  {
    #include "keccak.h"
  }
}
#include "hash.h"
#include "string_tools.h"
#include "crypto.h"

namespace crypto
{
  extern "C"
  {
#endif
    void chacha(int rounds_count, const void* data, size_t length, const uint8_t* key, const uint8_t* iv, char* cipher);
    void chacha_with_counter(uint64_t block_counter, int rounds_count, const void* data, size_t length, const uint8_t* key, const uint8_t* iv, char* cipher);
#if defined(__cplusplus)
  }

#pragma pack(push, 1)
  struct chacha_key
  {
    uint8_t data[CHACHA_KEY_SIZE];

    ~chacha_key()
    {
      crypto::wipe(data);
    }
  };

  union chacha_iv
  {
    uint8_t  data[CHACHA_IV_SIZE];
    uint64_t u64;

    inline chacha_iv& operator++()
    {
      ++u64;
      return *this;
    }

    static_assert(sizeof data == sizeof u64);
  };
#pragma pack(pop)

  static_assert(sizeof(chacha_key) == CHACHA_KEY_SIZE && sizeof(chacha_iv) == CHACHA_IV_SIZE, "Invalid structure size");
  static_assert(sizeof(chacha_key) == sizeof(hash), "crypto::hash and crypto::chacha_key size missmatch");

  inline void chacha20(const void* data, std::size_t length, const chacha_key& key, const chacha_iv& iv, void* cipher)
  {
    chacha(20, data, length, reinterpret_cast<const uint8_t*>(&key), reinterpret_cast<const uint8_t*>(&iv), reinterpret_cast<char*>(cipher));
  }

  inline void chacha20(uint64_t block_counter, const void* data, std::size_t length, const chacha_key& key, const chacha_iv& iv, void* cipher)
  {
    chacha_with_counter(block_counter, 20, data, length, reinterpret_cast<const uint8_t*>(&key), reinterpret_cast<const uint8_t*>(&iv), reinterpret_cast<char*>(cipher));
  }

  inline void chacha_generate_key_and_iv(const char(&hdss)[32], const void* p_data, size_t data_size, uint64_t index, chacha_key& key, chacha_iv& iv)
  {
    std::string buff;
    epee::string_tools::append_pod_to_strbuff(hdss, buff);
    buff.append(reinterpret_cast<const char*>(p_data), data_size);
    epee::string_tools::append_pod_to_strbuff(index, buff);

    struct {
      chacha_key key;
      chacha_iv iv;
    } hash_result;
    
    static_assert(sizeof hash_result == sizeof(chacha_key) + sizeof(chacha_iv), "size missmatch");
    
    keccak((uint8_t*)buff.data(), (int)buff.size(), (uint8_t*)&hash_result, (int)(sizeof hash_result));

    key = hash_result.key;
    iv = hash_result.iv;
  }

  inline void chacha_generate_key(const char(&hdss)[32], const void* p_data, size_t data_size, uint64_t index, chacha_key& key)
  {
    chacha_iv iv_dummy{};
    chacha_generate_key_and_iv(hdss, p_data, data_size, index, key, iv_dummy);
  }

  inline std::string chacha20(const chacha_key& key, const chacha_iv& iv, const std::string& source_str)
  {
    std::string result(source_str.size(), '\0');
    chacha20(source_str.data(), source_str.size(), key, iv, result.data());
    return result;
  }

  inline void chacha20_inplace(const chacha_key& key, const chacha_iv& iv, std::string& str)
  {
    chacha20(str.data(), str.size(), key, iv, str.data());
  }

  template<typename T>
  inline void chacha20_pod_inplace(const chacha_key& key, const chacha_iv& iv, T& pod_object)
  {
    static_assert(std::is_trivially_copyable_v<T>, "Type must be trivially copyable (POD)");
    chacha20(&pod_object, sizeof pod_object, key, iv, &pod_object);
  }


} // namespace crypto

#endif // #if defined(__cplusplus)

// Copyright (c) 2014-2026 Zano Project
// Distributed under the MIT/X11 software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#pragma once
#include <cstdint>
#include <string>
#include "crypto/native_aead.h"
#include "wallet/view_iface.h"
#include "file_io_utils.h"

namespace tools
{
  inline std::string config_context(uint64_t signature)
  {
    std::string context;
    for (unsigned i = 0; i < 8; ++i) context.push_back(static_cast<char>(signature >> (8 * i)));
    return context;
  }

  // Random salt | CPA1 frame. File type is authenticated as associated data.
  inline std::string load_encrypted_file(const std::string& path, const std::string& password, std::string& body, uint64_t signature)
  {
    namespace aead = crypto::native_aead;
    std::string data;
    if (!epee::file_io_utils::load_file_to_string(path, data)) return API_RETURN_CODE_NOT_FOUND;
    if (data.size() < aead::salt_size + aead::overhead || !aead::has_frame(std::string_view(data).substr(aead::salt_size)))
      return API_RETURN_CODE_INVALID_FILE;
    aead::secret_key key;
    if (!aead::password_key(password, std::string_view(data).substr(0, aead::salt_size), key, true) ||
        !aead::open(std::string_view(data).substr(aead::salt_size), aead::bytes(key.data), aead::purpose::app_config, body, config_context(signature)))
      return API_RETURN_CODE_WRONG_PASSWORD;
    return API_RETURN_CODE_OK;
  }

  inline std::string store_encrypted_file(const std::string& path, const std::string& password, const std::string& body, uint64_t signature)
  {
    namespace aead = crypto::native_aead;
    std::string salt(aead::salt_size, '\0'), frame;
    aead::secret_key key;
    if (RAND_bytes(reinterpret_cast<unsigned char*>(salt.data()), aead::salt_size) != 1 ||
        !aead::password_key(password, salt, key, true) ||
        !aead::seal(body, aead::bytes(key.data), aead::purpose::app_config, frame, config_context(signature)))
      return API_RETURN_CODE_FAIL;
    return epee::file_io_utils::save_string_to_file(path, salt + frame) ? API_RETURN_CODE_OK : API_RETURN_CODE_FAIL;
  }
}

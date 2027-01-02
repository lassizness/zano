// CryptoPlatform proof-anchor envelope, version 1. No application data on-chain.
#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstddef>
#include <string>
#include <string_view>

namespace currency::proof_anchor_codec
{
  using root_type = std::array<uint8_t, 32>;
  constexpr std::string_view magic = "CPPA";
  constexpr uint8_t version = 1;
  constexpr size_t envelope_size = magic.size() + 1 + root_type{}.size();
  enum class status { absent, malformed, present };

  inline bool nonzero(const root_type& root)
  {
    return std::any_of(root.begin(), root.end(), [](uint8_t b) { return b != 0; });
  }

  inline status decode(std::string_view bytes, root_type& root)
  {
    root.fill(0);
    if (bytes.substr(0, magic.size()) != magic)
      return status::absent;
    if (bytes.size() != envelope_size || static_cast<uint8_t>(bytes[magic.size()]) != version)
      return status::malformed;
    for (size_t i = 0; i < root.size(); ++i)
      root[i] = static_cast<uint8_t>(bytes[magic.size() + 1 + i]);
    return nonzero(root) ? status::present : status::malformed;
  }

  inline bool encode(const root_type& root, std::string& bytes)
  {
    bytes.clear();
    if (!nonzero(root))
      return false;
    bytes.assign(magic.data(), magic.size());
    bytes.push_back(static_cast<char>(version));
    bytes.append(reinterpret_cast<const char*>(root.data()), root.size());
    return true;
  }

  inline int hex_digit(char c)
  {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
  }

  inline bool from_hex(std::string_view hex, root_type& root)
  {
    root.fill(0);
    if (hex.size() != 2 * root.size())
      return false;
    root_type parsed{};
    for (size_t i = 0; i < parsed.size(); ++i)
    {
      const int high = hex_digit(hex[2 * i]);
      const int low = hex_digit(hex[2 * i + 1]);
      if (high < 0 || low < 0)
        return false;
      parsed[i] = static_cast<uint8_t>(high * 16 + low);
    }
    if (!nonzero(parsed))
      return false;
    root = parsed;
    return true;
  }

  inline std::string to_hex(const root_type& root)
  {
    constexpr char digits[] = "0123456789abcdef";
    std::string hex;
    hex.reserve(root.size() * 2);
    for (uint8_t b : root)
    {
      hex.push_back(digits[b >> 4]);
      hex.push_back(digits[b & 15]);
    }
    return hex;
  }
}

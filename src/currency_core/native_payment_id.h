#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace currency::native_payment_id
{
  inline constexpr std::size_t wire_size = sizeof(uint64_t);

  // Empty represents no payment ID. Nonempty IDs use exactly eight bytes
  // (little-endian), and zero is reserved for "no payment ID".
  inline bool decode(std::string_view bytes, uint64_t& value)
  {
    value = 0;
    if (bytes.empty())
      return true;
    if (bytes.size() != wire_size)
      return false;
    for (std::size_t i = 0; i < wire_size; ++i)
      value |= static_cast<uint64_t>(static_cast<unsigned char>(bytes[i])) << (8 * i);
    return value != 0;
  }

  inline std::string encode(uint64_t value)
  {
    if (value == 0)
      return {};
    std::string bytes(wire_size, '\0');
    for (std::size_t i = 0; i < wire_size; ++i)
      bytes[i] = static_cast<char>((value >> (8 * i)) & 0xff);
    return bytes;
  }

  inline bool valid(std::string_view bytes)
  {
    uint64_t value = 0;
    return decode(bytes, value);
  }
}

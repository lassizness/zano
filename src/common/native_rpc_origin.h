#pragma once
#include <cstddef>
#include <string_view>

namespace native_rpc
{
// Direct services and CLI clients do not send Origin. No browser origin,
// including the former third-party extension or 'null', is authorized.
inline bool is_origin_header(std::string_view name)
{
  constexpr std::string_view expected = "origin";
  if (name.size() != expected.size()) return false;
  for (size_t i = 0; i < name.size(); ++i)
  {
    char c = name[i];
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    if (c != expected[i]) return false;
  }
  return true;
}
template<class Headers> bool server_to_server_origin(const Headers& headers)
{
  for (const auto& entry : headers)
    if (is_origin_header(entry.first)) return false;
  return true;
}
}

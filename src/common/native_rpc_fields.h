#pragma once
#include <initializer_list>
#include <stdexcept>
#include <string_view>

namespace native_rpc
{
// Reject unknown names before the permissive KV serializer can discard them.
// Throw (rather than return false) so a malformed nested object also aborts
// its enclosing request instead of being silently dropped by array loading.
template<class Storage>
void require_fields(Storage& storage, typename Storage::hsection section,
                    std::initializer_list<std::string_view> allowed)
{
  bool valid = true;
  const bool enumerated = storage.enum_entries(section, [&](const auto& name, const auto&)
  {
    for (const auto field : allowed)
      if (std::string_view(name) == field) return true;
    valid = false;
    return false;
  });
  if (!enumerated || !valid)
    throw std::runtime_error("Unknown field in native RPC request");
}
}

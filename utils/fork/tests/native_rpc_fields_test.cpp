#include "../../../src/common/native_rpc_fields.h"
#include <cassert>
#include <string>
#include <vector>

struct test_storage
{
  using hsection = const std::vector<std::string>*;
  template<class Visitor> bool enum_entries(hsection section, Visitor visitor)
  {
    if (!section) return false;
    for (const auto& name : *section)
      if (!visitor(name, 0)) return false;
    return true;
  }
};

int main()
{
  test_storage storage;
  const std::vector<std::string> valid{"heights", "count"};
  native_rpc::require_fields(storage, &valid, {"heights", "count"});
  for (const std::string field : {"input_amount", "global_offsets", "ring_size", "unlock_time", "payment_id", "stake_unlock_time"})
  {
    auto invalid = valid;
    invalid.push_back(field);
    bool rejected = false;
    try { native_rpc::require_fields(storage, &invalid, {"heights", "count"}); }
    catch (const std::runtime_error&) { rejected = true; }
    assert(rejected);
  }
  bool rejected = false;
  try { native_rpc::require_fields(storage, nullptr, {"heights"}); }
  catch (const std::runtime_error&) { rejected = true; }
  assert(rejected);
}

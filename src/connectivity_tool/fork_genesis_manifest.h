#pragma once

#include <cstdint>
#include <istream>
#include <limits>
#include <set>
#include <string>
#include <vector>

namespace fork_genesis
{
  struct allocation
  {
    uint64_t amount;
    std::string address;
  };

  // Canonical positive decimal atomic units. No floating point or coercion.
  inline bool parse_amount(const std::string& value, uint64_t& result)
  {
    if (value.empty() || value.front() == '0' || value.size() > 20)
      return false;
    uint64_t amount = 0;
    for (char c : value)
    {
      if (c < '0' || c > '9')
        return false;
      const uint64_t digit = static_cast<uint64_t>(c - '0');
      if (amount > (std::numeric_limits<uint64_t>::max() - digit) / 10)
        return false;
      amount = amount * 10 + digit;
    }
    result = amount;
    return true;
  }

  // Strict experimental manifest: amount_atomic<TAB>address, one output per line.
  // Address decoding and ownership are the caller's responsibility.
  // On error the caller's existing output vector is untouched.
  inline bool read_manifest(std::istream& input, uint64_t expected_total,
                            size_t max_outputs, std::vector<allocation>& result,
                            std::string& error)
  {
    std::vector<allocation> entries;
    std::set<std::string> seen;
    uint64_t total = 0;
    std::string line;
    size_t nr = 0;
    error.clear();
    while (std::getline(input, line))
    {
      ++nr;
      if (!line.empty() && line.back() == '\r')
        line.pop_back();
      auto fail = [&](const char* reason) {
        error = "line " + std::to_string(nr) + ": " + reason;
        return false;
      };
      if (entries.size() >= max_outputs)
        return fail("too many outputs");
      const auto tab = line.find('\t');
      if (line.size() > 256 || tab == std::string::npos ||
          line.find('\t', tab + 1) != std::string::npos)
        return fail("expected amount_atomic<TAB>address");
      uint64_t amount = 0;
      if (!parse_amount(line.substr(0, tab), amount))
        return fail("invalid atomic amount");
      std::string address = line.substr(tab + 1);
      if (address.empty() || address.size() > 200 ||
          address.find_first_not_of("123456789ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz") != std::string::npos)
        return fail("invalid address characters");
      if (!seen.insert(address).second)
        return fail("duplicate address");
      if (total > expected_total || amount > expected_total - total)
        return fail("sum exceeds expected total");
      total += amount;
      entries.push_back({amount, address});
    }
    if (input.bad() || !input.eof())
    {
      error = "manifest read failed";
      return false;
    }
    if (entries.empty() || total != expected_total)
    {
      error = "manifest is empty or total does not match expected total";
      return false;
    }
    result.swap(entries);
    return true;
  }
}

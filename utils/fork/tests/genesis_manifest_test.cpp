#include "../../../src/connectivity_tool/fork_genesis_manifest.h"
#include <iostream>
#include <sstream>
#include <stdexcept>

#define REQUIRE(x) do { if (!(x)) throw std::runtime_error(#x); } while (false)

int main()
{
  using namespace fork_genesis;
  uint64_t amount = 0;
  REQUIRE(parse_amount("18446744073709551615", amount));
  REQUIRE(amount == UINT64_MAX);
  REQUIRE(parse_amount("10000000000000000000", amount));
  REQUIRE(amount == 10000000000000000000ULL);
  REQUIRE(parse_amount("9007199254740993", amount));
  REQUIRE(amount == 9007199254740993ULL);
  for (const char* bad : {"", "0", "00", "01", "-1", "+1", "1.5", "1e3",
                         " 1", "1 ", "18446744073709551616", "999999999999999999999"})
    REQUIRE(!parse_amount(bad, amount));

  std::vector<allocation> entries;
  std::string err;
  auto read = [&](const std::string& input, uint64_t total, size_t max = 10) {
    std::istringstream stream(input);
    return read_manifest(stream, total, max, entries, err);
  };
  REQUIRE(read("1000000000000000000\tAbc\n9000000000000000000\tDef\n",
               10000000000000000000ULL));
  REQUIRE(entries.size() == 2);
  REQUIRE(entries[0].amount == 1000000000000000000ULL);
  REQUIRE(entries[1].amount == 9000000000000000000ULL);
  REQUIRE(read("50000000000000\tAbc\n450000000000000\tDef\n", 500000000000000ULL));
  REQUIRE(entries.size() == 2);
  REQUIRE(entries[0].amount == 50000000000000ULL);
  REQUIRE(entries[1].amount == 450000000000000ULL);
  REQUIRE(read("1\tAbc\r\n2\tDef", 3));
  REQUIRE(entries.size() == 2 && entries[1].amount == 2);
  for (const char* bad : {"", "\n", "0\tAbc", "-1\tAbc", "3 Abc", "3\t",
                         "3\tAbc\tDef", "1\tAbc\n2\tAbc", "3\tAb0",
                         "3\tAbc\n\n", "3\tAbc ", "2\tAbc", "4\tAbc"})
  {
    REQUIRE(!read(bad, 3));
    REQUIRE(!err.empty());
    REQUIRE(entries.size() == 2 && entries[1].amount == 2);
  }
  REQUIRE(!read("1\tAbc\n2\tDef", 3, 1));
  REQUIRE(!read("18446744073709551615\tAbc\n1\tDef", UINT64_MAX));
  REQUIRE(read("18446744073709551615\tAbc", UINT64_MAX));
  REQUIRE(entries[0].amount == UINT64_MAX);
  std::cout << "fork genesis manifest tests passed\n";
}

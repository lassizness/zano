#include "../../../src/currency_core/currency_format_utils.h"
#include <cassert>
using namespace currency;

int main()
{
  const wide_difficulty_type split_pos = 400000, split_pow = 4000;
  auto score = [&](const difficulties& a, const difficulties& b)
  {
    return get_a_to_b_relative_cumulative_difficulty_native(split_pos, split_pow, a, b);
  };
  const difficulties main{400000, 4000};
  assert(score(main, main) > 0);
  for (uint64_t pos : {100000, 200000, 400000, 800000, 1600000})
    for (uint64_t pow : {1000, 2000, 4000, 8000, 16000})
    {
      const difficulties alt{pos, pow};
      const auto a = score(alt, main), b = score(main, alt);
      if (pos > 400000 && pow > 4000) assert(a > b);
      if (pos < 400000 && pow < 4000) assert(a < b);
      if (pos == 400000 && pow == 4000) assert(a == b);
    }
  // The actual fork-choice implementation substitutes starter difficulty
  // for branches with no blocks of one consensus type.
  const difficulties pow_only{0, 8000}, pos_only{800000, 0};
  assert(score(pow_only, pos_only) > 0);
  assert(score(pos_only, pow_only) > 0);
}

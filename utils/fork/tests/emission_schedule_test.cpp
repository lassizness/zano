#include "../experiments/emission_schedule.h"

#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <limits>

namespace
{
using namespace fork_emission_experiment;

void expect(bool condition, const char* message)
{
  if (!condition)
  {
    std::cerr << "FAIL: " << message << '\n';
    std::exit(EXIT_FAILURE);
  }
}

static_assert(scheduled_base_reward(0) == 0, "genesis excluded");
static_assert(scheduled_base_reward(1) == 12'000'000'000'000ULL);
static_assert(scheduled_base_reward(131'400) == 12'000'000'000'000ULL);
static_assert(scheduled_base_reward(131'401) == 6'000'000'000'000ULL);
static_assert(scheduled_base_reward(262'800) == 6'000'000'000'000ULL);
static_assert(scheduled_base_reward(262'801) == 3'000'000'000'000ULL);
static_assert(scheduled_base_reward(394'200) == 3'000'000'000'000ULL);
static_assert(scheduled_base_reward(394'201) == 1'500'000'000'000ULL);
static_assert(scheduled_base_reward(525'600) == 1'500'000'000'000ULL);
static_assert(scheduled_base_reward(525'601) == 1'000'000'000'000ULL);
static_assert(scheduled_base_reward(std::numeric_limits<height_type>::max()) ==
              1'000'000'000'000ULL);

void test_first_two_years()
{
  // Atomic sum remains within uint64 over this test interval. The chain-wide
  // production sum beyond the interval needs checked wide arithmetic.
  amount minted = 0;
  amount previous = initial_reward;
  for (height_type height = 1; height <= 1'051'200; ++height)
  {
    const auto reward = scheduled_base_reward(height);
    expect(reward >= tail_reward && reward <= previous, "bounded non-increasing reward");
    expect(minted <= std::numeric_limits<amount>::max() - reward, "atomic sum range");
    minted += reward;
    previous = reward;
    if (height == 525'600)
      expect(minted == 2'956'500'000'000'000'000ULL, "first year gross post-genesis mint");
  }
  expect(minted == 3'482'100'000'000'000'000ULL, "second year gross cumulative mint");
}

void test_long_horizon_model_only()
{
  // Exact half-coin units for this profile, used only in this test model.
  // This is not a substitute for checking atomic uint128 chain accounting.
  constexpr height_type last = 20 * 525'600;
  std::uint64_t half_coins = 20'000'000; // 10M genesis
  for (height_type h = 1; h <= last; ++h)
  {
    const auto reward = scheduled_base_reward(h);
    expect(reward % (atomic_units_per_coin / 2) == 0, "exact half coin");
    half_coins += reward / (atomic_units_per_coin / 2);
    if (h == 5 * 525'600)
      expect(half_coins == 30'117'800, "year five gross supply");
    if (h == 10 * 525'600)
      expect(half_coins == 35'373'800, "year ten gross supply");
  }
  expect(half_coins == 45'885'800, "year twenty gross supply");
  expect(half_coins / 2 > std::numeric_limits<amount>::max() / atomic_units_per_coin,
         "aggregate gross supply exceeds uint64 atomic range");
}
}

int main()
{
  test_first_two_years();
  test_long_horizon_model_only();
  std::cout << "Emission candidate: all tests passed\n";
}

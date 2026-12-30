#include "../../../src/currency_core/fork_emission.h"

#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <limits>

using namespace fork_emission;

static_assert(scheduled_base_reward(0) == 500'000'000'000'000ULL);
static_assert(scheduled_base_reward(1) == 400'000'000ULL);
static_assert(scheduled_base_reward(525'600) == 400'000'000ULL);
static_assert(scheduled_base_reward(525'601) == 200'000'000ULL);
static_assert(scheduled_base_reward(1'051'200) == 200'000'000ULL);
static_assert(scheduled_base_reward(1'051'201) == 100'000'000ULL);
static_assert(scheduled_base_reward(std::numeric_limits<height_type>::max()) == tail_reward);

void expect(bool condition, const char* message)
{
  if (!condition)
  {
    std::cerr << "FAIL: " << message << '\n';
    std::exit(EXIT_FAILURE);
  }
}

int main()
{
  amount gross = premine;
  amount previous = initial_reward;
  for (height_type h = 1; h <= 20 * blocks_per_epoch; ++h)
  {
    const auto reward = scheduled_base_reward(h);
    expect(reward >= tail_reward && reward <= previous, "bounded non-increasing reward");
    expect(gross <= std::numeric_limits<amount>::max() - reward, "atomic sum range");
    gross += reward;
    previous = reward;
    if (h == blocks_per_epoch)
      expect(gross == 7'102'400ULL * atomic_units_per_coin, "epoch 1 supply");
    if (h == 2 * blocks_per_epoch)
      expect(gross == 8'153'600ULL * atomic_units_per_coin, "epoch 2 supply");
    if (h == 5 * blocks_per_epoch)
      expect(gross == 9'730'400ULL * atomic_units_per_coin, "epoch 5 supply");
    if (h == 10 * blocks_per_epoch)
      expect(gross == 12'358'400ULL * atomic_units_per_coin, "epoch 10 supply");
  }
  expect(gross == 17'614'400ULL * atomic_units_per_coin, "epoch 20 supply");
  std::cout << "Devnet v2 emission: all tests passed\n";
}

#include <cstdint>
#include "../../../src/currency_core/currency_config.h"
#include "../../../src/currency_core/fork_emission.h"
#ifdef FORK_DEVNET
static_assert(CURRENCY_DISPLAY_DECIMAL_POINT == 8);
static_assert(COIN == fork_emission::atomic_units_per_coin);
static_assert(PREMINE_AMOUNT == fork_emission::premine);
static_assert(TX_DEFAULT_FEE == COIN / 100);
static_assert(TX_MINIMUM_FEE == COIN / 100);
static_assert(BASE_REWARD_DUST_THRESHOLD == 100);
static_assert(CURRENCY_GATEWAY_ADDRESS_REGISTRATION_FEE == 100 * COIN);
static_assert(P2P_DEFAULT_PORT == 25221 && RPC_DEFAULT_PORT == 25222);
static_assert(CURRENCY_PUBLIC_ADDRESS_BASE58_PREFIX == 0x5e00);
#else
static_assert(CURRENCY_DISPLAY_DECIMAL_POINT == 12);
static_assert(COIN == 1000000000000ULL);
static_assert(PREMINE_AMOUNT == 17517203000000000000ULL);
static_assert(CURRENCY_BLOCK_REWARD == COIN);
#endif
int main() {}

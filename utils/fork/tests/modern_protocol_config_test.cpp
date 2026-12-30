// Standalone check of the actual fork configuration. No core dependencies.
#include <cstdint>
#include "../../../src/currency_core/currency_config.h"

#ifndef FORK_DEVNET
#error Compile with -DFORK_DEVNET and the generated devnet header
#endif

static_assert(ZANO_HARDFORK_01_AFTER_HEIGHT == 0);
static_assert(ZANO_HARDFORK_02_AFTER_HEIGHT == 0);
static_assert(ZANO_HARDFORK_03_AFTER_HEIGHT == 0);
static_assert(ZANO_HARDFORK_04_AFTER_HEIGHT == 0);
static_assert(ZANO_HARDFORK_05_AFTER_HEIGHT == 0);
static_assert(ZANO_HARDFORK_06_AFTER_HEIGHT == 0);
static_assert(ZANO_HARDFORK_07_AFTER_HEIGHT == 0);
static_assert(ZANO_ACTIVE_HARDFORKS_TOTAL - 1 == ZANO_HARDFORK_07);
static_assert(CURRENT_TRANSACTION_VERSION == TRANSACTION_VERSION_POST_HF6);
static_assert(CURRENT_BLOCK_MAJOR_VERSION == 3);
static_assert(CURRENCY_GENESIS_NONCE != 0x43504445564e4554ULL);
static_assert(PREMINE_AMOUNT == 10000000000000000000ULL);
static_assert(COIN == 1000000000000ULL && CURRENCY_BLOCK_REWARD == COIN);
static_assert(CURRENCY_HF4_MANDATORY_DECOY_SET_SIZE == 15);
static_assert(DIFFICULTY_POS_STARTER > 0 && POS_START_HEIGHT == 0);
static_assert(P2P_DEFAULT_PORT == 25221 && RPC_DEFAULT_PORT == 25222 && STRATUM_DEFAULT_PORT == 25223);

int main() { return 0; }

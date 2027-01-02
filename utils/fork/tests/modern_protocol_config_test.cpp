// Standalone check of the actual fork configuration. No core dependencies.
#include <cstdint>
#include <string_view>
#include "../../../src/currency_core/currency_config.h"

#ifndef FORK_DEVNET
#error Compile with -DFORK_DEVNET and the generated devnet header
#endif

// Fixed native wire and persistent archive expectations.
static_assert(CURRENT_TRANSACTION_VERSION == 1);
static_assert(CURRENT_BLOCK_MAJOR_VERSION == 1);
static_assert(CURRENCY_GENESIS_NONCE == 0x43504445564e5631ULL);
static_assert(PREMINE_AMOUNT == 10000000000000000000ULL);
static_assert(COIN == 1000000000000ULL && CURRENCY_BLOCK_REWARD == COIN);
static_assert(CURRENCY_NATIVE_MIN_DECOYS == 15);
static_assert(DIFFICULTY_POS_STARTER > 0);
static_assert(P2P_DEFAULT_PORT == 25321 && RPC_DEFAULT_PORT == 25322 && STRATUM_DEFAULT_PORT == 25323);

static_assert(CURRENCY_FORMATION_VERSION == 114);
static_assert(BLOCKCHAIN_STORAGE_MAJOR_COMPATIBILITY_VERSION == 129);
static_assert(BLOCKCHAIN_STORAGE_MINOR_COMPATIBILITY_VERSION == 3);
static_assert(CURRENT_MEMPOOL_ARCHIVE_VER == 148);
static_assert(std::string_view(CURRENCY_BLOCKCHAINDATA_FOLDERNAME) == "forknative-blockchain_lmdb_v4");
static_assert(std::string_view(CURRENCY_POOLDATA_FOLDERNAME) == "forknative-poolstate_lmdb_v1");

static_assert(WALLET_FILE_SERIALIZATION_VERSION == 180);

int main() { return 0; }

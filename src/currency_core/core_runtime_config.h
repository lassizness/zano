// Copyright (c) 2014-2024 Zano Project
// Copyright (c) 2014-2018 The Louisdor Project
// Copyright (c) 2012-2013 The Boolberry developers
// Distributed under the MIT/X11 software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#pragma once 
#include "boost/serialization/array.hpp"
#include "misc_language.h"
#include "string_tools.h"

namespace currency
{
  // Transitional distinction: the existing configured genesis is still bare.
  // No activation heights or historical epochs exist in runtime configuration.
  inline constexpr bool is_ordinary_block_height(uint64_t height) { return height != 0; }

  // Remove with the old transaction wire format, not a feature selector.
  inline constexpr size_t compatibility_wire_marker(uint64_t height)
  {
    return is_ordinary_block_height(height) ? ZANO_HARDFORK_07 : 0;
  }

  typedef uint64_t (*core_time_func_t)();

  struct core_runtime_config
  {
    uint64_t min_coinstake_age;
    uint64_t pos_minimum_heigh; //height
    uint64_t tx_pool_min_fee;
    uint64_t tx_default_fee;
    uint64_t max_alt_blocks;
    crypto::public_key alias_validation_pubkey;
    core_time_func_t get_core_time;
    uint64_t hf4_minimum_mixins;
    wide_difficulty_type max_pos_difficulty;

    int minimum_peer_build = 600;



    static uint64_t _default_core_time_function()
    {
      return time(NULL);
    }
  };

  inline core_runtime_config get_default_core_runtime_config()
  {
    core_runtime_config pc{};
    pc.min_coinstake_age = POS_MINIMUM_COINSTAKE_AGE;
    pc.pos_minimum_heigh = POS_START_HEIGHT;
    pc.tx_pool_min_fee = TX_MINIMUM_FEE;
    pc.tx_default_fee = TX_DEFAULT_FEE;
    pc.max_alt_blocks = CURRENCY_ALT_BLOCK_MAX_COUNT;
    pc.hf4_minimum_mixins = CURRENCY_HF4_MANDATORY_DECOY_SET_SIZE;
    pc.max_pos_difficulty = wide_difficulty_type(POS_MAX_DIFFICULTY_ALLOWED);
    

    pc.get_core_time = &core_runtime_config::_default_core_time_function;
    bool r = epee::string_tools::hex_to_pod(ALIAS_SHORT_NAMES_VALIDATION_PUB_KEY, pc.alias_validation_pubkey);
    CHECK_AND_ASSERT_THROW_MES(r, "failed to parse alias_validation_pub_key");
    return pc;
  }
}

// Copyright (c) 2019 Zano Project
// Distributed under the MIT/X11 software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#include "chaingen.h"
#include "hard_fork_1.h"
#include "pos_block_builder.h"
//#include "tx_builder.h"
//#include "random_helper.h"

using namespace currency;

hard_fork_1_base_test::hard_fork_1_base_test(size_t hardfork_height)
  : m_hardfork_height(hardfork_height)
{
  m_hardforks.m_height_the_hardfork_n_active_after[1] = 1440;
  m_hardforks.m_height_the_hardfork_n_active_after[2] = 1800;
  m_hardforks.m_height_the_hardfork_n_active_after[3] = 1801;
  m_hardforks.m_height_the_hardfork_n_active_after[4] = 50000000000;
  REGISTER_CALLBACK_METHOD(hard_fork_1_base_test, configure_core);
}

bool hard_fork_1_base_test::configure_core(currency::core& c, size_t ev_index, const std::vector<test_event_entry>& events)
{
  currency::core_runtime_config pc = c.get_blockchain_storage().get_core_runtime_config();
  pc.min_coinstake_age = TESTS_POS_CONFIG_MIN_COINSTAKE_AGE;
  pc.pos_minimum_heigh = TESTS_POS_CONFIG_POS_MINIMUM_HEIGH;
  pc.hard_forks.set_hardfork_height(1, m_hardfork_height);
  c.get_blockchain_storage().set_core_runtime_config(pc);
  return true;
}

//------------------------------------------------------------------------------

hard_fork_1_chain_switch_pow_only::hard_fork_1_chain_switch_pow_only()
  : hard_fork_1_base_test(13)
{
}

bool hard_fork_1_chain_switch_pow_only::generate(std::vector<test_event_entry>& events) const
{
  // Test idea: make sure chain switches without PoS before and after hardfork

  //bool r = false;
  GENERATE_ACCOUNT(miner_acc);
  GENERATE_ACCOUNT(alice_acc);
  MAKE_GENESIS_BLOCK(events, blk_0, miner_acc, test_core_time::get_time());
  generator.set_hardfork_height(1, m_hardfork_height);
  DO_CALLBACK(events, "configure_core");
  REWIND_BLOCKS_N_WITH_TIME(events, blk_0r, blk_0, miner_acc, CURRENCY_MINED_MONEY_UNLOCK_WINDOW);

  //
  // before hardfork 1
  //

  MAKE_NEXT_BLOCK(events, blk_1, blk_0r, miner_acc);
  MAKE_NEXT_BLOCK(events, blk_1a, blk_0r, miner_acc);
  MAKE_NEXT_BLOCK(events, blk_2a, blk_1a, miner_acc);

  // make sure switch happened
  DO_CALLBACK_PARAMS(events, "check_top_block", params_top_block(blk_2a));

  MAKE_NEXT_BLOCK(events, blk_3a, blk_2a, miner_acc); // hardfork should happen here
  MAKE_NEXT_BLOCK(events, blk_4a, blk_3a, miner_acc);
  // make sure hardfork went okay
  CHECK_AND_ASSERT_MES(blk_3a.major_version != HF1_BLOCK_MAJOR_VERSION && blk_4a.major_version == HF1_BLOCK_MAJOR_VERSION, false, "hardfork did not happen as expected");
  DO_CALLBACK_PARAMS(events, "check_hardfork_active", static_cast<size_t>(1));

  //
  // after hardfork 1
  //

  MAKE_NEXT_BLOCK(events, blk_5a, blk_4a, miner_acc);
  MAKE_NEXT_BLOCK(events, blk_5b, blk_4a, miner_acc); // alternative chain B
  // switch chains
  MAKE_NEXT_BLOCK(events, blk_6b, blk_5b, miner_acc);
  MAKE_NEXT_BLOCK(events, blk_7b, blk_6b, miner_acc);

  // make sure switch happened
  DO_CALLBACK_PARAMS(events, "check_top_block", params_top_block(blk_7b));

  return true;
}


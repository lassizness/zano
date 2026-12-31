// Copyright (c) 2014-2018 Zano Project
// Copyright (c) 2014-2018 The Louisdor Project
// Copyright (c) 2012-2013 The Boolberry developers
// Distributed under the MIT/X11 software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#include "chaingen.h"
#include "get_random_outs.h"

using namespace currency;

get_random_outs_test::get_random_outs_test()
  : m_amount(0)
{
  REGISTER_CALLBACK_METHOD(get_random_outs_test, check_get_rand_outs);
}

bool get_random_outs_test::generate(std::vector<test_event_entry>& events) const
{
  uint64_t ts_start = 1338224400;
  GENERATE_ACCOUNT(miner_account);

  //                                                                                                    event index
  MAKE_GENESIS_BLOCK(events, blk_0, miner_account, ts_start);                                           //  0
  events.push_back(event_core_time(ts_start));                                                          //  1
  MAKE_ACCOUNT(events, bob_account);                                                                    //  2
  MAKE_NEXT_BLOCK(events, blk_1, blk_0, miner_account);                                                 //  3
  MAKE_NEXT_BLOCK(events, blk_2, blk_1, miner_account);                                                 //  4
  MAKE_NEXT_BLOCK(events, blk_3, blk_2, miner_account);                                                 //  5
  REWIND_BLOCKS_N_WITH_TIME(events, blk_3r, blk_3, miner_account, CURRENCY_MINED_MONEY_UNLOCK_WINDOW);  //  2N+5  (N == CURRENCY_MINED_MONEY_UNLOCK_WINDOW)

  uint64_t first_blocks_reward = get_outs_money_amount(blk_1.miner_tx), stub;
  bool r = calculate_amounts_many_outs_have_and_no_outs_have(first_blocks_reward, stub, m_amount);
  CHECK_AND_ASSERT_MES(r, false, "calculate_amounts_many_outs_have_and_no_outs_have failed");

  MAKE_TX_LIST_START(events, txs_blk_4, miner_account, miner_account, m_amount, blk_3r);                //  2N+6

  MAKE_TX_LIST(events, txs_blk_4, miner_account, miner_account, m_amount, blk_3r);                      //  2N+7
  MAKE_TX_LIST(events, txs_blk_4, miner_account, miner_account, m_amount, blk_3r);                      //  2N+8
  MAKE_TX_LIST(events, txs_blk_4, miner_account, bob_account, m_amount, blk_3r);                        //  2N+9

  MAKE_NEXT_BLOCK_TX_LIST(events, blk_4, blk_3r, miner_account, txs_blk_4);                             //  2N+10

  MAKE_TX_LIST_START(events, txs_blk_5, bob_account, miner_account, m_amount - TESTS_DEFAULT_FEE, blk_4); // 2N+11
  MAKE_NEXT_BLOCK_TX_LIST(events, blk_5, blk_4, miner_account, txs_blk_5);                              //  2N+12
  REWIND_BLOCKS_N_WITH_TIME(events, blk_5r, blk_5, miner_account, CURRENCY_MINED_MONEY_UNLOCK_WINDOW);  //  4N+12
  DO_CALLBACK(events, "check_get_rand_outs");                                                           //  4N+13     
  return true;
}

bool get_random_outs_test::check_get_rand_outs(currency::core& c, size_t ev_index, const std::vector<test_event_entry>& events)
{
  currency::COMMAND_RPC_GET_RANDOM_OUTPUTS_FOR_AMOUNTS::request req = AUTO_VAL_INIT(req);
  req.amounts.push_back(m_amount);
  req.decoys_count = 4;
  req.use_forced_mix_outs = false;
  currency::COMMAND_RPC_GET_RANDOM_OUTPUTS_FOR_AMOUNTS::response res = AUTO_VAL_INIT(res);
  c.get_blockchain_storage().get_random_outs_for_amounts(req, res);
  CHECK_AND_ASSERT_MES(res.outs[0].outs.size() == 3, false, "Incorrect number of random outs returned.");

  return true;
}

//------------------------------------------------------------------------------




//------------------------------------------------------------------------------

decoy_set_on_zero_output_tx::decoy_set_on_zero_output_tx()
{
  REGISTER_CALLBACK_METHOD(decoy_set_on_zero_output_tx, check_decoys);
}

bool decoy_set_on_zero_output_tx::generate(std::vector<test_event_entry>& events) const
{

// Test case: a block contains a transaction with ZERO outputs

  GENERATE_ACCOUNT(miner_account);
  GENERATE_ACCOUNT(alice_account);
  MAKE_GENESIS_BLOCK(events, blk_0, miner_account, test_core_time::get_time());
  REWIND_BLOCKS_N(events, blk_0r, blk_0, miner_account, CURRENCY_MINED_MONEY_UNLOCK_WINDOW);

  MAKE_TX(events, fund_tx, miner_account, alice_account, TESTS_DEFAULT_FEE, blk_0r);
  MAKE_NEXT_BLOCK_TX_LIST(events, blk_1, blk_0r, miner_account, std::list<transaction>({ fund_tx }));
  REWIND_BLOCKS_N(events, blk_1r, blk_1, miner_account, CURRENCY_MINED_MONEY_UNLOCK_WINDOW);

  std::vector<tx_source_entry> sources;
  std::vector<tx_destination_entry> destinations;
  bool r = fill_tx_sources(sources, events, blk_1r, alice_account.get_keys(), TESTS_DEFAULT_FEE, 0);
  CHECK_AND_ASSERT_MES(r, false, "fill_tx_sources failed");

  transaction zero_out_tx = AUTO_VAL_INIT(zero_out_tx);
  r = construct_tx(alice_account.get_keys(), sources, destinations, events, this, zero_out_tx);
  CHECK_AND_ASSERT_MES(r, false, "construct_tx (zero-output) failed");
  CHECK_AND_ASSERT_MES(zero_out_tx.vout.empty(), false, "internal test error: constructed tx has " << zero_out_tx.vout.size() << " output(s), expected 0");

  events.push_back(zero_out_tx);
  MAKE_NEXT_BLOCK_TX_LIST(events, blk_2, blk_1r, miner_account, std::list<transaction>({ zero_out_tx }));

  m_zero_out_txid = get_transaction_hash(zero_out_tx);
  m_zero_out_tx_height = get_block_height(blk_2);

  DO_CALLBACK(events, "check_decoys");
  return true;
}

bool decoy_set_on_zero_output_tx::check_decoys(currency::core& c, size_t ev_index, const std::vector<test_event_entry>& events)
{
  std::vector<uint64_t> gindexes;
  bool g = c.get_blockchain_storage().get_tx_outputs_gindexs(m_zero_out_txid, gindexes);
  CHECK_AND_ASSERT_MES(!g, false, "get_tx_outputs_gindexs() unexpectedly succeeded (gindexes=" << gindexes.size() << ") for the zero-output tx " << m_zero_out_txid);


  std::vector<COMMAND_RPC_GET_RANDOM_OUTPUTS_FOR_AMOUNTS::out_entry> outs;
  bool collected = c.get_blockchain_storage().collect_all_outs_in_block(0, m_zero_out_tx_height, outs);
  CHECK_AND_ASSERT_MES(collected, false, "collect_all_outs_in_block() aborted on a block containing a zero-output tx at height " << m_zero_out_tx_height);

  COMMAND_RPC_GET_RANDOM_OUTPUTS_FOR_AMOUNTS4::request req = AUTO_VAL_INIT(req);
  req.look_up_strategy = LOOK_UP_STRATEGY_REGULAR_TX;
  req.height_upper_limit = 0;
  COMMAND_RPC_GET_RANDOM_OUTPUTS_FOR_AMOUNTS4::request_batch batch = AUTO_VAL_INIT(batch);
  batch.input_amount = 0;
  batch.heights.push_back(m_zero_out_tx_height);
  req.batches.push_back(batch);
  COMMAND_RPC_GET_RANDOM_OUTPUTS_FOR_AMOUNTS4::response resp = AUTO_VAL_INIT(resp);
  bool ok = c.get_blockchain_storage().get_random_outs_for_amounts4(req, resp);
  CHECK_AND_ASSERT_MES(ok, false, "get_random_outs_for_amounts4() failed on a block with a zero-output tx at height " << m_zero_out_tx_height);

  return true;
}

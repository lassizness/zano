// Copyright (c) 2025-2026 Zano Project
// Distributed under the MIT/X11 software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#include "chaingen.h"
#include "daemon_rpc.h"

fill_tx_rpc_inputs::fill_tx_rpc_inputs()
{
  REGISTER_CALLBACK_METHOD(fill_tx_rpc_inputs, check_numeric_inputs);
}

bool fill_tx_rpc_inputs::generate(std::vector<test_event_entry>& events) const
{
  GENERATE_ACCOUNT(miner);
  MAKE_GENESIS_BLOCK(events, blk_0, miner, test_core_time::get_time());
  DO_CALLBACK(events, "configure_core");
  DO_CALLBACK(events, "check_numeric_inputs");
  return true;
}

bool fill_tx_rpc_inputs::check_numeric_inputs(const currency::core& core, const size_t event_position, const std::vector<test_event_entry>& events) const
{
  const auto& storage = core.get_blockchain_storage();
  currency::transaction tx{};
  currency::tx_rpc_extended_info info{};
  CHECK_AND_ASSERT_EQ(storage.fill_tx_rpc_inputs(info, tx), true);
  CHECK_AND_ASSERT_EQ(info.ins.size(), 0);

  tx.vin.emplace_back(currency::txin_gen{});
  currency::txin_zc_input input{};
  input.key_offsets = {uint64_t(7), uint64_t(5), uint64_t(11)};
  input.etc_details.emplace_back(currency::signed_parts{2, 3});
  tx.vin.emplace_back(input);

  CHECK_AND_ASSERT_EQ(storage.fill_tx_rpc_inputs(info, tx), true);
  CHECK_AND_ASSERT_EQ(info.ins.size(), 2);
  CHECK_AND_ASSERT_EQ(info.ins[0].amount, 0);
  CHECK_AND_ASSERT_EQ(info.ins[0].global_indexes.size(), 0);
  CHECK_AND_ASSERT_EQ(info.ins[1].amount, 0);
  CHECK_AND_ASSERT_EQ(info.ins[1].kimage_or_ms_id, epee::string_tools::pod_to_hex(input.k_image));
  const std::vector<uint64_t> expected{7, 12, 23};
  CHECK_AND_ASSERT_MES(info.ins[1].global_indexes == expected, false, "Incorrect absolute output indexes");
  CHECK_AND_ASSERT_EQ(info.ins[1].etc_options.size(), 1);
  CHECK_AND_ASSERT_EQ(info.ins[1].etc_options[0], "n_outs: 2, n_extras: 3");

  currency::tx_rpc_extended_info invalid_info{};
  currency::transaction invalid{};
  invalid.vin.emplace_back(currency::txin_to_key{});
  CHECK_AND_ASSERT_EQ(storage.fill_tx_rpc_inputs(invalid_info, invalid), false);
  return true;
}

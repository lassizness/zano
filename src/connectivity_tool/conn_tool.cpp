// Copyright (c) 2014-2025 Zano Project
// Copyright (c) 2014-2018 The Louisdor Project
// Copyright (c) 2012-2013 The Cryptonote developers
// Distributed under the MIT/X11 software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.



#include "include_base_utils.h"
#include "version.h"
#include "epee/include/gzip_encoding.h"

using namespace epee;
#include <boost/program_options.hpp>
//#include <boost/interprocess/ipc/message_queue.hpp>
#include "p2p/p2p_protocol_defs.h"
#include "common/command_line.h"
#include "currency_core/currency_core.h"
#include "currency_protocol/currency_protocol_handler.h"
#include "net/levin_client.h"
#include "storages/levin_abstract_invoke2.h"
#include "currency_core/currency_core.h"
#include "storages/portable_storage_template_helper.h"
#include "crypto/crypto.h"
#include "storages/http_abstract_invoke.h"
#include "net/http_client.h"
#include "common/db_backend_lmdb.h"
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include "fork_genesis_manifest.h"

namespace po = boost::program_options;
using namespace currency;
using namespace nodetool;






namespace
{
  const command_line::arg_descriptor<std::string> arg_ip                  ("ip", "set ip", "127.0.0.1");
  const command_line::arg_descriptor<size_t>      arg_port                ("port", "set port");
  const command_line::arg_descriptor<size_t>      arg_rpc_port            ("rpc-port", "set rpc port", RPC_DEFAULT_PORT);
  const command_line::arg_descriptor<uint32_t>    arg_timeout             ("timeout", "set timeout", 5000);
  const command_line::arg_descriptor<bool>        arg_generate_keys       ("generate-keys-pair", "generate private and public keys pair");
  const command_line::arg_descriptor<bool>        arg_get_daemon_info     ("rpc-get-daemon-info", "request daemon state info vie rpc (--rpc-port option should be set ).");
  const command_line::arg_descriptor<bool>        arg_get_aliases         ("rpc-get-aliases", "request daemon aliases all list");
  const command_line::arg_descriptor<std::string> arg_increment_build_no  ( "increment-build-no", "Increment build nimber");
  const command_line::arg_descriptor<std::string> arg_update_build_no     ("update-build-no", "Updated version number in version template file");

  const command_line::arg_descriptor<std::string> arg_generate_fork_genesis("generate-fork-genesis", "Generate an offline experimental genesis candidate from an atomic TSV manifest");
  const command_line::arg_descriptor<std::string> arg_fork_genesis_total("fork-genesis-total", "Expected genesis allocation sum in atomic units (decimal string)", "");
  const command_line::arg_descriptor<uint64_t>    arg_genesis_split_amount  ( "genesis-split-amount", "Set split amount for generating genesis block");
  const command_line::arg_descriptor<std::string> arg_get_info_flags      ( "getinfo-flags-hex", "Set of bits for rpc-get-daemon-info", "");
  const command_line::arg_descriptor<bool>        arg_do_consloe_log     ( "do-console-log", "Tool generates debug console output(debug purposes)");
  const command_line::arg_descriptor<std::string> arg_generate_integrated_address  ( "generate-integrated-address", "Create integrated address from address and 16-hex-digit payment ID");
  const command_line::arg_descriptor<std::string> arg_pack_file           ("pack-file", "perform gzip-packing and calculate hash for a given file");
  const command_line::arg_descriptor<std::string> arg_unpack_file         ("unpack-file", "Perform gzip-unpacking and calculate hash for a given file");
  const command_line::arg_descriptor<std::string> arg_target_file         ("target-file", "Specify target file for pack-file and unpack-file commands");
  const command_line::arg_descriptor<std::string> arg_lmdb_page_4to16          ("convert-lmdb-4to16", "Perform LMDB conversion from 4k page size to 16k page size");
  //const command_line::arg_descriptor<std::string> arg_send_ipc            ("send-ipc", "Send IPC request to UI");
}

struct payment_method_summary
{
  double amount_total;
  uint64_t amount_paid_this;
  double amount_usd_eq;
};

void process_payment_entrie(payment_method_summary& pms, const std::string& amount_in_coin, uint64_t amount_in_this, const std::string& to_usd_rate)
{
  double d_amount_in_coin = std::stod(amount_in_coin);
  // double d_to_usd_rate = std::stod(to_usd_rate);
  //CHECK_AND_ASSERT_THROW_MES(d_amount_in_coin, "unable to parse amount_in_coin: " << amount_in_coin);
  CHECK_AND_ASSERT_THROW_MES(amount_in_this, "unable to parse amount_this");
  //CHECK_AND_ASSERT_THROW_MES(d_to_usd_rate, "unable to parse to_usd_rate: " << to_usd_rate);
  pms.amount_total += d_amount_in_coin;
  pms.amount_paid_this += amount_in_this;
  pms.amount_usd_eq += d_amount_in_coin * d_amount_in_coin;
}

uint64_t get_total_from_payments_stat(const std::map<std::string, payment_method_summary>& payments_stat)
{
  uint64_t total_this = 0;
  for (const auto& se : payments_stat)
  {
    total_this += se.second.amount_paid_this;
  }
  return total_this;
}


#undef COLUMN_INTERVAL_LAYOUT

// Experimental fork genesis generator. It emits a candidate report only and
// does not modify consensus constants, compiled genesis, or wallet files.
bool generate_fork_genesis(const std::string& path, const std::string& total_text)
{
  uint64_t expected_total = 0;
  CHECK_AND_ASSERT_MES(fork_genesis::parse_amount(total_text, expected_total), false,
    "Specify a positive decimal --fork-genesis-total in atomic units");

  std::error_code ec;
  const auto size = std::filesystem::file_size(path, ec);
  CHECK_AND_ASSERT_MES(!ec && size <= 512 * 1024, false, "Cannot read manifest or manifest too large");
  const std::string output_path = path + ".fork-genesis.txt";
  const bool output_exists = std::filesystem::exists(output_path, ec);
  CHECK_AND_ASSERT_MES(!ec && !output_exists, false, "Candidate report already exists or path is invalid");

  std::ifstream input(path, std::ios::binary);
  CHECK_AND_ASSERT_MES(input.is_open(), false, "Cannot open genesis manifest");
  std::vector<fork_genesis::allocation> allocations;
  std::string error;
  const bool valid = fork_genesis::read_manifest(input, expected_total,
    CURRENCY_TX_MAX_ALLOWED_OUTS, allocations, error);
  CHECK_AND_ASSERT_MES(valid && allocations.size() >= CURRENCY_TX_MIN_ALLOWED_OUTS, false, "Invalid genesis manifest or too few outputs: " << error);

  std::vector<tx_destination_entry> destinations;
  std::vector<account_public_address> addresses;
  std::map<uint64_t, uint64_t> ordered_keys;
  destinations.reserve(allocations.size());
  addresses.reserve(allocations.size());
  for (const auto& allocation : allocations)
  {
    account_public_address addr{};
    const bool decoded = get_account_address_from_str(addr, allocation.address);
    CHECK_AND_ASSERT_MES(decoded && addr.flags == 0 &&
      addr.spend_public_key != null_pkey && addr.view_public_key != null_pkey &&
      get_account_address_as_str(addr) == allocation.address,
      false, "Genesis requires canonical standard addresses for the compiled network");

    const uint64_t address_hash = currency::get_string_uint64_hash(allocation.address);
    CHECK_AND_ASSERT_MES(ordered_keys.emplace(address_hash, destinations.size()).second,
      false, "Duplicate genesis address hash");

    tx_destination_entry destination = AUTO_VAL_INIT(destination);
    destination.addr.push_back(addr);
    destination.amount = allocation.amount;
    destination.flags |= tx_destination_entry_flags::tdef_explicit_native_asset_id;
    destinations.push_back(destination);
    addresses.push_back(addr);
  }

  transaction tx{};
  etc_coinbase_block_cumulative_size cumulative{};
  cumulative.v = 0;
  tx.extra.emplace_back(cumulative);
  const account_public_address dummy_address{};
  uint64_t compiled_base_reward = 0, compiled_reward = 0;
  const keypair tx_key = keypair::generate();
  const bool constructed = construct_miner_tx(0, 0, 0, 0, 0, dummy_address,
    dummy_address, tx, compiled_base_reward, compiled_reward,
    CURRENT_TRANSACTION_VERSION, "fork-genesis-candidate-v1",
    CURRENCY_MINER_TX_MAX_OUTS, false, pos_entry(), nullptr, &tx_key, destinations);
  CHECK_AND_ASSERT_MES(constructed, false, "Genesis coinbase construction failed");

  const blobdata blob = tx_to_blob(tx);
  transaction parsed{};
  CHECK_AND_ASSERT_MES(parse_and_validate_tx_from_blob(blob, parsed), false,
    "Generated coinbase did not deserialize");
  CHECK_AND_ASSERT_MES(is_coinbase(parsed) && get_block_height(parsed) == 0 &&
    parsed.vout.size() == allocations.size() &&
    get_tx_pub_key_from_extra(parsed) == tx_key.pub,
    false, "Coinbase height, output count or transaction key mismatch");

  uint64_t actual_total = 0;
  for (size_t i = 0; i < allocations.size(); ++i)
  {
    const auto* output = boost::get<tx_out_zarcanum>(&parsed.vout[i]);
    crypto::key_derivation derivation{};
    uint64_t amount = 0, payment_id = 0;
    crypto::public_key asset_id{};
    crypto::scalar_t amount_mask{}, asset_mask{};
    CHECK_AND_ASSERT_MES(output && crypto::generate_key_derivation(addresses[i].view_public_key, tx_key.sec, derivation) &&
      is_out_to_acc(addresses[i], *output, derivation, i, amount, asset_id, amount_mask, asset_mask, payment_id) &&
      amount == allocations[i].amount && asset_id == native_coin_asset_id,
      false, "Genesis output amount, asset or recipient mismatch at " << i);
    CHECK_AND_ASSERT_MES(amount <= expected_total - actual_total, false, "Genesis output sum overflow");
    actual_total += amount;
  }
  CHECK_AND_ASSERT_MES(actual_total == expected_total && compiled_base_reward == expected_total && compiled_reward == expected_total,
    false, "Genesis total mismatch");
  const auto tx_id = get_transaction_hash(parsed);
  std::vector<zc_outs_range_proofs_with_commitments> range_proofs;
  CHECK_AND_ASSERT_MES(check_tx_balance(parsed, tx_id, expected_total) &&
    verify_asset_surjection_proof(parsed, tx_id) &&
    collect_rangeproofs_data_from_tx(parsed, tx_id, range_proofs) &&
    verify_multiple_zc_outs_range_proofs(range_proofs), false, "Genesis proof verification failed");

  CHECK_AND_ASSERT_MES(actual_total == PREMINE_AMOUNT, false, "Devnet allocation must equal compiled premine");
  block genesis = AUTO_VAL_INIT(genesis);
  genesis.miner_tx = parsed;
  genesis.major_version = BLOCK_MAJOR_VERSION_GENESIS;
  genesis.minor_version = BLOCK_MINOR_VERSION_GENESIS;
  genesis.timestamp = 0;
  genesis.nonce = CURRENCY_GENESIS_NONCE;
  std::ostringstream report;
  report << "CANDIDATE ONLY - NOT A VALIDATED MAINNET GENESIS\n"
    << "network=" FORK_DEVNET_NETWORK_NAME "\n"
    << "genesis_hash=" << string_tools::pod_to_hex(get_block_hash(genesis)) << "\n"
    << "atomic_total=" << actual_total << "\n"
    << "atomic_units_per_coin=" << COIN << "\n"
    << "compiled_premine=" << PREMINE_AMOUNT << "\n"
    << "matches_compiled_premine=" << (actual_total == PREMINE_AMOUNT ? "yes" : "no") << "\n"
    << "tx_public_key=" << string_tools::pod_to_hex(tx_key.pub) << "\n"
    << "tx_hash=" << string_tools::pod_to_hex(get_transaction_hash(parsed)) << "\n"
    << "tx_blob_hex=" << string_tools::buff_to_hex_nodelimer(blob) << "\n"
    << "output_count=" << allocations.size() << "\n"
    << "address_hash,offset\n";
  for (const auto& entry : ordered_keys)
    report << entry.first << "," << entry.second << "\n";

  CHECK_AND_ASSERT_MES(file_io_utils::save_string_to_file(output_path, report.str()),
    false, "Could not write candidate report");
  std::cout << "Candidate report written to " << output_path << ENDL;
  if (actual_total != PREMINE_AMOUNT)
    std::cout << "WARNING: candidate total differs from compiled PREMINE_AMOUNT; do not activate it." << ENDL;
  return true;
}


//---------------------------------------------------------------------------------------------------------------
bool handle_get_aliases(po::variables_map& vm)
{
  if(!command_line::has_arg(vm, arg_rpc_port))
  {
    std::cout << "{" << ENDL << "  \"status\": \"ERROR: " << "RPC port not set \"" << ENDL << "}" << ENDL;
    return false;
  }

  epee::net_utils::http::http_simple_client http_client;

  currency::COMMAND_RPC_GET_ALL_ALIASES::request req = AUTO_VAL_INIT(req);
  currency::COMMAND_RPC_GET_ALL_ALIASES::response res = AUTO_VAL_INIT(res);
  std::string daemon_addr = command_line::get_arg(vm, arg_ip) + ":" + std::to_string(command_line::get_arg(vm, arg_rpc_port));
  bool r = epee::net_utils::invoke_http_json_rpc(daemon_addr + "/json_rpc", "get_all_alias_details", req, res, http_client, command_line::get_arg(vm, arg_timeout));
  if(!r)
  {
    std::cout << "{" << ENDL << "  \"status\": \"ERROR: " << "Failed to invoke request \"" << ENDL << "}" << ENDL;
    return false;
  }
  std::cout << epee::serialization::store_t_to_json(res);

  return true;
}
//---------------------------------------------------------------------------------------------------------------
bool handle_get_daemon_info(po::variables_map& vm)
{
  if(!command_line::has_arg(vm, arg_rpc_port))
  {
    std::cout << "ERROR: rpc port not set" << ENDL;
    return false;
  }

  currency::COMMAND_RPC_GET_INFO::request req = AUTO_VAL_INIT(req);
  currency::COMMAND_RPC_GET_INFO::response res = AUTO_VAL_INIT(res);

  if (command_line::has_arg(vm, arg_get_info_flags))
  {
    std::string flags_str = command_line::get_arg(vm, arg_get_info_flags);
    if (!epee::string_tools::get_xnum_from_hex_string(flags_str, req.flags))
    {
      LOG_ERROR("Wrong flags specified, reset to all flags");
      req.flags = COMMAND_RPC_GET_INFO_FLAG_ALL_FLAGS;
    }
  }
  else
  {
    //very slow case
    req.flags = COMMAND_RPC_GET_INFO_FLAG_ALL_FLAGS; 
  }

  epee::net_utils::http::http_simple_client http_client;

  std::string daemon_addr = command_line::get_arg(vm, arg_ip) + ":" + std::to_string(command_line::get_arg(vm, arg_rpc_port));
  std::string url = daemon_addr + "/getinfo";
  bool r = net_utils::invoke_http_json_remote_command2(url, req, res, http_client, command_line::get_arg(vm, arg_timeout));
  if(!r)
  {
    std::cout << "ERROR: failed to invoke request to " << url << ENDL;
    return false;
  }

#define PRINT_FIELD_NAME(owner_object, prefix, field_name) << prefix #field_name ": " << owner_object.field_name << ENDL

  std::cout << "OK" << ENDL
    << "height: " << res.height << ENDL
    << "pos_difficulty: " << res.pos_difficulty << ENDL
    << "pow_difficulty: " << res.pow_difficulty << ENDL
    << "tx_count: " << res.tx_count << ENDL
    << "tx_pool_size: " << res.tx_pool_size << ENDL
    << "alt_blocks_count: " << res.alt_blocks_count << ENDL
    << "outgoing_connections_count: " << res.outgoing_connections_count << ENDL
    << "incoming_connections_count: " << res.incoming_connections_count << ENDL
    << "white_peerlist_size: " << res.white_peerlist_size << ENDL
    << "grey_peerlist_size: " << res.grey_peerlist_size << ENDL
    << "current_network_hashrate_50: " << res.current_network_hashrate_50 << ENDL
    << "current_network_hashrate_350: " << res.current_network_hashrate_350 << ENDL
    << "seconds_between_10_blocks: " << res.seconds_for_10_blocks << ENDL
    << "seconds_between_30_blocks: " << res.seconds_for_30_blocks << ENDL
    << "alias_count: " << res.alias_count << ENDL
    << "transactions_cnt_per_day: " << res.transactions_cnt_per_day << ENDL
    << "pos_sequence_factor: " << res.pos_sequence_factor << ENDL
    << "pow_sequence_factor: " << res.pow_sequence_factor << ENDL
    << "last_pos_timestamp: " << res.last_pos_timestamp << ENDL
    << "last_pow_timestamp: " << res.last_pow_timestamp << ENDL
    << "total_coins: " << res.total_coins << ENDL
    << "pos_difficulty_in_coins: " << currency::wide_difficulty_type(res.pos_difficulty) / COIN << ENDL
    << "block_reward: " << res.block_reward << ENDL
    << "last_block_total_reward: " << res.last_block_total_reward << ENDL
    << "outs_stat_amount1_0_001: " << res.outs_stat.amount_0_001 << ENDL
    << "outs_stat_amount2_0_01: " << res.outs_stat.amount_0_01 << ENDL
    << "outs_stat_amount3_0_1: " << res.outs_stat.amount_0_1 << ENDL
    << "outs_stat_amount4_1: " << res.outs_stat.amount_10 << ENDL
    << "outs_stat_amount5_10: " << res.outs_stat.amount_10 << ENDL
    << "outs_stat_amount6_100: " << res.outs_stat.amount_100 << ENDL
    << "outs_stat_amount7_1000: " << res.outs_stat.amount_1000 << ENDL
    << "outs_stat_amount8_10000: " << res.outs_stat.amount_10000 << ENDL
    << "outs_stat_amount9_100000: " << res.outs_stat.amount_100000 << ENDL
    << "outs_stat_amount10_1000000: " << res.outs_stat.amount_1000000 << ENDL
    << "current_max_allowed_block_size: " << res.current_max_allowed_block_size << ENDL
    << "last_block_size: " << res.last_block_size << ENDL
    << "tx_count_in_last_block: " << res.tx_count_in_last_block << ENDL
    << "pos_diff_total_coins_rate: " << res.pos_diff_total_coins_rate << ENDL
    << "pos_block_ts_shift_vs_actual: " << res.pos_block_ts_shift_vs_actual << ENDL
    << "block_processing_time_0: " << res.performance_data.block_processing_time_0 << ENDL
    << "block_processing_time_1: " << res.performance_data.block_processing_time_1 << ENDL
    << "etc_stuff_6: " << res.performance_data.etc_stuff_6 << ENDL
    << "insert_time_4: " << res.performance_data.insert_time_4 << ENDL
    << "longhash_calculating_time_3: " << res.performance_data.longhash_calculating_time_3 << ENDL
    << "raise_block_core_event: " << res.performance_data.raise_block_core_event << ENDL
    << "target_calculating_time_2: " << res.performance_data.target_calculating_time_2 << ENDL
    << "target_calculating_enum_blocks: " << res.performance_data.target_calculating_enum_blocks << ENDL
    << "target_calculating_calc: " << res.performance_data.target_calculating_calc << ENDL
    << "all_txs_insert_time_5: " << res.performance_data.all_txs_insert_time_5 << ENDL
    << "tx_add_one_tx_time: " << res.performance_data.tx_add_one_tx_time << ENDL
    << "tx_check_inputs_time: " << res.performance_data.tx_check_inputs_time << ENDL
    << "tx_process_attachment: " << res.performance_data.tx_process_attachment << ENDL
    << "tx_process_extra: " << res.performance_data.tx_process_extra << ENDL
    << "tx_process_inputs: " << res.performance_data.tx_process_inputs << ENDL
    << "tx_push_global_index: " << res.performance_data.tx_push_global_index << ENDL
    << "tx_check_exist: " << res.performance_data.tx_check_exist << ENDL
    << "tx_store_db: " << res.performance_data.tx_store_db << ENDL
    << "db_tx_count: " << res.performance_data.tx_count << ENDL
    << "db_writer_tx_count: " << res.performance_data.writer_tx_count << ENDL
    << "db_map_size: " << res.performance_data.map_size << ENDL
    << "market_size: " << res.offers_count << ENDL
    PRINT_FIELD_NAME(res.performance_data, "", tx_print_log)
    PRINT_FIELD_NAME(res.performance_data, "", tx_prapare_append)
    PRINT_FIELD_NAME(res.performance_data, "", tx_append_time)
    PRINT_FIELD_NAME(res.performance_data, "", tx_append_rl_wait)
    PRINT_FIELD_NAME(res.performance_data, "", tx_append_is_expired)
    PRINT_FIELD_NAME(res.performance_data, "", tx_mixin_count)
    PRINT_FIELD_NAME(res.performance_data, "", tx_check_inputs_prefix_hash)
    PRINT_FIELD_NAME(res.performance_data, "", tx_check_inputs_attachment_check)
    PRINT_FIELD_NAME(res.performance_data, "", tx_check_inputs_loop)
    PRINT_FIELD_NAME(res.performance_data, "", tx_check_inputs_loop_kimage_check)
    PRINT_FIELD_NAME(res.performance_data, "", tx_check_inputs_loop_ch_in_val_sig)
    PRINT_FIELD_NAME(res.performance_data, "", tx_check_inputs_loop_scan_outputkeys_get_item_size)
    PRINT_FIELD_NAME(res.performance_data, "", tx_check_inputs_loop_scan_outputkeys_relative_to_absolute)
    PRINT_FIELD_NAME(res.performance_data, "", tx_check_inputs_loop_scan_outputkeys_loop)
    PRINT_FIELD_NAME(res.performance_data, "", tx_check_inputs_loop_scan_outputkeys_loop_get_subitem)
    PRINT_FIELD_NAME(res.performance_data, "", tx_check_inputs_loop_scan_outputkeys_loop_find_tx)
    PRINT_FIELD_NAME(res.performance_data, "", tx_check_inputs_loop_scan_outputkeys_loop_handle_output)
    PRINT_FIELD_NAME(res.tx_pool_performance_data, "pool_", tx_processing_time)
    PRINT_FIELD_NAME(res.tx_pool_performance_data, "pool_", check_inputs_types_supported_time)
    PRINT_FIELD_NAME(res.tx_pool_performance_data, "pool_", expiration_validate_time)
    PRINT_FIELD_NAME(res.tx_pool_performance_data, "pool_", validate_amount_time)
    PRINT_FIELD_NAME(res.tx_pool_performance_data, "pool_", validate_alias_time)
    PRINT_FIELD_NAME(res.tx_pool_performance_data, "pool_", check_keyimages_ws_ms_time)
    PRINT_FIELD_NAME(res.tx_pool_performance_data, "pool_", check_inputs_time)
    PRINT_FIELD_NAME(res.tx_pool_performance_data, "pool_", begin_tx_time)
    PRINT_FIELD_NAME(res.tx_pool_performance_data, "pool_", update_db_time)
    PRINT_FIELD_NAME(res.tx_pool_performance_data, "pool_", db_commit_time);


  return true;
}
//---------------------------------------------------------------------------------------------------------------
bool handle_increment_build_no(po::variables_map& vm)
{
  std::string path = command_line::get_arg(vm, arg_increment_build_no);
  if (!path.size())
  {
    std::cout << "no argument for increment_build_no" << ENDL;
    return false;
  }
  std::string target_buff;
  if (!file_io_utils::load_file_to_string(path, target_buff))
  {
    std::cout << "noFailed to read file " << path << ENDL;
    return false;
  }
  std::string pattern = "#define PROJECT_VERSION_BUILD_NO ";
  std::string::size_type templ_offet = target_buff.find(pattern);
  if (templ_offet == std::string::npos)
  {
    std::cout << "Filed to find pattern in " << path << ENDL;
    return false;
  }


  std::string::size_type p = target_buff.find('\n', templ_offet + pattern.size());
  if (p == std::string::npos)
  {
    std::cout << "Filed to find pattern in " << path << ENDL;
    return false;
  }
  //for windows-like line endings 
  if (target_buff[p - 1] == '\r')
    --p;

  std::string build_no_str = target_buff.substr(templ_offet + pattern.size(), p - (templ_offet + pattern.size()));
  build_no_str = string_tools::trim(build_no_str);
  uint64_t build_num = 0;
  if (!string_tools::get_xtype_from_string(build_num, build_no_str))
  {
    std::cout << "Filed to find pattern in " << path << ENDL;
    return false;
  }

  ++build_num;
  target_buff.erase(templ_offet + pattern.size(), p - (templ_offet + pattern.size()));
  target_buff.insert(templ_offet + pattern.size(), std::to_string(build_num));
  
  if (!file_io_utils::save_string_to_file(path, target_buff))
  {
    std::cout << "Filed to save file " << path << ENDL;
    return false;
  }
  std::cout << "SUCCESSFULLY INCREMENTED: " << build_num << ENDL;

  return true;
}
//---------------------------------------------------------------------------------------------------------------
bool generate_and_print_keys()
{
  crypto::public_key pk = AUTO_VAL_INIT(pk);
  crypto::secret_key sk = AUTO_VAL_INIT(sk);
  generate_keys(pk, sk);
  std::cout << "PUBLIC KEY: " << epee::string_tools::pod_to_hex(pk) << ENDL 
    << "PRIVATE KEY: " << epee::string_tools::pod_to_hex(sk);
  return true;
}
//---------------------------------------------------------------------------------------------------------------
bool handle_generate_integrated_address(po::variables_map& vm)
{
  std::string add_and_payment_id = command_line::get_arg(vm, arg_generate_integrated_address);

  std::string::size_type off = add_and_payment_id.find(':');
  if (off == std::string::npos)
  {
    std::cout << "ERROR: wrong syntax, delimiter symbol (':') not found " << ENDL;
    return false;
  }

  std::string address = add_and_payment_id.substr(0, off);
  std::string payment_id = add_and_payment_id.substr(off+1, add_and_payment_id.length());
  std::string payment_id_bin;
  if (!epee::string_tools::parse_hexstr_to_binbuff(payment_id, payment_id_bin))
  {
    std::cout << "ERROR: expected 16 hex digits for the payment ID" << ENDL;
    return false;
  }

  if (payment_id_bin.empty() || !currency::is_native_payment_id(payment_id_bin))
  {
    std::cout << "ERROR: invalid payment id size: " << payment_id_bin.size() << " bytes. Expected: " << CURRENCY_INTRINSIC_PAYMENT_ID_SIZE << " bytes." << ENDL;
    return false;
  }

  if (address.empty() || payment_id_bin.empty())
  {
    std::cout << "ERROR: wrong syntax, address or paymentd_id not set" << ENDL;
    return false;
  }

  account_public_address acc_addr = AUTO_VAL_INIT(acc_addr);
  bool r = currency::get_account_address_from_str(acc_addr, address);
  if (!r)
  {
    std::cout << "ERROR: wrong syntax, address is wrong: " << address << ENDL;
    return false;
  }

  std::string integrated_addr = currency::get_account_address_as_str(acc_addr, payment_id_bin);


  std::cout << "Integrated address: " << integrated_addr << ENDL;

  return true;
}
//---------------------------------------------------------------------------------------------------------------
template<class archive_processor_t>
bool process_archive(archive_processor_t& arch_processor, bool is_packing, const std::string& path_target, std::ifstream& source, std::ofstream& target)
{
  source.seekg(0, std::ios::end);
  uint64_t sz = source.tellg();
  uint64_t remaining = sz;
  uint64_t written_bytes = 0;

  crypto::stream_cn_hash hash_stream;
  
  source.seekg(0, std::ios::beg);

#define PACK_READ_BLOCKS_SIZE  1048576 // 1MB blocks

  std::string buff;

  auto writer_cb = [&](const std::string& piece_of_transfer)
  {
    target.write(piece_of_transfer.data(), piece_of_transfer.size());
    written_bytes += piece_of_transfer.size();
    if (!is_packing)
      hash_stream.update(piece_of_transfer.data(), piece_of_transfer.size());
    return true;
  };

  while (remaining)
  {
    uint64_t read_sz = remaining >= PACK_READ_BLOCKS_SIZE ? PACK_READ_BLOCKS_SIZE : remaining;
    buff.resize(read_sz);
    source.read(const_cast<char*>(buff.data()), buff.size());
    if (!source)
    {
      std::cout << "Error on read from source" << ENDL;
      return true;
    }

    if (is_packing)
      hash_stream.update(buff.data(), buff.size());

    bool r = arch_processor.update_in(buff, writer_cb);
    CHECK_AND_ASSERT_MES(r, false, "arch_processor.update_in failed");


    remaining -= read_sz;
    std::cout << "Progress: " << ((sz - remaining) * 100) / sz << "%\r";
  }

  //flush gzip decoder
  arch_processor.stop(writer_cb);

  source.close();
  target.close();

  crypto::hash data_hash = hash_stream.calculate_hash();

  std::cout << ENDL
    << "File " << (is_packing ? "packed" : "unpacked") << " from size " << sz << " to " << written_bytes << ENDL
    << "hash of the data is " << epee::string_tools::pod_to_hex(data_hash) << ENDL
    << ENDL
    << " = { \"" << boost::filesystem::basename(path_target) << "\", \"" << epee::string_tools::pod_to_hex(data_hash) << "\", " << written_bytes << ", " << sz << " }" << ENDL;

  return true;
}

/*
bool handle_send_ipc(const std::string& parms)
{
  try{
    boost::interprocess::message_queue mq
    (boost::interprocess::open_only   //only open
      , GUI_IPC_MESSAGE_CHANNEL_NAME  //name
    );
    
    mq.send(parms.data(), parms.size(), 0);
    
    return true;
  }
  catch (const std::exception& ex)
  {
    boost::interprocess::message_queue::remove(GUI_IPC_MESSAGE_CHANNEL_NAME);
    LOG_ERROR("Failed to receive IPC que: " << ex.what());
  }

  catch (...)
  {
    boost::interprocess::message_queue::remove(GUI_IPC_MESSAGE_CHANNEL_NAME);
    LOG_ERROR("Failed to receive IPC que: unknown exception");
  }
  return false;
}
*/

bool handle_pack_file(po::variables_map& vm)
{
  bool do_pack = false;
  std::string path_source;
  std::string path_target;
  if (command_line::has_arg(vm, arg_pack_file))
  {
    path_source = command_line::get_arg(vm, arg_pack_file);
    do_pack = true;
  }
  else if (command_line::has_arg(vm, arg_unpack_file))
  {
    path_source = command_line::get_arg(vm, arg_unpack_file);
    do_pack = false;
  }
  else
  {
    return false;
  }

  if (!command_line::has_arg(vm, arg_target_file))
  {
    std::cout << "Error: Parameter target_file is not set." << ENDL;
    return false;
  }
  path_target = command_line::get_arg(vm, arg_target_file);

  std::ifstream source;
  source.open(path_source, std::ios::binary | std::ios::in );
  if (!source.is_open())
  {
    std::cout << "Error: Unable to open " << path_source << ENDL;
    return false;
  }
  
  std::ofstream target;
  target.open(path_target, std::ios::binary | std::ios::out | std::ios::trunc);
  if (!target.is_open())
  {
    std::cout << "Error: Unable to open " << path_target << ENDL;
    return false;
  }

  if (do_pack)
  {
    epee::net_utils::gzip_encoder_lyambda gzip_encoder(Z_BEST_SPEED);
    return process_archive(gzip_encoder, true, path_target, source, target);
  }
  else
  {
    epee::net_utils::gzip_decoder_lambda gzip_decoder;
    return process_archive(gzip_decoder, false, path_target, source, target);
  }
}

bool handle_lmdb_page_4to16(po::variables_map& vm)
{
  std::string path_source;
  std::string path_target;

  if (!command_line::has_arg(vm, arg_lmdb_page_4to16))
    return false;

  path_source = command_line::get_arg(vm, arg_lmdb_page_4to16);

  if (!command_line::has_arg(vm, arg_target_file))
  {
    std::cout << "Error: Parameter target_file is not set." << ENDL;
    return false;
  }
  path_target = command_line::get_arg(vm, arg_target_file);

  if (tools::db::lmdb_db_backend::convert_db_4kb_page_to_16kb_page(path_source, path_target))
  {
    std::cout << "Conversion failed" << ENDL;
    return false;
  }
  
  std::cout << "Converted successfully" << ENDL;
  return true;
}


//---------------------------------------------------------------------------------------------------------------

int main(int argc, char* argv[])
{
  try
    {
      TRY_ENTRY();

  string_tools::set_module_name_and_folder(argv[0]);
  log_space::get_set_log_detalisation_level(true, LOG_LEVEL_2);

  tools::signal_handler::install_fatal([](int sig_number, void* address) {
    LOG_ERROR("\n\nFATAL ERROR\nsig: " << sig_number << ", address: " << address);
    std::fflush(nullptr); // all open output streams are flushed
  });

  // Declare the supported options.
  po::options_description desc_general("General options");
  command_line::add_arg(desc_general, command_line::arg_help);

  po::options_description desc_params("Connectivity options");
  command_line::add_arg(desc_params, arg_ip);
  command_line::add_arg(desc_params, arg_port);
  command_line::add_arg(desc_params, arg_rpc_port);
  command_line::add_arg(desc_params, arg_timeout);
  command_line::add_arg(desc_params, arg_generate_keys);
  command_line::add_arg(desc_params, arg_get_daemon_info);
  command_line::add_arg(desc_params, arg_get_aliases);
  command_line::add_arg(desc_params, arg_increment_build_no);
  command_line::add_arg(desc_params, command_line::arg_version);

  command_line::add_arg(desc_params, arg_generate_fork_genesis);
  command_line::add_arg(desc_params, arg_fork_genesis_total);
  command_line::add_arg(desc_params, arg_genesis_split_amount);
  command_line::add_arg(desc_params, arg_get_info_flags);
  command_line::add_arg(desc_params, arg_do_consloe_log);
  command_line::add_arg(desc_params, arg_generate_integrated_address);
  command_line::add_arg(desc_params, arg_pack_file);
  command_line::add_arg(desc_params, arg_unpack_file);
  command_line::add_arg(desc_params, arg_target_file);
  //command_line::add_arg(desc_params, arg_send_ipc);
  

  po::options_description desc_all;
  desc_all.add(desc_general).add(desc_params);

  po::variables_map vm;
  bool r = command_line::handle_error_helper(desc_all, [&]()
  {
    po::store(command_line::parse_command_line(argc, argv, desc_general, true), vm);
    if (command_line::get_arg(vm, command_line::arg_help))
    {
      std::cout << desc_all << ENDL;
      return false;
    }

    po::store(command_line::parse_command_line(argc, argv, desc_params, false), vm);
    po::notify(vm);

    return true;
  });
  if (!r)
    return EXIT_FAILURE;
  if (command_line::has_arg(vm, arg_do_consloe_log) && command_line::get_arg(vm, arg_do_consloe_log))
  {
    log_space::log_singletone::add_logger(LOGGER_CONSOLE, NULL, NULL);
  }


  if (command_line::get_arg(vm, command_line::arg_version))
  {
    std::cout << CURRENCY_NAME << " v" << PROJECT_VERSION_LONG << ENDL;
    return EXIT_SUCCESS;
  }
  if(command_line::has_arg(vm, arg_get_daemon_info))
  {
    return handle_get_daemon_info(vm) ? EXIT_SUCCESS : EXIT_FAILURE;
  }
  else if(command_line::has_arg(vm, arg_generate_keys))
  {
    return  generate_and_print_keys() ? EXIT_SUCCESS : EXIT_FAILURE;
  }
  else if(command_line::has_arg(vm, arg_get_aliases))
  {
    return handle_get_aliases(vm) ? EXIT_SUCCESS : EXIT_FAILURE;
  }
  else if (command_line::has_arg(vm, arg_increment_build_no))
  {
    return handle_increment_build_no(vm) ? EXIT_SUCCESS : EXIT_FAILURE;
  }
  else if (command_line::has_arg(vm, arg_generate_fork_genesis))
  {
    return generate_fork_genesis(command_line::get_arg(vm, arg_generate_fork_genesis),
      command_line::get_arg(vm, arg_fork_genesis_total)) ? EXIT_SUCCESS : EXIT_FAILURE;
  }
  else if (command_line::has_arg(vm, arg_generate_integrated_address))
  {
    return handle_generate_integrated_address(vm) ? EXIT_SUCCESS : EXIT_FAILURE;
  }
  else if (command_line::has_arg(vm, arg_pack_file) || command_line::has_arg(vm, arg_unpack_file))
  {
    return handle_pack_file(vm) ? EXIT_SUCCESS : EXIT_FAILURE;
  }
  else if (command_line::has_arg(vm, arg_lmdb_page_4to16))
  {
    return handle_lmdb_page_4to16(vm) ? EXIT_SUCCESS : EXIT_FAILURE;
  }
  /*else if (command_line::has_arg(vm, arg_send_ipc))
  {
    handle_send_ipc(command_line::get_arg(vm, arg_send_ipc)) ? EXIT_SUCCESS : EXIT_FAILURE;
  }*/
  else
  {
    std::cerr << "Not enough arguments." << ENDL;
    std::cerr << desc_all << ENDL;
  }

      CATCH_ENTRY_L0(LOCATION_SS, EXIT_FAILURE);
    }
  catch (...)
    {
      return EXIT_FAILURE;
    }

  return EXIT_FAILURE;
}


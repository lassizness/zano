#include "../../../src/rpc/core_rpc_server_commands_defs.h"
#include "../../../src/rpc/native_block_sync_rpc.h"
#include "../../../src/wallet/wallet_public_structs_defs.h"
#include "storages/portable_storage_template_helper.h"
#include <cassert>

template<class Request> bool accepts(const std::string& json)
{
  Request request{};
  try { return epee::serialization::load_t_from_json(request, json); }
  catch (...) { return false; }
}

int main()
{
  using wire_response = currency::COMMAND_RPC_GET_BLOCKS_FAST::response;
  using direct_response = currency::COMMAND_RPC_GET_BLOCKS_DIRECT::response;
  for (const char* status : {API_RETURN_CODE_OK, API_RETURN_CODE_BUSY,
      API_RETURN_CODE_GENESIS_MISMATCH, API_RETURN_CODE_BAD_ARG, API_RETURN_CODE_ARG_OUT_OF_LIMITS})
  {
    wire_response response{};
    currency::initialize_block_sync_response(response, 42, CURRENT_TRANSACTION_VERSION);
    response.status = status;
    std::string blob;
    assert(epee::serialization::store_t_to_binary(response, blob));
    wire_response received{};
    assert(epee::serialization::load_t_from_binary(received, blob));
    direct_response dest{};
    dest.blocks.emplace_back();
    currency::copy_block_sync_response_header(received, dest);
    assert(dest.status == status && dest.protocol_version == CURRENT_TRANSACTION_VERSION);
    assert(dest.current_height == 42 && dest.start_height == 0 && dest.blocks.empty());
  }
  // An actually incompatible daemon version must not be rewritten to v1.
  wire_response foreign{};
  currency::initialize_block_sync_response(foreign, 42, 2);
  foreign.status = API_RETURN_CODE_BAD_ARG;
  direct_response dest{};
  currency::copy_block_sync_response_header(foreign, dest);
  assert(dest.protocol_version == 2 && dest.status == API_RETURN_CODE_BAD_ARG);
  using decoys = currency::COMMAND_RPC_GET_CONFIDENTIAL_DECOYS::request;
  assert(accepts<decoys>(R"({"batches":[{"heights":[1]}],"height_upper_limit":0,"look_up_strategy":"LOOK_UP_STRATEGY_REGULAR_TX"})"));
  for (const auto* field : {"input_amount","global_offsets","ring_size"})
  {
    const std::string bad = std::string(R"({"batches":[{"heights":[1],")") + field + R"(":0}],"height_upper_limit":0,"look_up_strategy":"LOOK_UP_STRATEGY_REGULAR_TX"})";
    assert(!accepts<decoys>(bad));
  }
  assert(!accepts<decoys>(R"({"batches":[{"heights":[1]}],"unknown":0})"));
  using output = currency::COMMAND_RPC_GET_CONFIDENTIAL_OUTPUT::request;
  assert(accepts<output>(R"({"index":0})"));
  assert(!accepts<output>(R"({"amount":0,"i":0})"));
  using submit = currency::COMMAND_RPC_SUBMITBLOCK::request;
  assert(accepts<submit>(R"({"b":"00"})"));
  assert(!accepts<submit>(R"({"b":"00","old_field":0})"));
  assert(!accepts<submit>(R"(["00"])"));
  using transfer = tools::wallet_public::COMMAND_RPC_TRANSFER::request;
  assert(!accepts<transfer>(R"({"payment_id":""})"));
  assert(!accepts<transfer>(R"({"unlock_time":0})"));
  assert(!accepts<transfer>(R"({"service_entries_permanent":true})"));
  using sweep = tools::wallet_public::COMMAND_SWEEP_BELOW::request;
  assert(!accepts<sweep>(R"({"payment_id_hex":""})"));
  currency::COMMAND_VALIDATE_SIGNATURE::response signature_response{};
  signature_response.status = "OK";
  const auto json = epee::serialization::store_t_to_json(signature_response);
  assert(json.find("status") != std::string::npos && json.find("sig_format") == std::string::npos);
  assert(!accepts<currency::pos_entry>(R"({"stake_unlock_time":0})"));
}

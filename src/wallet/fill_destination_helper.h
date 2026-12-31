// Copyright (c) 2014-2026 Zano Project
// Distributed under the MIT/X11 software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#pragma once
#include <list>
#include "wallet/wrap_service.h"
  
namespace currency
{
  template<typename callback_t>
  bool rpc_fill_destinations_helper(const std::list<currency::transfer_destination>& destinations_in_api,                                     
                                    std::vector<currency::tx_destination_entry>& dsts, std::vector<currency::extra_v>& extra, epee::json_rpc::error& er,
                                    const address_v& self_address,
                                    callback_t cb_get_address)
  {

    bool wrap = false;

    for (auto it = destinations_in_api.begin(); it != destinations_in_api.end(); it++)
    {
      currency::tx_destination_entry de{};
      de.addr.resize(1);
      std::string embedded_payment_id;
      //check if address looks like wrapped address
      if (currency::is_address_like_wrapped(it->address))
      {
        if (wrap)
        {
          LOG_ERROR("More then one entries in transactions");
          er.code = WALLET_RPC_ERROR_CODE_WRONG_ARGUMENT;
          er.message = "Second wrap entry not supported in transactions";
          return false;

        }
        LOG_PRINT_L0("Address " << it->address << " recognized as wrapped address, creating wrapping transaction...");
        //put into service attachment specially encrypted entry which will contain wrap address and network
        currency::tx_service_attachment sa = AUTO_VAL_INIT(sa);
        sa.service_id = BC_WRAP_SERVICE_ID;
        sa.instruction = BC_WRAP_SERVICE_INSTRUCTION_ERC20;
        sa.flags = TX_SERVICE_ATTACHMENT_ENCRYPT_BODY | TX_SERVICE_ATTACHMENT_ENCRYPT_BODY_ISOLATE_AUDITABLE;
        sa.body = it->address;
        extra.push_back(sa);

        currency::account_public_address acc = AUTO_VAL_INIT(acc);
        currency::get_account_address_from_str(acc, BC_WRAP_SERVICE_CUSTODY_WALLET);
        de.addr.front() = acc;
        wrap = true;
        //encrypt body with a special way
      }
      else if (!cb_get_address(it->address, de.addr.back(), embedded_payment_id))
      {
        er.code = WALLET_RPC_ERROR_CODE_WRONG_ADDRESS;
        er.message = std::string("WALLET_RPC_ERROR_CODE_WRONG_ADDRESS: ") + it->address;
        return false;
      }

      const bool self_directed_destination = de.addr.front() == self_address;
      if (self_directed_destination && (!embedded_payment_id.empty() || it->payment_id != 0))
      {
        er.code = WALLET_RPC_ERROR_CODE_WRONG_PAYMENT_ID;
        er.message = "Payment IDs are not allowed for self-directed destinations";
        return false;
      }

      if (!embedded_payment_id.empty())
      {
        if (it->payment_id != 0 || !currency::convert_payment_id(embedded_payment_id, de.payment_id))
        {
          er.code = WALLET_RPC_ERROR_CODE_WRONG_PAYMENT_ID;
          er.message = "Invalid embedded payment ID or conflicting destination payment ID";
          return false;
        }
      }
      else
        de.payment_id = it->payment_id;

      de.amount = it->amount;
      de.asset_id = (it->asset_id == currency::null_pkey ? currency::native_coin_asset_id : it->asset_id);
      dsts.push_back(de);
    }


    return true;
  }


} // namespace tools::wallet_public


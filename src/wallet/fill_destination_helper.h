// Copyright (c) 2014-2026 Zano Project
// Distributed under the MIT/X11 software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#pragma once
#include <list>
  
namespace currency
{
  template<typename callback_t>
  bool rpc_fill_destinations_helper(const std::list<currency::transfer_destination>& destinations_in_api,                                     
                                    std::vector<currency::tx_destination_entry>& dsts, epee::json_rpc::error& er,
                                    const address_v& self_address,
                                    callback_t cb_get_address)
  {


    for (auto it = destinations_in_api.begin(); it != destinations_in_api.end(); it++)
    {
      currency::tx_destination_entry de{};
      de.addr.resize(1);
      std::string embedded_payment_id;
      if (!cb_get_address(it->address, de.addr.back(), embedded_payment_id))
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


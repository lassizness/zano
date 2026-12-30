// CryptoPlatform proof anchor in the permanent, signed transaction prefix.
#pragma once
#include "currency_basic.h"
#include "proof_anchor_codec.h"

namespace currency::native_proof_anchor
{
  using proof_anchor_codec::root_type;
  using proof_anchor_codec::status;

  inline status read(const transaction& tx, root_type& root)
  {
    root.fill(0);
    bool seen_userdata = false;
    status result = status::absent;
    for (const auto& entry : tx.extra)
    {
      if (const auto* data = boost::get<extra_user_data>(&entry))
      {
        if (seen_userdata)
          return status::malformed;
        seen_userdata = true;
        result = proof_anchor_codec::decode(data->buff, root);
        if (result == status::malformed)
          return result;
      }
    }
    return result;
  }

  inline bool validate(const transaction& tx)
  {
    root_type root{};
    const auto result = read(tx, root);
    if (result == status::absent)
      return true;
    if (result != status::present || tx.vin.empty())
      return false;
    // A public anchor must be in a regular, fully signed, fee-paying native
    // transaction; never in genesis/coinbase or in a separately signed part.
    for (const auto& in : tx.vin)
      if (in.type() != typeid(txin_zc_input))
        return false;
    bool paid = false;
    for (const auto& entry : tx.extra)
    {
      if (const auto* flags = boost::get<etc_tx_details_flags>(&entry))
        if (flags->v & TX_FLAG_SIGNATURE_MODE_SEPARATE)
          return false;
      if (const auto* data = boost::get<zarcanum_tx_data_v1>(&entry))
        paid = data->fee != 0;
    }
    return paid;
  }

  inline bool make_userdata(std::string_view root_hex, extra_user_data& data)
  {
    root_type root{};
    return proof_anchor_codec::from_hex(root_hex, root) &&
      proof_anchor_codec::encode(root, data.buff);
  }
}

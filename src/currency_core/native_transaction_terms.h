// Copyright (c) 2018-2026 Zano Project
// Distributed under the MIT/X11 software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#pragma once


#include "crypto/native_aead.h"
#include <cstdint>
#include <map>
#include <string>
#include <typeindex>
#include "include_base_utils.h"
#include "crypto/crypto.h"
#include "currency_core/currency_basic.h"
#include "native_proof_anchor.h"


namespace currency
{
  namespace native_transaction_terms
  {
    template<typename T>
    struct type_terms_traits;

    enum allowance
    {
      no = 0,
      one = 1,
      many = 2
    };

    const uint8_t input   = 1 << 0;
    const uint8_t output  = 1 << 1;
    const uint8_t extra   = 1 << 2;
    const uint8_t attach  = 1 << 3;
    const uint8_t signtr  = 1 << 4;
    const uint8_t proofs  = 1 << 5;
    const uint8_t all_containers[] = { input, output, extra, attach, signtr, proofs };

    inline const char* get_container_name(uint8_t container_id)
    {
      switch(container_id)
      {
      case input :  return "inputs";
      case output:  return "outputs";
      case extra:   return "extra";
      case attach:  return "attachment";
      case signtr:  return "signatures";
      case proofs:  return "proofs";
      default:      return "unknown";
      }
    }

    inline std::string get_container_mask_name(uint8_t container_mask)
    {
      std::string result;
      for(size_t i = 0; i < sizeof all_containers / sizeof all_containers[0]; ++i)
        if (all_containers[i] & container_mask)
          result = result + get_container_name(all_containers[i]) + ",";
      return result.empty() ? result : result.substr(0, result.size() - 1);
    }


    // The native rules are independent of chain height and transaction-supplied identifiers.
    // The wire codec rejects disallowed alternatives before decoding their body.
    // Keep this table for container/cardinality validation and internal objects.
    template<uint8_t Containers>
    using wire_variant_for_terms = std::conditional_t<(Containers & input) != 0, txin_v,
      std::conditional_t<(Containers & output) != 0, tx_out_v,
      std::conditional_t<(Containers & (extra | attach)) != 0, payload_items_v,
      std::conditional_t<(Containers & signtr) != 0, signature_v, proof_v>>>>;
    #define DEFINE_TERMS(allowed, containers, Type) \
      template <> struct type_terms_traits<Type> { \
        static constexpr allowance permitted = allowed; \
        static constexpr uint8_t container_mask = containers; \
      }; \
      static_assert(variant_wire_allowed<wire_variant_for_terms<(containers)>, Type>::value == ((allowed) != no), \
        "Wire and semantic rules must agree");

    DEFINE_TERMS(many, extra|attach, tx_service_attachment);
    DEFINE_TERMS(one, extra, tx_comment);
    DEFINE_TERMS(many, extra, tx_derivation_hint);
    DEFINE_TERMS(many, extra|attach, std::string);
    DEFINE_TERMS(one, extra|attach, tx_crypto_checksum);
    DEFINE_TERMS(one, extra, etc_tx_time);
    DEFINE_TERMS(one, extra, etc_tx_details_expiration_time);
    DEFINE_TERMS(one, extra, etc_tx_details_flags);
    DEFINE_TERMS(one, extra, crypto::public_key);
    DEFINE_TERMS(one, extra, extra_attachment_info);
    DEFINE_TERMS(one, extra, extra_user_data);
    DEFINE_TERMS(one, extra, extra_padding);
    DEFINE_TERMS(one, extra, etc_tx_flags16_t);
    DEFINE_TERMS(one, extra, extra_alias_entry);
    DEFINE_TERMS(one, extra, zarcanum_tx_data_v1);
    DEFINE_TERMS(one, extra, asset_descriptor_operation);
    DEFINE_TERMS(one, extra, etc_coinbase_block_cumulative_size);
    DEFINE_TERMS(one, input, txin_gen);
    DEFINE_TERMS(many, input, txin_zc_input);
    DEFINE_TERMS(many, output, tx_out_zarcanum);
    DEFINE_TERMS(many, signtr, ZC_sig);
    DEFINE_TERMS(many, signtr, zarcanum_sig);
    DEFINE_TERMS(one, proofs, zc_asset_surjection_proof);
    DEFINE_TERMS(one, proofs, zc_outs_range_proof);
    DEFINE_TERMS(one, proofs, zc_balance_proof);
    DEFINE_TERMS(one, proofs, asset_operation_proof);
    DEFINE_TERMS(one, proofs, asset_operation_ownership_proof);
    DEFINE_TERMS(one, proofs, asset_operation_ownership_proof_eth);

    #undef DEFINE_TERMS

    struct proxy_visitor : public boost::static_visitor<bool>
    {
      uint8_t m_container_type = 0;
      std::map<std::type_index, size_t> m_type_occurence_count;
      bool encrypted_payload = false;

      template<typename T>
      bool operator()(const T& value)
      {
        if constexpr (std::is_same_v<T, tx_service_attachment>)
        {
          if (value.service_id == "P" || value.service_id == "W")
          {
            LOG_ERROR("Transaction-wide payment ID service is not supported");
            return false;
          }
        }
        if constexpr (std::is_same_v<T, tx_service_attachment>)
        {
          const bool encrypt = (value.flags & TX_SERVICE_ATTACHMENT_ENCRYPT_BODY) != 0;
          const bool isolated = (value.flags & TX_SERVICE_ATTACHMENT_ENCRYPT_BODY_ISOLATE_AUDITABLE) != 0;
          if ((value.flags & ~uint8_t(7)) || (isolated && !encrypt)) return false;
          if (encrypt)
          {
            const std::string_view body(value.body);
            constexpr size_t wrapped = sizeof(crypto::key_derivation) + crypto::native_aead::overhead;
            if (isolated && (body.size() < wrapped || !crypto::native_aead::has_frame(body.substr(0, wrapped)))) return false;
            if (!crypto::native_aead::has_frame(isolated ? body.substr(wrapped) : body)) return false;
            encrypted_payload = true;
          }
        }
        if constexpr (std::is_same_v<T, tx_comment>)
        {
          if (!crypto::native_aead::has_frame(value.comment)) return false;
          encrypted_payload = true;
        }
        if constexpr (std::is_same_v<T, tx_crypto_checksum>)
        {
          if (value.encrypted_key_derivation.size() != sizeof(crypto::key_derivation) + crypto::native_aead::overhead
              || !crypto::native_aead::has_frame(value.encrypted_key_derivation)) return false;
        }
        using t_traits = type_terms_traits<T>;

        //check container type
        if (!(m_container_type & t_traits::container_mask))
        {
          LOG_ERROR("Transaction container '" << get_container_name(m_container_type) << "' contains type " << typeid(T).name() << ", while allowed container(s) for this type: '" << get_container_mask_name(t_traits::container_mask) << "'");
          return false; //not allowed in this container
        }

        // Enforce cardinality across the transaction.
        size_t type_count = ++m_type_occurence_count[std::type_index(typeid(T))];

        switch (t_traits::permitted)
        {
        case no:
          LOG_ERROR("Transaction container '" << get_container_name(m_container_type) << "' contains type '" << typeid(T).name() << "', which is not allowed by the protocol");
          return false;
        case one:
          if (type_count > 1)
          {
            LOG_ERROR("Transaction container '" << get_container_name(m_container_type) << "' contains multiple entries of type '" << typeid(T).name() << "', which is not allowed by the protocol");
            return false;
          }
          else
            return true;
        case many:
          return true;
        default:
          LOG_ERROR("Transaction container '" << get_container_name(m_container_type) << "' contains type '" << typeid(T).name() << "', which has unknown allowance");
          return false; //unknown type on terms map
        }

        return false;
      }
    };
  } // namespace native_transaction_terms


  inline bool validate_native_transaction_types(const transaction& tx)
  {

    // Verify every container against the single protocol rule set.

    native_transaction_terms::proxy_visitor vstr;

    vstr.m_container_type = native_transaction_terms::extra;
    for (const auto& el : tx.extra) 
    {    
      if (!boost::apply_visitor(vstr, el))
      {
        return false;
      }
    }

    vstr.m_container_type = native_transaction_terms::attach;
    for (const auto& el : tx.attachment)
    {
      if (!boost::apply_visitor(vstr, el))
      {
        return false;
      }
    }

    vstr.m_container_type = native_transaction_terms::input;
    for (const auto& el : tx.vin)
    {
      if (!boost::apply_visitor(vstr, el))
      {
        return false;
      }
    }

    vstr.m_container_type = native_transaction_terms::output;
    for (const auto& el : tx.vout)
    {
      if (!boost::apply_visitor(vstr, el))
      {
        return false;
      }
    }


    vstr.m_container_type = native_transaction_terms::proofs;
    for (const auto& el : tx.proofs)
    {
      if (!boost::apply_visitor(vstr, el))
      {
        return false;
      }
    }

    vstr.m_container_type = native_transaction_terms::signtr;
    for (const auto& el : tx.signatures)
    {
      if (!boost::apply_visitor(vstr, el))
      {
        return false;
      }
    }

    if (vstr.encrypted_payload != (vstr.m_type_occurence_count[std::type_index(typeid(tx_crypto_checksum))] == 1))
      return false;
    return native_proof_anchor::validate(tx);
  }

} // namespace currency

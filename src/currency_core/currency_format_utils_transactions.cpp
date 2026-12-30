// Copyright (c) 2018-2026 Zano Project
// Distributed under the MIT/X11 software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.
#include "currency_format_utils_transactions.h"
#include "serialization/serialization.h"
#include "currency_format_utils.h"
#include "currency_format_utils_abstract.h"
#include "common/variant_helper.h"
#include "crypto/zarcanum.h"

#define DBG_VAL_PRINT(x) ((void)0) // LOG_PRINT_CYAN(std::setw(42) << std::left << #x ":" << x, LOG_LEVEL_0)

namespace currency
{

  //------------------------------------------------------------------

  //------------------------------------------------------------------
  bool generate_tx_balance_proof_native(const crypto::hash& tx_id, const tx_generation_context& ogc, uint64_t block_reward_for_miner_tx, transaction& tx)
  {
    CHECK_AND_ASSERT_MES(tx.version == CURRENT_TRANSACTION_VERSION, false, "unsupported tx.version: " << tx.version);
    CHECK_AND_ASSERT_MES(count_type_in_variant_container<zc_balance_proof>(tx.proofs) == 0, false, "zc_balance_proof is already present");

    size_t confidential_inputs_count = 0;
    for (const auto& in : tx.vin)
    {
      if (boost::get<txin_zc_input>(&in))
        ++confidential_inputs_count;
      else
        CHECK_AND_ASSERT_MES(boost::get<txin_gen>(&in), false, "Non-native input in balance proof");
    }
    for (const auto& out : tx.vout)
      CHECK_AND_ASSERT_MES(boost::get<tx_out_zarcanum>(&out), false, "Non-native output in balance proof");
    for (const auto& sig : tx.signatures)
      CHECK_AND_ASSERT_MES(boost::get<ZC_sig>(&sig) || boost::get<zarcanum_sig>(&sig), false, "Non-native signature in balance proof");

    uint64_t fee = 0;
    CHECK_AND_ASSERT_MES(get_tx_fee(tx, fee), false, "unable to get tx fee");

    // The only explicit native input is the consensus-supplied coinbase reward.
    // Balance = (reward - fee) * H + pseudo output commitments
    //           + signed asset operation commitment - output commitments.
    const crypto::point_t commitment_to_zero =
      (crypto::scalar_t(block_reward_for_miner_tx) - crypto::scalar_t(fee)) * currency::native_coin_asset_id_pt
      + ogc.pseudo_out_amount_commitments_sum
      + (ogc.ao_commitment_in_outputs ? -ogc.ao_amount_commitment : ogc.ao_amount_commitment)
      - ogc.amount_commitments_sum;

    zc_balance_proof proof{};
    bool r = false;
    if (confidential_inputs_count == 0)
    {
      // Proof of the remaining G component (PoW coinbase / genesis).
      CHECK_AND_ASSERT_MES(tx.signatures.empty(), false, "Unexpected input signature without confidential inputs");
      CHECK_AND_ASSERT_MES(ogc.real_in_asset_id_blinding_mask_x_amount_sum.is_zero(), false, "Unexpected input asset blinding");
      CHECK_AND_ASSERT_MES(ogc.asset_id_blinding_mask_x_amount_sum.is_zero(), false, "Expected explicit native asset IDs");
      CHECK_AND_ASSERT_MES(ogc.ao_amount_blinding_mask.is_zero(), false, "Asset emission requires confidential inputs");
      const crypto::scalar_t secret_g = -ogc.amount_blinding_masks_sum;
#ifndef NDEBUG
      CHECK_AND_ASSERT_MES(commitment_to_zero == secret_g * crypto::c_point_G, false, "Malformed balance (G)");
#endif
      r = crypto::generate_double_schnorr_sig<crypto::gt_G, crypto::gt_G>(tx_id, commitment_to_zero, secret_g, ogc.tx_pub_key_p, ogc.tx_key.sec, proof.dss);
      CHECK_AND_ASSERT_MES(r, false, "generate_double_schnorr_sig (G, G) failed");
    }
    else
    {
      // The G component cancels through the final pseudo output blinding.
      // Prove the remaining X component (confidential transfer / Zarcanum stake).
      const crypto::scalar_t secret_x = ogc.real_in_asset_id_blinding_mask_x_amount_sum - ogc.asset_id_blinding_mask_x_amount_sum;
#ifndef NDEBUG
      CHECK_AND_ASSERT_MES(commitment_to_zero == secret_x * crypto::c_point_X, false, "Malformed balance (X)");
#endif
      r = crypto::generate_double_schnorr_sig<crypto::gt_X, crypto::gt_G>(tx_id, commitment_to_zero, secret_x, ogc.tx_pub_key_p, ogc.tx_key.sec, proof.dss);
      CHECK_AND_ASSERT_MES(r, false, "generate_double_schnorr_sig (X, G) failed");
    }
    tx.proofs.push_back(std::move(proof));
    return true;
  }
  //------------------------------------------------------------------
  bool verify_balance_proof_native(const transaction& tx, const crypto::hash& tx_id, uint64_t additional_inputs_amount_and_fees_for_mining_tx /* = 0 */) noexcept
  {
    TRY_ENTRY()
    CHECK_AND_ASSERT_MES(tx.version == CURRENT_TRANSACTION_VERSION, false, "unexpected tx version: " << tx.version);

    size_t confidential_inputs_count = 0;
    for (const auto& in : tx.vin)
    {
      if (boost::get<txin_zc_input>(&in))
        ++confidential_inputs_count;
      else
        CHECK_AND_ASSERT_MES(boost::get<txin_gen>(&in), false, "Non-native input in balance proof");
    }

    // Serialized commitments are premultiplied by 1/8.
    crypto::point_t inputs_commitments_sum = crypto::c_point_0;
    crypto::point_t outs_commitments_sum = crypto::c_point_0;
    for (const auto& entry : tx.vout)
    {
      const auto* out = boost::get<tx_out_zarcanum>(&entry);
      CHECK_AND_ASSERT_MES(out, false, "Non-native output in balance proof");
      outs_commitments_sum += crypto::point_t(out->amount_commitment);
    }

    uint64_t fee = 0;
    CHECK_AND_ASSERT_MES(get_tx_fee(tx, fee) || additional_inputs_amount_and_fees_for_mining_tx > 0, false, "unable to get fee for a non-mining tx");
    CHECK_AND_ASSERT_MES(additional_inputs_amount_and_fees_for_mining_tx == 0 || fee == 0, false, "Coinbase must not carry a transaction fee");

    // Preserve the commitment contribution of asset registration, issuance and public burn.
    asset_descriptor_operation ado{};
    if (get_type_in_variant_container(tx.extra, ado))
    {
      if (ado.operation_type == ASSET_DESCRIPTOR_OPERATION_REGISTER || ado.operation_type == ASSET_DESCRIPTOR_OPERATION_EMIT)
      {
        CHECK_AND_ASSERT_MES(ado.opt_amount_commitment.has_value(), false, "opt_amount_commitment is missing");
        inputs_commitments_sum += crypto::point_t(ado.opt_amount_commitment.get());
      }
      else if (ado.operation_type == ASSET_DESCRIPTOR_OPERATION_PUBLIC_BURN)
      {
        CHECK_AND_ASSERT_MES(ado.opt_amount_commitment.has_value(), false, "opt_amount_commitment is missing");
        outs_commitments_sum += crypto::point_t(ado.opt_amount_commitment.get());
      }
    }

    size_t confidential_signatures_count = 0;
    for (const auto& sig : tx.signatures)
    {
      if (const auto* zc = boost::get<ZC_sig>(&sig))
        inputs_commitments_sum += crypto::point_t(zc->pseudo_out_amount_commitment);
      else if (const auto* pos = boost::get<zarcanum_sig>(&sig))
        inputs_commitments_sum += crypto::point_t(pos->pseudo_out_amount_commitment);
      else
        CHECK_AND_ASSERT_MES(false, false, "Non-native signature in balance proof");
      ++confidential_signatures_count;
    }
    CHECK_AND_ASSERT_MES(confidential_inputs_count == confidential_signatures_count, false, "Confidential input/signature count mismatch");

    outs_commitments_sum.modify_mul8();
    inputs_commitments_sum.modify_mul8();

    const crypto::point_t commitment_to_zero =
      (crypto::scalar_t(additional_inputs_amount_and_fees_for_mining_tx) - crypto::scalar_t(fee)) * currency::native_coin_asset_id_pt
      + inputs_commitments_sum - outs_commitments_sum;
    const crypto::public_key tx_pub_key = get_tx_pub_key_from_extra(tx);

    zc_balance_proof proof{};
    CHECK_AND_ASSERT_MES(count_type_in_variant_container<zc_balance_proof>(tx.proofs) == 1 &&
      get_type_in_variant_container<zc_balance_proof>(tx.proofs, proof), false, "Expected exactly one native balance proof");

    if (confidential_inputs_count == 0)
      return crypto::verify_double_schnorr_sig<crypto::gt_G, crypto::gt_G>(tx_id, commitment_to_zero, tx_pub_key, proof.dss);

    return crypto::verify_double_schnorr_sig<crypto::gt_X, crypto::gt_G>(tx_id, commitment_to_zero, tx_pub_key, proof.dss);
    CATCH_ENTRY_L0_RED(LOCATION_SS, false);
  }

  //---------------------------------------------------------------
  account_public_address get_crypt_address_from_destinations(const account_keys& sender_account_keys, const std::vector<tx_destination_entry>& destinations)
  {
    for (const auto& de : destinations)
    {
      if (de.addr.size() != 1)
        continue;
      const auto* address = boost::get<account_public_address>(&de.addr.front());
      if (address && sender_account_keys.account_address != *address)
        return *address;
    }
    return sender_account_keys.account_address;
  }
  //------------------------------------------------------------------
  bool is_tx_expired(const transaction& tx, uint64_t expiration_ts_median)
  {
    if (expiration_ts_median == 0)
      return false;
    /// tx expiration condition (tx is ok if the following is true)
    /// tx_expiration_time - TX_EXPIRATION_MEDIAN_SHIFT > get_last_n_blocks_timestamps_median(TX_EXPIRATION_TIMESTAMP_CHECK_WINDOW)
    uint64_t expiration_time = get_tx_expiration_time(tx);
    if (expiration_time == 0)
      return false; // 0 means it never expires
    return expiration_time <= expiration_ts_median + TX_EXPIRATION_MEDIAN_SHIFT;
  }
  //---------------------------------------------------------------
  // Compatibility accessors: there is no explicit timelock in native transactions.
  uint64_t get_tx_max_unlock_time(const transaction&)
  {
    return 0;
  }
  //---------------------------------------------------------------
  uint64_t get_tx_unlock_time(const transaction& tx, uint64_t o_i)
  {
    CHECK_AND_ASSERT_THROW_MES(tx.vout.size() > o_i, "Output index out of range: " << o_i);
    return 0;
  }
  //---------------------------------------------------------------
  bool get_tx_max_min_unlock_time(const transaction&, uint64_t& max_unlock_time, uint64_t& min_unlock_time)
  {
    max_unlock_time = min_unlock_time = 0;
    return true;
  }
  //---------------------------------------------------------------
  void get_transaction_prefix_hash(const transaction_prefix& tx, crypto::hash& h)
  {
    std::ostringstream s;
    binary_archive<true> a(s);
    bool r = ::serialization::serialize(a, const_cast<transaction_prefix&>(tx));
    CHECK_AND_ASSERT_THROW_MES(r, "Failed to serialize transaction prefix");
    std::string data = s.str();
    crypto::cn_fast_hash(data.data(), data.size(), h);
  }
  //---------------------------------------------------------------
  crypto::hash get_transaction_prefix_hash(const transaction_prefix& tx)
  {
    crypto::hash h = null_hash;
    get_transaction_prefix_hash(tx, h);
    return h;
  }
  //---------------------------------------------------------------
  bool parse_and_validate_tx_from_blob(const blobdata& tx_blob, transaction& tx)
  {
    std::stringstream ss;
    ss << tx_blob;
    binary_archive<false> ba(ss);
    bool r = ::serialization::serialize(ba, tx);
    CHECK_AND_ASSERT_MES(r, false, "Failed to parse transaction from blob");
    return true;
  }
  //---------------------------------------------------------------
  bool parse_and_validate_tx_from_blob(const blobdata& tx_blob, transaction& tx, crypto::hash& tx_hash)
  {
    std::stringstream ss;
    ss << tx_blob;
    binary_archive<false> ba(ss);
    bool r = ::serialization::serialize(ba, tx);
    CHECK_AND_ASSERT_MES(r, false, "Failed to parse transaction from blob");
    //TODO: validate tx

    try
    {
      get_transaction_prefix_hash(tx, tx_hash);
    }
    catch(const std::exception& e)
    {
      LOG_ERROR("Failed to calculate transaction id, parsed transaction does not serialize back: " << e.what());
      return false;
    }
    return true;
  }
  //---------------------------------------------------------------
  crypto::hash get_transaction_hash(const transaction& t)
  {
    return get_transaction_prefix_hash(t);
  }
  //---------------------------------------------------------------
  bool get_transaction_hash(const transaction& t, crypto::hash& res)
  {
    uint64_t blob_size = 0;
    return get_object_hash(static_cast<const transaction_prefix&>(t), res, blob_size);
  }
  //---------------------------------------------------------------
  bool get_transaction_hash(const transaction& t, crypto::hash& res, uint64_t& blob_size)
  {
    blob_size = 0;
    if (!get_object_hash(static_cast<const transaction_prefix&>(t), res, blob_size)) return false;
    blobdata blob;
    if (!tx_to_blob(t, blob)) return false;
    blob_size = blob.size();
    return true;
  }
  //---------------------------------------------------------------
  size_t get_object_blobsize(const transaction& t)
  {
    blobdata b = t_serializable_object_to_blob(t);
    return b.size();
  }
  //---------------------------------------------------------------
  size_t get_tx_real_blobsize(const transaction& t)
  {
    blobdata b = t_serializable_object_to_blob(t);
    return b.size();
  }
  //---------------------------------------------------------------
  size_t get_objects_blobsize(const std::list<transaction>& ls)
  {
    size_t total = 0;
    for (const auto& tx : ls)
    {
      total += get_object_blobsize(tx);
    }
    return total;
  }
  //---------------------------------------------------------------

  //---------------------------------------------------------------

  //---------------------------------------------------------------
  blobdata tx_to_blob(const transaction& tx)
  {
    return t_serializable_object_to_blob(tx);
  }
  //---------------------------------------------------------------
  bool tx_to_blob(const transaction& tx, blobdata& b_blob)
  {
    return t_serializable_object_to_blob(tx, b_blob);
  }
  //---------------------------------------------------------------
  bool read_keyimages_from_tx(const transaction& tx, std::list<crypto::key_image>& kil)
  {
    std::unordered_set<crypto::key_image> ki;
    for(const auto& in : tx.vin)
    {
      if (in.type() == typeid(txin_to_key) || in.type() == typeid(txin_zc_input))
      {
         
        if (!ki.insert(get_key_image_from_txin_v(in)).second)
          return false;
      }
    }
    return true;
  }
  //---------------------------------------------------------------
  bool validate_inputs_sorting(const transaction& tx)
  {
    if (get_tx_flags(tx) & TX_FLAG_SIGNATURE_MODE_SEPARATE)
      return true;


    size_t i = 0;
    for(; i+1 < tx.vin.size(); i++)
    {
      //same less_txin_v() function should be used for sorting inputs during transacction creation
      if (less_txin_v(tx.vin[i+1], tx.vin[i]))
      {
        return false;
      }
    }
    return true;
  }
  //---------------------------------------------------------------
  bool is_asset_emitting_transaction(const transaction& tx, asset_descriptor_operation* p_ado /* = nullptr */)
  {
    if (tx.version != CURRENT_TRANSACTION_VERSION)
      return false;

    asset_descriptor_operation local_ado{};
    if (p_ado == nullptr)
      p_ado = &local_ado;

    if (!get_type_in_variant_container(tx.extra, *p_ado))
      return false;
    
    if (p_ado->operation_type == ASSET_DESCRIPTOR_OPERATION_REGISTER || p_ado->operation_type == ASSET_DESCRIPTOR_OPERATION_EMIT)
      return true;

    return false;
  }
  //---------------------------------------------------------------
  // Prepapres vector of output_entry to be used in key_offsets in a transaction input:
  // 1) sort all entries by global output index
  // 2) convert absolute global indices to relative key_offsets 
  std::vector<tx_source_entry::output_entry> prepare_outputs_entries_for_key_offsets(const std::vector<tx_source_entry::output_entry>& outputs, size_t old_real_index, size_t& new_real_index) noexcept
  {
    TRY_ENTRY()

    std::vector<tx_source_entry::output_entry> result = outputs;
    if (outputs.size() < 2)
    {
      new_real_index = old_real_index;
      return result;
    }

    std::sort(result.begin(), result.end(), [](const tx_source_entry::output_entry& lhs, const tx_source_entry::output_entry& rhs)
    {
      return boost::get<uint64_t>(lhs.out_reference) < boost::get<uint64_t>(rhs.out_reference);
    });

    // restore index of the selected element, if needed
    if (old_real_index != SIZE_MAX)
    {
      CHECK_AND_ASSERT_THROW_MES(old_real_index < outputs.size(), "old_real_index is OOB");
      auto it = std::find(result.begin(), result.end(), outputs[old_real_index]);
      CHECK_AND_ASSERT_THROW_MES(it != result.end(), "internal error: cannot find old_real_index");
      new_real_index = it - result.begin();
    }

    for (size_t i = result.size(); i > 1; --i)
      boost::get<uint64_t>(result[i - 1].out_reference) -= boost::get<uint64_t>(result[i - 2].out_reference);

    return result;

    CATCH_ENTRY2(std::vector<tx_source_entry::output_entry>{});
  }
  //---------------------------------------------------------------
  bool validate_tx_details_against_tx_generation_context(const transaction& tx, const tx_generation_context& tgc)
  {
    CHECK_AND_ASSERT_MES(tx.version == CURRENT_TRANSACTION_VERSION, false, "validate_tx_details_against_tx_generation_context should never be called for pre-HF4 txs");

    //
    // outputs
    // (all outputs are ZC outputs, because we require tx.version to be post-HF4)
    size_t tx_outs_count = tx.vout.size();
    CHECK_AND_ASSERT_EQ(tgc.asset_ids.size(),               tx_outs_count);
    CHECK_AND_ASSERT_EQ(tgc.blinded_asset_ids.size(),       tx_outs_count);
    CHECK_AND_ASSERT_EQ(tgc.amount_commitments.size(),      tx_outs_count);
    CHECK_AND_ASSERT_EQ(tgc.asset_id_blinding_masks.size(), tx_outs_count);
    CHECK_AND_ASSERT_EQ(tgc.amounts.size(),                 tx_outs_count);
    CHECK_AND_ASSERT_EQ(tgc.amount_blinding_masks.size(),   tx_outs_count);

    crypto::point_t amount_commitments_sum = crypto::c_point_0;
    crypto::scalar_t amount_blinding_masks_sum{};
    crypto::scalar_t asset_id_blinding_mask_x_amount_sum{};
    for(size_t i = 0; i < tx_outs_count; ++i)
    {
      crypto::point_t calculated_T = tgc.asset_ids[i] + tgc.asset_id_blinding_masks[i] * crypto::c_point_X;
      CHECK_AND_ASSERT_MES(calculated_T.is_in_main_subgroup(), false, "calculated_T isn't in the main subgroup");
      CHECK_AND_ASSERT_EQ(tgc.blinded_asset_ids[i], calculated_T);

      crypto::point_t calculated_A = tgc.amounts[i] * calculated_T + tgc.amount_blinding_masks[i] * crypto::c_point_G;
      CHECK_AND_ASSERT_MES(calculated_A.is_in_main_subgroup(), false, "calculated_A isn't in the main subgroup");
      CHECK_AND_ASSERT_EQ(tgc.amount_commitments[i], calculated_A);
      
      const tx_out_zarcanum& tx_out_zc = boost::get<tx_out_zarcanum>(tx.vout[i]);
      crypto::point_t tx_T = crypto::point_t(tx_out_zc.blinded_asset_id).modify_mul8();
      CHECK_AND_ASSERT_EQ(tgc.blinded_asset_ids[i], tx_T);
      crypto::point_t tx_A = crypto::point_t(tx_out_zc.amount_commitment).modify_mul8();
      CHECK_AND_ASSERT_EQ(tgc.amount_commitments[i], tx_A);
      amount_commitments_sum += calculated_A;
      amount_blinding_masks_sum += tgc.amount_blinding_masks[i];
      asset_id_blinding_mask_x_amount_sum += tgc.asset_id_blinding_masks[i] * tgc.amounts[i];
    }
    CHECK_AND_ASSERT_EQ(tgc.amount_commitments_sum,               amount_commitments_sum);
    CHECK_AND_ASSERT_EQ(tgc.amount_blinding_masks_sum,            amount_blinding_masks_sum);
    CHECK_AND_ASSERT_EQ(tgc.asset_id_blinding_mask_x_amount_sum,  asset_id_blinding_mask_x_amount_sum);

    //
    // inputs
    //

    size_t tx_inputs_count = tx.vin.size();
    size_t tx_zc_inputs_count = count_type_in_variant_container<txin_zc_input>(tx.vin);
    size_t tx_bare_inputs_count = count_type_in_variant_container<txin_to_key>(tx.vin);
    CHECK_AND_ASSERT_EQ(tx_inputs_count, tx_zc_inputs_count + tx_bare_inputs_count);
    CHECK_AND_ASSERT_EQ(tx.signatures.size(), tx.vin.size()); // can do this because we shouldn't face additional signature so far

    CHECK_AND_ASSERT_EQ(tgc.pseudo_outs_blinded_asset_ids.size(),             tx_zc_inputs_count);
    CHECK_AND_ASSERT_EQ(tgc.pseudo_outs_plus_real_out_blinding_masks.size(),  tx_zc_inputs_count);
    CHECK_AND_ASSERT_EQ(tgc.real_zc_ins_asset_ids.size(),                     tx_zc_inputs_count);
    CHECK_AND_ASSERT_EQ(tgc.zc_input_amounts.size(),                          tx_zc_inputs_count);

    crypto::point_t pseudo_out_amount_commitments_sum = crypto::c_point_0;

    for(size_t input_index = 0, zc_input_index = 0; input_index < tx.vin.size(); ++input_index)
    {
      const txin_v& in_v = tx.vin[input_index];
      if (in_v.type() == typeid(txin_zc_input))
      {
        CHECK_AND_ASSERT_EQ(tx.signatures[input_index].type(), typeid(ZC_sig));
        const ZC_sig& sig = boost::get<ZC_sig>(tx.signatures[input_index]);

        crypto::point_t sig_pseudo_out_amount_commitment = crypto::point_t(sig.pseudo_out_amount_commitment).modify_mul8();
        crypto::point_t sig_pseudo_out_blinded_asset_id = crypto::point_t(sig.pseudo_out_blinded_asset_id).modify_mul8();

        crypto::point_t pseudo_out_blinded_asset_id_calculated = tgc.real_zc_ins_asset_ids[zc_input_index] + tgc.pseudo_outs_plus_real_out_blinding_masks[zc_input_index] * crypto::c_point_X; // T^P = H_i + r_pi*X + r'_i*X
        CHECK_AND_ASSERT_EQ(sig_pseudo_out_blinded_asset_id, pseudo_out_blinded_asset_id_calculated);
        CHECK_AND_ASSERT_EQ(tgc.pseudo_outs_blinded_asset_ids[zc_input_index], pseudo_out_blinded_asset_id_calculated);
        CHECK_AND_ASSERT_MES(pseudo_out_blinded_asset_id_calculated.is_in_main_subgroup(), false, "pseudo_out_blinded_asset_id_calculated isn't in the main subgroup");
        // cannot be verified:
        // tgc.zc_input_amounts[zc_input_index];                        // ZC only input amounts

        pseudo_out_amount_commitments_sum += sig_pseudo_out_amount_commitment;
        ++zc_input_index;
      }
      else if (in_v.type() == typeid(txin_to_key))
      {
        // do nothing
      }
      else
      {
        // should never get here
        CHECK_AND_ASSERT_MES(false, false, "internal error, unexpected type: " << in_v.type().name());
      }
    }

    // tx secret and public keys
    CHECK_AND_ASSERT_MES(tgc.tx_pub_key_p.is_in_main_subgroup(), false, "tgc.tx_pub_key_p isn't in the main subgroup");
    CHECK_AND_ASSERT_EQ(tgc.tx_pub_key_p.to_public_key(), tgc.tx_key.pub);
    CHECK_AND_ASSERT_EQ(crypto::scalar_t(tgc.tx_key.sec) * crypto::c_point_G, tgc.tx_pub_key_p);

    // no ongoing asset operation
    CHECK_AND_ASSERT_EQ(tgc.ao_asset_id, currency::null_pkey);
    CHECK_AND_ASSERT_EQ(tgc.ao_asset_id_pt, crypto::c_point_0);
    CHECK_AND_ASSERT_EQ(tgc.ao_amount_commitment, crypto::c_point_0);
    CHECK_AND_ASSERT_EQ(tgc.ao_amount_blinding_mask, crypto::c_scalar_0);

    // cannot be verified:
    // tgc.pseudo_out_amount_blinding_masks_sum
    // tgc.real_in_asset_id_blinding_mask_x_amount_sum

    return true;
  }

  //----------------------------------------------------------------------------------------------------
  std::string transform_tx_to_str(const currency::transaction& tx)
  {
    return currency::obj_to_json_str(tx);
  }
  //----------------------------------------------------------------------------------------------------
  transaction transform_str_to_tx(const std::string& tx_str)
  {
    CHECK_AND_ASSERT_THROW_MES(false, "transform_str_to_tx shoruld never be called");
    return transaction();
  }


  tx_destination_entry::tx_destination_entry(uint64_t a, const std::list<account_public_address>& addr_)
    : amount(a)
    , minimum_sigs(addr_.size()) 
  {
    for(const auto& ad: addr_)
      addr.push_back(ad);
  }
  tx_destination_entry::tx_destination_entry(uint64_t a, const std::list<account_public_address>& addr_, const crypto::public_key& aid)
    : amount(a)
    , minimum_sigs(addr_.size())
    , asset_id(aid) 
  {
    for (const auto& ad : addr_)
      addr.push_back(ad);
  }
  //---------------------------------------------------------------------------------
  bool check_single_tx_range_proofs(const transaction& tx, const crypto::hash& tx_id)
  {
    std::vector<zc_outs_range_proofs_with_commitments> range_proofs_agregated;

    CHECK_AND_ASSERT_MES(collect_rangeproofs_data_from_tx(tx, tx_id, range_proofs_agregated), false, "tx " << tx_id << ": collect_rangeproofs_data_from_tx failed");

    CHECK_AND_ASSERT_MES(verify_multiple_zc_outs_range_proofs(range_proofs_agregated), false, "tx " << tx_id << " has invalid range proofs");

    return true;
  }
} // namespace currency

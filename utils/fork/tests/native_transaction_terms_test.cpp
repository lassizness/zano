// Standalone regression test for the fixed transaction type rules.
// Build with the native protocol branch's usual core headers and libraries.
#include "../../../src/currency_core/native_transaction_terms.h"
#include "../../../src/currency_core/currency_format_utils_transactions.h"
#include "../../../src/currency_core/currency_format_utils.h"
#include "../../../src/common/base58.h"
#include <boost/mpl/size.hpp>

using namespace currency;
using namespace currency::native_transaction_terms;

static_assert(type_terms_traits<tx_out_zarcanum>::permitted == many);
static_assert(boost::mpl::size<txin_v::types>::value == 2);
static_assert(boost::mpl::size<tx_out_v::types>::value == 1);
static_assert(boost::mpl::size<signature_v::types>::value == 2);
static_assert(type_terms_traits<zc_balance_proof>::permitted == one);
static_assert(type_terms_traits<zc_outs_range_proof>::permitted == one);
static_assert(type_terms_traits<zc_asset_surjection_proof>::permitted == one);
static_assert(type_terms_traits<zarcanum_sig>::permitted == many);
static_assert(type_terms_traits<asset_descriptor_operation>::permitted == one);

template<class Variant>
bool rejects_removed_tag(unsigned char tag)
{
  std::istringstream input(std::string(1, static_cast<char>(tag)) + std::string(128, '\0'));
  binary_archive<false> archive(input);
  Variant decoded{};
  const bool rejected = !::do_serialize(archive, decoded);
  input.clear();
  return rejected && input.tellg() == std::streampos(1); // no legacy payload bytes read
}

// These are isolated balance/surjection proof fixtures, not complete blocks
// or signed spend transactions. They exercise the exact native commitment
// equations and the distinct PoW, transfer and Zarcanum stake proof paths.
enum class native_proof_mode { pow, transfer, pos };

bool check_native_proof_fixture(native_proof_mode mode)
{
  const bool confidential = mode != native_proof_mode::pow;
  const bool coinbase = mode != native_proof_mode::transfer;
  const uint64_t reward = coinbase ? 10 : 0;
  const uint64_t input_amount = confidential ? 100 : 0;
  const uint64_t fee_amount = coinbase ? 0 : 1;
  const uint64_t output_amount = reward + input_amount - fee_amount;
  const crypto::scalar_t amount_mask(uint64_t(7));
  const crypto::scalar_t out_asset_mask(uint64_t(mode == native_proof_mode::transfer ? 11 : 0));
  const crypto::scalar_t in_asset_mask(uint64_t(confidential ? 13 : 0));

  transaction tx{};
  tx_generation_context ogc{};
  const auto signer = keypair::generate();
  ogc.set_tx_key(signer);
  tx.extra.emplace_back(signer.pub);
  if (coinbase)
    tx.vin.emplace_back(txin_gen{});
  else
  {
    zarcanum_tx_data_v1 fee{};
    fee.fee = fee_amount;
    tx.extra.emplace_back(fee);
  }

  const auto H = native_coin_asset_id_pt;
  const auto blinded_out = H + out_asset_mask * crypto::c_point_X;
  const auto out_commitment = crypto::scalar_t(output_amount) * blinded_out + amount_mask * crypto::c_point_G;
  tx_out_zarcanum out{};
  out.blinded_asset_id = (crypto::c_scalar_1div8 * blinded_out).to_public_key();
  out.amount_commitment = (crypto::c_scalar_1div8 * out_commitment).to_public_key();
  out.stealth_address = signer.pub;
  out.concealing_point = signer.pub;
  tx.vout.emplace_back(out);
  ogc.asset_ids.emplace_back(H);
  ogc.amounts.emplace_back(crypto::scalar_t(output_amount));
  ogc.amount_commitments.emplace_back(out_commitment);
  ogc.amount_blinding_masks.emplace_back(amount_mask);
  ogc.blinded_asset_ids.emplace_back(blinded_out);
  ogc.asset_id_blinding_masks.emplace_back(out_asset_mask);
  ogc.amount_commitments_sum = out_commitment;
  ogc.amount_blinding_masks_sum = amount_mask;
  ogc.asset_id_blinding_mask_x_amount_sum = crypto::scalar_t(output_amount) * out_asset_mask;

  if (confidential)
  {
    txin_zc_input in{};
    in.k_image = crypto::key_image{};
    tx.vin.emplace_back(in);
    const auto source_asset_id = H + in_asset_mask * crypto::c_point_X;
    const auto pseudo_commitment = crypto::scalar_t(input_amount) * source_asset_id + amount_mask * crypto::c_point_G;
    ogc.pseudo_out_amount_commitments_sum = pseudo_commitment;
    ogc.real_in_asset_id_blinding_mask_x_amount_sum = crypto::scalar_t(input_amount) * in_asset_mask;
    ogc.real_zc_ins_asset_ids.emplace_back(H);
    if (mode == native_proof_mode::pos)
    {
      // Zarcanum's pseudo asset ID is explicit H even when the stake's
      // amount commitment includes its original asset blinding.
      ogc.pseudo_outs_blinded_asset_ids.emplace_back(H);
      ogc.pseudo_outs_plus_real_out_blinding_masks.emplace_back(crypto::scalar_t(uint64_t(0)));
      zarcanum_sig sig{};
      sig.pseudo_out_amount_commitment = (crypto::c_scalar_1div8 * pseudo_commitment).to_public_key();
      tx.signatures.emplace_back(sig);
    }
    else
    {
      ogc.pseudo_outs_blinded_asset_ids.emplace_back(source_asset_id);
      ogc.pseudo_outs_plus_real_out_blinding_masks.emplace_back(in_asset_mask);
      ZC_sig sig{};
      sig.pseudo_out_amount_commitment = (crypto::c_scalar_1div8 * pseudo_commitment).to_public_key();
      sig.pseudo_out_blinded_asset_id = (crypto::c_scalar_1div8 * source_asset_id).to_public_key();
      tx.signatures.emplace_back(sig);
    }
  }

  const auto context_hash = get_transaction_prefix_hash(tx);
  if (!generate_tx_balance_proof(context_hash, ogc, reward, tx) ||
      !check_tx_balance(tx, context_hash, reward) ||
      !generate_asset_surjection_proof(context_hash, mode == native_proof_mode::pow, ogc, tx) ||
      !verify_asset_surjection_proof(tx, context_hash) ||
      !generate_zc_outs_range_proof(context_hash, ogc, tx))
    return false;
  std::vector<zc_outs_range_proofs_with_commitments> native_ranges;
  if (!collect_rangeproofs_data_from_tx(tx, context_hash, native_ranges) ||
      !verify_multiple_zc_outs_range_proofs(native_ranges))
    return false;

  // A burn output is detectable by its null stealth key, not by a clear
  // amount. The decoy filter continues to recognize it.
  auto burned = out;
  burned.stealth_address = null_pkey;
  if (is_out_burned(out) || !is_out_burned(burned))
    return false;

  transaction duplicate_range = tx;
  for (const auto& proof : tx.proofs)
      if (boost::get<zc_outs_range_proof>(&proof))
        duplicate_range.proofs.push_back(proof);
  std::vector<zc_outs_range_proofs_with_commitments> duplicate_ranges;
  if (validate_native_transaction_types(duplicate_range) ||
      collect_rangeproofs_data_from_tx(duplicate_range, context_hash, duplicate_ranges))
    return false;
  transaction duplicate_balance = tx;
  for (const auto& proof : tx.proofs)
      if (boost::get<zc_balance_proof>(&proof))
        duplicate_balance.proofs.push_back(proof);
  if (check_tx_balance(duplicate_balance, context_hash, reward))
    return false;
  transaction unexpected_surjection = tx;
  if (confidential)
  {
    for (const auto& proof : tx.proofs)
      if (boost::get<zc_asset_surjection_proof>(&proof))
        unexpected_surjection.proofs.push_back(proof);
  }
  else
    unexpected_surjection.proofs.emplace_back(zc_asset_surjection_proof{});
  if (verify_asset_surjection_proof(unexpected_surjection, context_hash))
    return false;

  transaction altered = tx;
  boost::get<tx_out_zarcanum>(altered.vout[0]).amount_commitment =
    (crypto::c_scalar_1div8 * (out_commitment + H)).to_public_key();
  if (check_tx_balance(altered, context_hash, reward))
    return false;

  // Every output must be covered by the range/balance proofs. Duplicating
  // a valid output without rebuilding the proofs must not be accepted.
  transaction duplicated_output = tx;
  duplicated_output.vout.push_back(out);
  std::vector<zc_outs_range_proofs_with_commitments> range_proofs;
  if (check_tx_balance(duplicated_output, context_hash, reward) ||
      collect_rangeproofs_data_from_tx(duplicated_output, context_hash, range_proofs))
    return false;

  // A modified asset commitment must not pass the surjection proof.
  transaction changed_asset = tx;
  boost::get<tx_out_zarcanum>(changed_asset.vout[0]).blinded_asset_id =
    (crypto::c_scalar_1div8 * (blinded_out + crypto::c_point_X)).to_public_key();
  if (verify_asset_surjection_proof(changed_asset, context_hash))
    return false;

  return true;
}

struct fixed_version_fixture
{
  uint64_t payload = 42;
  BEGIN_SERIALIZE_OBJECT()
    VERSION(1)
    FIELD(payload)
  END_SERIALIZE()
};

int main()
{
  fixed_version_fixture fixture{}, decoded{};
  std::string versioned_blob;
  if (!t_serializable_object_to_blob(fixture, versioned_blob) || versioned_blob.empty() ||
      static_cast<unsigned char>(versioned_blob.front()) != 1 ||
      !t_unserializable_object_from_blob(decoded, versioned_blob) || decoded.payload != fixture.payload)
    return 40;
  for (char rejected : {char(0), char(2)})
  {
    versioned_blob.front() = rejected;
    if (t_unserializable_object_from_blob(decoded, versioned_blob))
      return 41;
  }

  // Removed tags must be rejected before attempting to decode their payload.
  if (!rejects_removed_tag<txin_v>(1) ||
      !rejects_removed_tag<txin_v>(2) ||
      !rejects_removed_tag<tx_out_v>(36) ||
      !rejects_removed_tag<tx_out_v>(38) ||
      !rejects_removed_tag<signature_v>(42) ||
      !rejects_removed_tag<txout_ref_v>(25) ||
      !rejects_removed_tag<signature_v>(44))
    return 26;
  for (unsigned char tag : {8, 14, 20, 27, 29, 30, 31, 32, 73})
    if (!rejects_removed_tag<payload_items_v>(tag))
      return 27;
  if (!rejects_removed_tag<txin_v>(65) ||
      !rejects_removed_tag<tx_out_v>(66) ||
      !rejects_removed_tag<signature_v>(67) ||
      !rejects_removed_tag<proof_v>(76) ||
      !rejects_removed_tag<proof_v>(77))
    return 28;

  // The numeric-only reference keeps its original tag and byte order.
  txout_ref_v numeric_ref{uint64_t(0x0102030405060708ULL)};
  const std::string expected_ref("\x1a\x08\x07\x06\x05\x04\x03\x02\x01", 9);
  std::string actual_ref;
  if (!t_serializable_object_to_blob(numeric_ref, actual_ref) || actual_ref != expected_ref)
    return 29;
  txout_ref_v decoded_ref{};
  if (!t_unserializable_object_from_blob(decoded_ref, expected_ref) ||
      boost::get<uint64_t>(decoded_ref) != 0x0102030405060708ULL)
    return 30;

  // Alias updates sign the same modern payload as the native codec.
  extra_alias_entry alias{};
  alias.m_alias = "nativealias";
  alias.m_text_comment = "native comment";
  const auto unsigned_hash = get_object_hash(alias);
  if (get_sign_buff_hash_for_alias_update(alias) != unsigned_hash)
    return 31;
  alias.m_sign.emplace_back(crypto::signature{});
  if (get_sign_buff_hash_for_alias_update(alias) != unsigned_hash)
    return 32;
  alias.m_address.flags ^= ACCOUNT_PUBLIC_ADDRESS_FLAG_AUDITABLE;
  if (get_sign_buff_hash_for_alias_update(alias) == unsigned_hash)
    return 33;
  alias.m_sign.clear();
  const auto signer = keypair::generate();
  if (!sign_extra_alias_entry(alias, signer.pub, signer.sec) ||
      alias.m_sign.size() != 1 ||
      !crypto::check_signature(get_sign_buff_hash_for_alias_update(alias), signer.pub, alias.m_sign.front()))
    return 37;
  alias.m_address.flags ^= ACCOUNT_PUBLIC_ADDRESS_FLAG_AUDITABLE;
  if (crypto::check_signature(get_sign_buff_hash_for_alias_update(alias), signer.pub, alias.m_sign.front()))
    return 38;
  alias.m_sign.clear();
  payload_items_v modern_alias{alias};
  std::string alias_wire;
  if (!t_serializable_object_to_blob(modern_alias, alias_wire))
    return 34;
  payload_items_v decoded_alias{};
  if (!t_unserializable_object_from_blob(decoded_alias, alias_wire) ||
      get_object_hash(boost::get<extra_alias_entry>(decoded_alias)) != get_object_hash(alias))
    return 35;
  if (!check_native_proof_fixture(native_proof_mode::pow)) return 39;
  if (!check_native_proof_fixture(native_proof_mode::transfer)) return 40;
  if (!check_native_proof_fixture(native_proof_mode::pos)) return 41;

  // Type validation is intentionally narrower than overall transaction validity.
  transaction tx{};
  txin_zc_input zc_input{};
  zc_input.k_image = crypto::key_image{};
  tx.vin.emplace_back(zc_input);
  tx.vout.emplace_back(tx_out_zarcanum{});
  tx.vout.emplace_back(tx_out_zarcanum{});
  tx.extra.emplace_back(crypto::public_key{});
  if (!validate_native_transaction_types(tx)) return 1;

  transaction duplicate = tx;
  duplicate.extra.emplace_back(crypto::public_key{});
  if (validate_native_transaction_types(duplicate)) return 2;

  transaction wrong_container = tx;
  wrong_container.attachment.emplace_back(tx_comment{});
  if (validate_native_transaction_types(wrong_container)) return 3;

  transaction duplicate_generation = tx;
  duplicate_generation.vin.emplace_back(txin_gen{});
  duplicate_generation.vin.emplace_back(txin_gen{});
  if (validate_native_transaction_types(duplicate_generation)) return 4;

  // Raw plaintext, obsolete frames and missing sender metadata are not native payloads.
  transaction plaintext = tx;
  tx_comment comment{};
  comment.comment = "native private comment";
  plaintext.extra.emplace_back(comment);
  if (validate_native_transaction_types(plaintext)) return 50;
  account_base sender, recipient, unrelated, restored;
  sender.generate();
  recipient.generate();
  unrelated.generate();
  const auto plain_seed = sender.get_seed_phrase("");
  const auto protected_seed = sender.get_seed_phrase("native-test-password");
  if (!restored.restore_from_seed_phrase(plain_seed, "") ||
      restored.get_public_address() != sender.get_public_address() ||
      !restored.restore_from_seed_phrase(protected_seed, "native-test-password") ||
      restored.get_public_address() != sender.get_public_address() ||
      restored.restore_from_seed_phrase(protected_seed, "wrong-password")) return 51;
  const auto payload_key = keypair::generate();
  transaction encrypted = tx;
  encrypted.extra.clear();
  encrypted.extra.emplace_back(payload_key.pub);
  encrypted.extra.emplace_back(comment);
  tx_service_attachment service{};
  service.service_id = "native-test";
  service.instruction = "private";
  service.body = "confidential attachment";
  service.flags = TX_SERVICE_ATTACHMENT_ENCRYPT_BODY | TX_SERVICE_ATTACHMENT_ENCRYPT_BODY_ISOLATE_AUDITABLE;
  encrypted.attachment.emplace_back(service);
  encrypt_payload_items(encrypted, sender.get_keys(), recipient.get_public_address(), payload_key);
  if (!validate_native_transaction_types(encrypted)) return 52;
  auto contains_clear = [&](bool incoming, const account_base& account, const transaction& tst, bool expected_comment, bool expected_service)
  {
    std::vector<payload_items_v> items;
    decrypt_payload_items(incoming, tst, account.get_keys(), items);
    bool got_comment = false, got_service = false;
    for (const auto& item : items)
    {
      if (const auto* c = boost::get<tx_comment>(&item))
        got_comment = c->comment == comment.comment;
      if (const auto* a = boost::get<tx_service_attachment>(&item))
        got_service = a->body == service.body;
    }
    return got_comment == expected_comment && got_service == expected_service;
  };
  if (!contains_clear(true, recipient, encrypted, true, true) ||
      !contains_clear(false, sender, encrypted, true, true) ||
      !contains_clear(true, unrelated, encrypted, false, false)) return 53;
  transaction corrupt_payload = encrypted;
  boost::get<tx_service_attachment>(corrupt_payload.attachment.front()).body.back() ^= 1;
  if (!contains_clear(true, recipient, corrupt_payload, true, false)) return 54;
  recipient.make_account_watch_only();
  if (!contains_clear(true, recipient, encrypted, true, false)) return 55;

  // Old gateway address prefixes must not be accepted as spend destinations.
  constexpr uint64_t retired_gateway_prefix = 0x5d05, retired_integrated_gateway_prefix = 0x5d06;
  const auto key = crypto::c_point_G.to_public_key();
  const std::string valid_key_bytes(reinterpret_cast<const char*>(&key), sizeof(key));
  const std::string valid_address_body = valid_key_bytes + valid_key_bytes;
  const auto gateway_address = tools::base58::encode_addr(retired_gateway_prefix, valid_address_body);
  const auto gateway_integrated_address = tools::base58::encode_addr(retired_integrated_gateway_prefix, valid_address_body + std::string(8, 'a'));
  address_v parsed_address{};
  payment_id_t payment_id{};
  if (gateway_address.empty() || gateway_integrated_address.empty() ||
      get_account_address_and_payment_id_from_str(parsed_address, payment_id, gateway_address) ||
      get_account_address_and_payment_id_from_str(parsed_address, payment_id, gateway_integrated_address)) return 5;

  // Retired payment and external custody services must be rejected in both containers.
  for (const char* service : {"P", "W"})
  {
    tx_service_attachment retired{};
    retired.service_id = service;
    transaction retired_extra = tx;
    retired_extra.extra.emplace_back(retired);
    if (validate_native_transaction_types(retired_extra)) return 42;
    transaction retired_attachment = tx;
    retired_attachment.attachment.emplace_back(retired);
    if (validate_native_transaction_types(retired_attachment)) return 43;
  }
  if (get_account_address_and_payment_id_from_str(parsed_address, payment_id,
      "0x0000000000000000000000000000000000000001")) return 45;
  tx_service_attachment other_service{};
  other_service.service_id = "native-test";
  transaction service_tx = tx;
  service_tx.attachment.emplace_back(other_service);
  if (!validate_native_transaction_types(service_tx)) return 44;

  // Native integrated addresses must round-trip exactly eight nonzero
  // bytes, for compact and auditable accounts alike.
  const payment_id_t native_pid = convert_payment_id(UINT64_C(0xfedcba9876543210));
  for (uint8_t flags : {uint8_t(0), uint8_t(ACCOUNT_PUBLIC_ADDRESS_FLAG_AUDITABLE)})
  {
    account_public_address account{};
    account.spend_public_key = key;
    account.view_public_key = key;
    account.flags = flags;
    const auto integrated = get_account_address_as_str(account, native_pid);
    if (integrated.empty() ||
        !get_account_address_and_payment_id_from_str(parsed_address, payment_id, integrated) ||
        boost::get<account_public_address>(parsed_address) != account ||
        payment_id != native_pid)
      return 45;
    const auto plain = get_account_address_as_str(account);
    if (!get_account_address_and_payment_id_from_str(parsed_address, payment_id, plain) ||
        !payment_id.empty())
      return 46;
  }
  for (size_t len : {0u, 1u, 7u, 9u, 128u})
  {
    const auto malformed_address = tools::base58::encode_addr(
      CURRENCY_PUBLIC_INTEG_ADDRESS_BASE58_PREFIX, valid_address_body + std::string(len, 'a'));
    if (get_account_address_and_payment_id_from_str(parsed_address, payment_id, malformed_address))
      return 47;
  }
  const auto zero_pid_address = tools::base58::encode_addr(
    CURRENCY_PUBLIC_INTEG_ADDRESS_BASE58_PREFIX, valid_address_body + std::string(8, '\0'));
  if (get_account_address_and_payment_id_from_str(parsed_address, payment_id, zero_pid_address))
    return 48;

  transaction duplicate_proof = tx;
  duplicate_proof.proofs.emplace_back(zc_balance_proof{});
  duplicate_proof.proofs.emplace_back(zc_balance_proof{});
  if (validate_native_transaction_types(duplicate_proof)) return 6;

  transaction modern_pos{};
  modern_pos.vin.emplace_back(txin_gen{});
  modern_pos.vin.emplace_back(zc_input);
  modern_pos.vout.emplace_back(tx_out_zarcanum{});
  modern_pos.signatures.emplace_back(zarcanum_sig{});
  if (!validate_native_transaction_types(modern_pos)) return 7;
  // This is a wire-format test, not a balance-proof test.
  blobdata encoded;
  if (!tx_to_blob(tx, encoded) || encoded.empty() || static_cast<unsigned char>(encoded.front()) != 1) return 8;
  transaction decoded_tx{};
  if (!parse_and_validate_tx_from_blob(encoded, decoded_tx) ||
      decoded_tx.version != 1 || tx_to_blob(decoded_tx) != encoded) return 9;
  for (unsigned char version : {0, 2, 3, 4, 7})
  {
    auto wrong = encoded;
    wrong.front() = static_cast<char>(version);
    if (parse_and_validate_tx_from_blob(wrong, decoded_tx)) return 10;
  }
  block blk{};
  blk.miner_tx = tx;
  if (blk.major_version != 1 || blk.minor_version != 0 ||
      tx_out_zarcanum{}.version != 1) return 11;
  tx_source_entry source{};
  if (source.is_zc()) return 14;
  source.outputs.emplace_back();
  source.real_output = 0;
  source.outputs.back().concealing_point = native_coin_asset_id;
  if (!source.is_zc()) return 15;
  // Anchors are ordinary, fee-paying confidential transactions. Verify that
  // the root is included in the serialized/hash-committed transaction prefix.
  const std::string root_hex(64, 'a');
  extra_user_data data{};
  if (!native_proof_anchor::make_userdata(root_hex, data)) return 16;
  transaction anchored = tx;
  anchored.extra.emplace_back(data);
  if (validate_native_transaction_types(anchored)) return 17; // missing fee
  zarcanum_tx_data_v1 fee{};
  fee.fee = 1;
  anchored.extra.emplace_back(fee);
  if (!validate_native_transaction_types(anchored)) return 18;
  native_proof_anchor::root_type decoded_root{};
  if (native_proof_anchor::read(anchored, decoded_root) != native_proof_anchor::status::present ||
      proof_anchor_codec::to_hex(decoded_root) != root_hex) return 19;
  auto anchored_blob = tx_to_blob(anchored);
  if (!parse_and_validate_tx_from_blob(anchored_blob, decoded_tx) ||
      native_proof_anchor::read(decoded_tx, decoded_root) != native_proof_anchor::status::present ||
      proof_anchor_codec::to_hex(decoded_root) != root_hex) return 20;
  transaction altered = anchored;
  boost::get<extra_user_data>(altered.extra[1]).buff.back() ^= 1;
  if (get_transaction_hash(altered) == get_transaction_hash(anchored)) return 21;
  transaction malformed = anchored;
  boost::get<extra_user_data>(malformed.extra[1]).buff.pop_back();
  if (validate_native_transaction_types(malformed)) return 22;
  transaction coinbase_anchor = modern_pos;
  coinbase_anchor.extra.emplace_back(data);
  coinbase_anchor.extra.emplace_back(fee);
  if (validate_native_transaction_types(coinbase_anchor)) return 23;
  transaction separate = anchored;
  etc_tx_details_flags flags{};
  flags.v = TX_FLAG_SIGNATURE_MODE_SEPARATE;
  separate.extra.emplace_back(flags);
  if (validate_native_transaction_types(separate)) return 24;
  transaction double_anchor = anchored;
  double_anchor.extra.emplace_back(data);
  if (validate_native_transaction_types(double_anchor)) return 25;
  return 0;
}

// Standalone regression test for the fixed transaction type rules.
// Build with the native protocol branch's usual core headers and libraries.
#include "../../../src/currency_core/native_transaction_terms.h"

using namespace currency;
using namespace currency::native_transaction_terms;

static_assert(type_terms_traits<tx_out_zarcanum>::permitted == many);
static_assert(type_terms_traits<tx_out_bare>::permitted == no);
static_assert(type_terms_traits<tx_out_gateway>::permitted == no);
static_assert(type_terms_traits<txin_gateway>::permitted == no);
static_assert(type_terms_traits<gateway_address_descriptor_operation>::permitted == no);
static_assert(type_terms_traits<zc_balance_proof>::permitted == one);
static_assert(type_terms_traits<zc_outs_range_proof>::permitted == many);
static_assert(type_terms_traits<zarcanum_sig>::permitted == many);
static_assert(type_terms_traits<asset_descriptor_operation>::permitted == one);

int main()
{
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

  transaction bare_output = tx;
  bare_output.vout.emplace_back(tx_out_bare{});
  if (validate_native_transaction_types(bare_output)) return 4;

  transaction gateway = tx;
  gateway.vin.emplace_back(txin_gateway{});
  if (validate_native_transaction_types(gateway)) return 5;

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
  return 0;
}

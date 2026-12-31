// Copyright (c) 2022-2024 Zano Project
// Copyright (c) 2022-2024 sowle (val@zano.org, crypto.sowle@gmail.com)
// Distributed under the MIT/X11 software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.
//
// This file contains the active extended d/v-CLSAG implementation (s.a. https://github.com/hyle-team/docs/blob/master/zano/dv-CLSAG-extension/ by sowle)
//
#pragma once
#include "crypto-sugar.h"

namespace crypto
{
  // d/v-CLSAG implementation
  // See the whitepaper: https://hyle-team.github.io/docs/zano/dv-CLSAG-extension/dv-CLSAG-extension.pdf
  // Review by Cypher Stack: https://github.com/cypherstack/zano-clsag-review
  // -- sowle
  //



  //
  // 3/2-CLSAG
  //


  // 3/2-CLSAG signature (with respect to the group element G, G, X -- that's why 'GGX')
  struct CLSAG_GGX_signature
  {
    scalar_t      c;
    scalar_vec_t  r_g;  // for G-components (layers 0, 1),    size = size of the ring
    scalar_vec_t  r_x;  // for X-component  (layer 2),        size = size of the ring
    public_key    K1;   // auxiliary key image for layer 1 (G)
    public_key    K2;   // auxiliary key image for layer 2 (X)
  };

  struct CLSAG_GGX_input_ref_t
  {
    CLSAG_GGX_input_ref_t(const public_key& stealth_address, const public_key& amount_commitment, const public_key& blinded_asset_id)
      : stealth_address(stealth_address), amount_commitment(amount_commitment), blinded_asset_id(blinded_asset_id)
    {}

    const public_key& stealth_address;
    const public_key& amount_commitment; // A, premultiplied by 1/8
    const public_key& blinded_asset_id; // T, premultiplied by 1/8
  };

  // pseudo_out_amount_commitment -- not premultiplied by 1/8
  // pseudo_out_asset_id         -- not premultiplied by 1/8
  bool generate_CLSAG_GGX(const hash& m, const std::vector<CLSAG_GGX_input_ref_t>& ring, const point_t& pseudo_out_amount_commitment, const point_t& pseudo_out_asset_id, const key_image& ki,
    const scalar_t& secret_0_xp, const scalar_t& secret_1_f, const scalar_t& secret_2_t, uint64_t secret_index, CLSAG_GGX_signature& sig);

  // pseudo_out_amount_commitment -- premultiplied by 1/8
  // pseudo_out_asset_id         -- premultiplied by 1/8
  // may throw an exception TODO @#@# make sure it's okay
  bool verify_CLSAG_GGX(const hash& m, const std::vector<CLSAG_GGX_input_ref_t>& ring, const public_key& pseudo_out_amount_commitment,
    const public_key& pseudo_out_asset_id, const key_image& ki, const CLSAG_GGX_signature& sig);




  //
  // 5/2-CLSAG
  //


  // 5/2-CLSAG signature (with respect to the group element G, G, X, X, G -- that's why 'GGXXG')
  struct CLSAG_GGXXG_signature
  {
    scalar_t      c;
    scalar_vec_t  r_g;  // for G-components (layers 0, 1, 4), size = size of the ring
    scalar_vec_t  r_x;  // for X-component  (layers 2, 3),    size = size of the ring
    public_key    K1;   // auxiliary key image for layer 1 (G)
    public_key    K2;   // auxiliary key image for layer 2 (X)
    public_key    K3;   // auxiliary key image for layer 2 (X)
    public_key    K4;   // auxiliary key image for layer 3 (G)
  };

  struct CLSAG_GGXXG_input_ref_t : public CLSAG_GGX_input_ref_t
  {
    CLSAG_GGXXG_input_ref_t(const public_key& stealth_address, const public_key& amount_commitment, const public_key& blinded_asset_id, const public_key& concealing_point)
      : CLSAG_GGX_input_ref_t(stealth_address, amount_commitment, blinded_asset_id)
      , concealing_point(concealing_point)
    {}

    const public_key& concealing_point; // Q, premultiplied by 1/8
  };

  // pseudo_out_amount_commitment -- not premultiplied by 1/8
  // pseudo_out_asset_id          -- not premultiplied by 1/8
  // extended_amount_commitment   -- not premultiplied by 1/8
  bool generate_CLSAG_GGXXG(const hash& m, const std::vector<CLSAG_GGXXG_input_ref_t>& ring, const point_t& pseudo_out_amount_commitment, const point_t& pseudo_out_blinded_asset_id, const point_t& extended_amount_commitment, const key_image& ki,
    const scalar_t& secret_0_xp, const scalar_t& secret_1_f, const scalar_t& secret_2_r, const scalar_t& secret_3_x, const scalar_t& secret_4_q, uint64_t secret_index, CLSAG_GGXXG_signature& sig);

  // pseudo_out_amount_commitment -- premultiplied by 1/8
  // pseudo_out_asset_id          -- premultiplied by 1/8
  // extended_amount_commitment   -- premultiplied by 1/8
  // may throw an exception TODO @#@# make sure it's okay
  bool verify_CLSAG_GGXXG(const hash& m, const std::vector<CLSAG_GGXXG_input_ref_t>& ring, const public_key& pseudo_out_amount_commitment, const public_key& pseudo_out_blinded_asset_id, const public_key& extended_amount_commitment, const key_image& ki,
    const CLSAG_GGXXG_signature& sig);


} // namespace crypto

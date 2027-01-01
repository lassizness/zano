#!/usr/bin/env bash
# Protect production sources against accidental restoration of retired paths.
set -euo pipefail
root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../../.." && pwd)"
cd "$root"
retired=(
  src/common/db_backend_selector.h
  src/common/db_backend_selector.cpp
  src/common/db_backend_mdbx.h
  src/common/db_backend_mdbx.cpp
  contrib/db/libmdbx
  src/common/ntp.h
  src/common/ntp.cpp
  src/common/miniupnp_helper.h
  contrib/miniupnp
  src/crypto/chacha.h
  src/crypto/chacha.c
  src/crypto/wallet_kdf.h
  src/common/encryption_filter.h
  src/common/encryption_filter.cpp
  src/common/pre_download.h
  src/gui
  src/common/extension_http_origin_verifier.h
  tests/core_tests
  tests/functional_tests
  tests/performance_tests
  tests/gtest
  utils/Zano.desktop
  utils/JS
  utils/test_api_files
  utils/munin_plugins
  resources
  governance
  src/wallet/wrap_service.h
  src/p2p/maintainers_info_boost_serialization.h
  src/p2p/p2p_networks.h
  src/currency_core/genesis.cpp
  src/currency_core/genesis.h
  src/crypto/chacha8_stream.c
  src/crypto/chacha8_stream.h
  utils/premine_config.json
  src/currency_core/checkpoints.h
  src/currency_core/checkpoints.cpp
  src/currency_core/checkpoints_create.h
  utils/fork/configure-devnet.py
  utils/fork/tests/configure_devnet_test.py
  utils/fork/tests/legacy_boundary_test.py
  utils/build_changelog.py
)
for path in "${retired[@]}"; do
  [[ ! -e "$path" ]] || { echo "Retired path restored: $path" >&2; exit 1; }
done
retired_pattern='\b(hardfork_id|ALLOW_DEBUG_COMMANDS|COMMAND_RPC_GET_RANDOM_OUTS[[:alnum:]_]*|COMMAND_RPC_GET_RANDOM_OUTPUTS[[:alnum:]_]*|m_return_legacy_full|m_return_compact|m_client_version|maintainers_entry|wrap_service|global_whitelist|pre_download|chacha8|chacha_crypt_legacy|generate_chacha_key_legacy|unlock_time|SEED_PHRASE_V1_WORDS_COUNT|ZANO_ACCESS_TOKEN|ZANO_EXTENSION_HTTP_ORIGIN_ID|RPC_INTERNAL_UI_CONTEXT|arg_unsecure_disable_extension_id_check|GUI_IPC_MESSAGE_CHANNEL_NAME|GUI_CONFIG_FILENAME|cn_fast_hash_old|account_public_address_old|tx_out_zarcanum_v1|etc_tx_time|BLOCKCHAIN_HEIGHT_FOR_POS_STRICT_SEQUENCE_LIMITATION|POS_START_HEIGHT|pos_minimum_heigh|minimum_peer_build|WALLET_KDF_ALGO_NONE|WALLET_FILE_LAST_SUPPORTED_VERSION|COMMAND_RPC_SUBMITBLOCK2|debug_remote_node_mode|arg_disable_ntp|arg_disable_upnp|amount_for_global_output_index|amount_gindex_to_transfer_id|outs_index_stat|gindex_lookup_table|ADD_HARDCODED_SEED_NODE)\b|(get_random_outs[[:alnum:]_]*\.bin|--no-predownload|\bget_a_to_b_relative_cumulative_difficulty[[:space:]]*\()|\b(checkpoints|m_checkpoints|m_is_in_checkpoint_zone|m_non_pruning_mode_enabled|arg_non_pruning_mode|m_is_irreverseble_prunning_on|last_checkpoint_height|non_pruning_mode_enabled|unsecure_disable_tx_validation_on_addition|m_unsecure_disable_tx_validation_on_addition|DBG_NETWORK_DIFFICULTY|DBG_CORE_ALWAYS_SYNCRONIZED|TX_POOL_USE_UNSECURE_TEST_FUNCTIONS|TEST_FAST_EMISSION_CURVE|ignore_pow_ts_check|pcustom_fill_block_template_func|fill_block_template_func_t|test_generator|arg_rpc_ignore_offline_status|m_ignore_offline_status|arg_unsecure_no_auth|arg_allow_weak_password|m_allow_weak_password|sig_format|CLSAG_GG_signature|CLSAG_GG_signature_serialized|CLSAG_GG_input_ref_t|CLSAG_GGXG_signature|CLSAG_GGXG_input_ref_t|generate_CLSAG_GG|verify_CLSAG_GG|generate_CLSAG_GGXG|verify_CLSAG_GGXG|arg_stratum_always_online|m_is_core_always_online|parse_client_version|parse_client_version_build_number|check_remote_client_version|m_build_number|service_entries_permanent|BOOST_END_VERSION_UNDER|END_VERSION_UNDER|BOOST_CHAIN_TRANSITION_VER|BOOST_CHAIN_TRANSITION_IF_COND_TRUE|CHAIN_TRANSITION_VER|FIELD_TRANSITION_VER|push_alias_info_to_extra_according_to_hf_status|zano_tx_unsigned|Zano_export|ZANO_NON_PRUNING_MODE)\b'
# grep uses extended regular expressions and GNU word boundaries, not Python.
if grep -RInE --include='*.cpp' --include='*.h' --include='*.hpp' --include='*.c' --include='*.inl' "$retired_pattern" src; then
  echo "Retired production symbols restored" >&2
  exit 1
else
  code=$?
  [[ $code == 1 ]] || exit "$code"
fi
for name in cryptoplatformd cryptoplatform-wallet cryptoplatform-tool; do
  grep -Fq "OUTPUT_NAME \"$name\"" src/CMakeLists.txt
done
grep -Eq '^#define CURRENT_TRANSACTION_VERSION[[:space:]]+1$' src/currency_core/currency_config.h
grep -Eq '^#define CURRENT_BLOCK_MAJOR_VERSION[[:space:]]+1$' src/currency_core/currency_config.h
if grep -iE 'Python3|python3|\.py([[:space:]"]|$)' CMakeLists.txt utils/fork/build-local.sh utils/fork/tests/CMakeLists.txt; then
  echo "Python build dependency restored" >&2
  exit 1
fi
# Main and both alternative reference paths must retain the shared validator.
grep -Fq 'validate_ring_reference(out_zc, verified_input' src/currency_core/blockchain_storage.h
grep -Fq 'validate_ring_reference(out, input_v, source_version, source_height' src/currency_core/blockchain_storage.cpp
grep -Fq 'add_output_to_the_ring(entry.output, CURRENT_TRANSACTION_VERSION,' src/currency_core/blockchain_storage.cpp
grep -Fq 'add_output_to_the_ring(*out, p->tx.version,' src/currency_core/blockchain_storage.cpp
# The database engine is fixed; no runtime selector or alternate build path.
if grep -RInE --include='*.cpp' --include='*.h' --include='*.hpp' --include='*.inl' 'db_backend_selector|arg_db_engine|db-engine|ARG_DB_ENGINE_|DISABLE_MDBX|ENABLED_ENGINE_MDBX|mdbx_db_backend' src; then
  echo "Retired storage selector restored" >&2
  exit 1
fi
if grep -iEn 'mdbx' CMakeLists.txt src/CMakeLists.txt contrib/CMakeLists.txt contrib/db/CMakeLists.txt; then
  echo "Retired storage dependency restored" >&2
  exit 1
fi
grep -Fq 'm_db.reset_backend(std::make_shared<tools::db::lmdb_db_backend>())' src/currency_core/blockchain_storage.cpp
grep -Fq 'm_db.reset_backend(std::make_shared<tools::db::lmdb_db_backend>())' src/currency_core/tx_pool.cpp
echo "Native production boundary OK"

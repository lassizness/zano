"""Protect the native production boundary against accidental upstream restoration."""
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[3]
RETIRED_PATHS = (
    "src/common/ntp.h", "src/common/ntp.cpp", "src/common/miniupnp_helper.h", "contrib/miniupnp",
    "src/crypto/chacha.h", "src/crypto/chacha.c", "src/crypto/wallet_kdf.h",
    "src/common/encryption_filter.h", "src/common/encryption_filter.cpp",
    "src/common/pre_download.h", "src/gui", "src/common/extension_http_origin_verifier.h",
    "tests/core_tests", "tests/functional_tests", "tests/performance_tests", "tests/gtest",
    "utils/Zano.desktop", "utils/JS", "utils/test_api_files", "utils/munin_plugins", "resources", "governance", "src/wallet/wrap_service.h",
    "src/p2p/maintainers_info_boost_serialization.h",
    "src/p2p/p2p_networks.h", "src/currency_core/genesis.cpp",
    "src/currency_core/genesis.h", "src/crypto/chacha8_stream.c", "src/crypto/chacha8_stream.h", "utils/premine_config.json",
)
# These are retired interfaces, not arbitrary words such as 'legacy',
# cryptographic domain-separation constants, legal notices, or test data.
RETIRED_SOURCE = re.compile(
    r"\b(?:hardfork_id|ALLOW_DEBUG_COMMANDS|COMMAND_RPC_GET_RANDOM_OUTS\w*|"
    r"COMMAND_RPC_GET_RANDOM_OUTPUTS\w*|m_return_legacy_full|m_return_compact|"
    r"m_client_version|maintainers_entry|wrap_service|global_whitelist|pre_download|chacha8|chacha_crypt_legacy|generate_chacha_key_legacy|unlock_time|SEED_PHRASE_V1_WORDS_COUNT|ZANO_ACCESS_TOKEN|ZANO_EXTENSION_HTTP_ORIGIN_ID|RPC_INTERNAL_UI_CONTEXT|arg_unsecure_disable_extension_id_check|GUI_IPC_MESSAGE_CHANNEL_NAME|GUI_CONFIG_FILENAME|cn_fast_hash_old|account_public_address_old|tx_out_zarcanum_v1|etc_tx_time|BLOCKCHAIN_HEIGHT_FOR_POS_STRICT_SEQUENCE_LIMITATION|POS_START_HEIGHT|pos_minimum_heigh|minimum_peer_build|WALLET_KDF_ALGO_NONE|WALLET_FILE_LAST_SUPPORTED_VERSION|COMMAND_RPC_SUBMITBLOCK2|debug_remote_node_mode|arg_disable_ntp|arg_disable_upnp|amount_for_global_output_index|amount_gindex_to_transfer_id|outs_index_stat|gindex_lookup_table|ADD_HARDCODED_SEED_NODE)\b"
    r"|(?:get_random_outs\w*\.bin|--no-predownload|\bget_a_to_b_relative_cumulative_difficulty\s*\()"
)


class NativeBoundary(unittest.TestCase):
    def test_retired_paths(self):
        for path in RETIRED_PATHS:
            self.assertFalse((ROOT / path).exists(), path)

    def test_retired_interfaces(self):
        matches = []
        for path in (ROOT / "src").rglob("*"):
            if path.suffix not in (".h", ".hpp", ".cpp", ".inl", ".c") or not path.is_file():
                continue
            for number, line in enumerate(path.read_text(errors="replace").splitlines(), 1):
                if RETIRED_SOURCE.search(line):
                    matches.append(f"{path.relative_to(ROOT)}:{number}: {line.strip()}")
        self.assertFalse(matches, "\n".join(matches))

    def test_native_build_identity(self):
        cmake = (ROOT / "src/CMakeLists.txt").read_text()
        for name in ("cryptoplatformd", "cryptoplatform-wallet", "cryptoplatform-tool"):
            self.assertIn(f'OUTPUT_NAME "{name}"', cmake)
        self.assertNotIn("Qt6", cmake)
        self.assertNotIn("zano_ui", (ROOT / ".gitmodules").read_text())
        self.assertIn('PROJECT_MAJOR_VERSION "1"', (ROOT / "src/version.h.in").read_text())

    def test_single_profile(self):
        config = (ROOT / "src/currency_core/currency_config.h").read_text()
        self.assertIn("#if !defined(FORK_DEVNET) || defined(TESTNET)", config)
        self.assertRegex(config, r"#define CURRENT_TRANSACTION_VERSION\s+1\b")
        self.assertRegex(config, r"#define CURRENT_BLOCK_MAJOR_VERSION\s+1\b")


if __name__ == "__main__":
    unittest.main()

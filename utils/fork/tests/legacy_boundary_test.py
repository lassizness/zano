"""Protect the native production boundary against accidental upstream restoration."""
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[3]
RETIRED_PATHS = (
    "src/common/pre_download.h", "src/wallet/wrap_service.h",
    "src/p2p/maintainers_info_boost_serialization.h",
    "src/p2p/p2p_networks.h", "src/currency_core/genesis.cpp",
    "src/currency_core/genesis.h", "src/crypto/chacha8_stream.c", "src/crypto/chacha8_stream.h", "utils/premine_config.json",
)
# These are retired interfaces, not arbitrary words such as 'legacy',
# cryptographic domain-separation constants, legal notices, or test data.
RETIRED_SOURCE = re.compile(
    r"\b(?:hardfork_id|ALLOW_DEBUG_COMMANDS|COMMAND_RPC_GET_RANDOM_OUTS\w*|"
    r"COMMAND_RPC_GET_RANDOM_OUTPUTS\w*|m_return_legacy_full|m_return_compact|"
    r"m_client_version|maintainers_entry|wrap_service|global_whitelist|pre_download|chacha8|chacha_crypt_legacy|generate_chacha_key_legacy|unlock_time|SEED_PHRASE_V1_WORDS_COUNT)\b"
    r"|(?:get_random_outs\w*\.bin|--no-predownload)"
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
            if "layout" in path.relative_to(ROOT).parts:
                continue
            for number, line in enumerate(path.read_text(errors="replace").splitlines(), 1):
                if RETIRED_SOURCE.search(line):
                    matches.append(f"{path.relative_to(ROOT)}:{number}: {line.strip()}")
        self.assertFalse(matches, "\n".join(matches))

    def test_single_profile(self):
        config = (ROOT / "src/currency_core/currency_config.h").read_text()
        self.assertIn("#if !defined(FORK_DEVNET) || defined(TESTNET)", config)
        self.assertRegex(config, r"#define CURRENT_TRANSACTION_VERSION\s+1\b")
        self.assertRegex(config, r"#define CURRENT_BLOCK_MAJOR_VERSION\s+1\b")


if __name__ == "__main__":
    unittest.main()

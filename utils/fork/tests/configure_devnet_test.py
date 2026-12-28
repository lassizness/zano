#!/usr/bin/env python3
"""Format-only tests; synthetic reports are not valid coinbase transactions."""
import importlib.util
import pathlib
import tempfile
import unittest

spec = importlib.util.spec_from_file_location(
    "configure_devnet", pathlib.Path(__file__).resolve().parents[1] / "configure-devnet.py"
)
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)

REPORT = """CANDIDATE ONLY - NOT A VALIDATED MAINNET GENESIS
network=crypto-platform-devnet-v2
genesis_hash={genesis}
atomic_total=500000000000000
atomic_units_per_coin=100000000
compiled_premine=500000000000000
matches_compiled_premine=yes
tx_public_key={pub}
tx_hash={txhash}
tx_blob_hex=abcd
output_count=2
address_hash,offset
50,0
60,1
""".format(genesis="ab"*32, pub="01"*32, txhash="23"*32)


class ConfigTest(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.report = pathlib.Path(self.temp.name) / "report.txt"

    def render(self, report):
        self.report.write_text(report, encoding="ascii")
        return module.render(self.report)

    def test_prepare_and_valid_report(self):
        prep = module.render()
        self.assertIn("FORK_DEVNET_HAS_GENESIS 0", prep)
        self.assertIn('FORK_DEVNET_NETWORK_NAME "crypto-platform-devnet-v2"', prep)
        valid = self.render(REPORT)
        self.assertIn("FORK_DEVNET_HAS_GENESIS 1", valid)
        self.assertIn('FORK_DEVNET_GENESIS_TX_HEX "abcd"', valid)
        self.assertEqual(self.render(REPORT), valid)
        changed = self.render(REPORT.replace("ab"*32, "cd"*32))
        self.assertNotEqual(valid.splitlines()[-1], changed.splitlines()[-1])

    def test_reject_invalid_reports(self):
        for bad in (
            REPORT.replace("crypto-platform-devnet-v2", "zano"),
            REPORT.replace("crypto-platform-devnet-v2", "crypto-platform-devnet-v1"),
            REPORT.replace("atomic_units_per_coin=100000000", "atomic_units_per_coin=1000000000000"),
            REPORT.replace("500000000000000", "100"),
            REPORT.replace("matches_compiled_premine=yes", "matches_compiled_premine=no"),
            REPORT.replace("tx_blob_hex=abcd", "tx_blob_hex=abz"),
            REPORT.replace("tx_blob_hex=abcd", 'tx_blob_hex=ab"cd'),
            REPORT.replace("ab"*32, "0"*64),
            REPORT.replace("60,1", "60,0"),
            REPORT.replace("60,1", "50,1"),
            REPORT.replace("output_count=2", "output_count=3"),
            REPORT.replace("output_count=2", "output_count=2001"),
            REPORT.replace("output_count=2", "output_count=2\nnetwork=duplicate"),
            REPORT.replace("address_hash,offset\n", ""),
        ):
            with self.subTest(bad=bad):
                with self.assertRaises(ValueError):
                    self.render(bad)


if __name__ == "__main__":
    unittest.main()

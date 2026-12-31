#!/usr/bin/env python3
"""Turn a locally generated, test-only genesis report into a build header.

This checks the report format, not Zano's transaction consensus. The daemon
also decodes and validates the transaction, total, and block hash at startup.
"""
import hashlib
import pathlib
import re
import sys

NETWORK = "crypto-platform-devnet-native-v1"
TOTAL = "10000000000000000000"
COIN = "1000000000000"
BANNER = "CANDIDATE ONLY - NOT A VALIDATED MAINNET GENESIS"


def load_report(path):
    with open(path, "rb") as stream:
        raw = stream.read(2 * 1024 * 1024 + 1)
    if len(raw) > 2 * 1024 * 1024:
        raise ValueError("report exceeds 2 MiB")
    lines = raw.decode("ascii").splitlines()
    if not lines or lines[0] != BANNER:
        raise ValueError("unexpected report header")
    fields = {}
    required = {
        "network", "genesis_hash", "atomic_total", "atomic_units_per_coin",
        "compiled_premine", "matches_compiled_premine", "tx_public_key",
        "tx_hash", "tx_blob_hex", "output_count"
    }
    for i, line in enumerate(lines[1:], 1):
        if line == "address_hash,offset":
            break
        name, sep, value = line.partition("=")
        if not sep or name not in required or name in fields:
            raise ValueError("unexpected or repeated report field")
        fields[name] = value
    else:
        raise ValueError("missing output offsets")
    if set(fields) != required:
        raise ValueError("missing report field")
    for name, value in {
        "network": NETWORK, "atomic_total": TOTAL,
        "atomic_units_per_coin": COIN, "compiled_premine": TOTAL,
        "matches_compiled_premine": "yes"
    }.items():
        if fields[name] != value:
            raise ValueError("incompatible " + name)
    for name in ("genesis_hash", "tx_hash", "tx_public_key"):
        value = fields[name].lower()
        if not re.fullmatch(r"[a-f0-9]{64}", value) or value == "0" * 64:
            raise ValueError("invalid " + name)
        fields[name] = value
    blob = fields["tx_blob_hex"].lower()
    if not blob.startswith("01") or len(blob) % 2 or not re.fullmatch(r"[a-f0-9]+", blob):
        raise ValueError("invalid transaction blob")
    if not re.fullmatch(r"[1-9][0-9]{0,3}", fields["output_count"]):
        raise ValueError("invalid output count")
    count = int(fields["output_count"])
    if not 2 <= count <= 32 or len(lines[i+1:]) != count:
        raise ValueError("inconsistent output count")
    hashes, offsets = set(), set()
    for line in lines[i+1:]:
        if not re.fullmatch(r"[0-9]{1,20},[0-9]{1,4}", line):
            raise ValueError("invalid output offset")
        key, offset = map(int, line.split(","))
        if key >= 2**64 or key in hashes or offset >= count or offset in offsets:
            raise ValueError("duplicate or invalid output offset")
        hashes.add(key)
        offsets.add(offset)
    return fields["genesis_hash"], fields["tx_hash"], blob, count


def render(report=None):
    if report:
        genesis, tx_hash, blob, count = load_report(report)
    else:
        genesis, tx_hash, blob, count = "0"*64, "0"*64, "", 0
    network_id = hashlib.sha256((NETWORK + ":native-rules-v1:" + genesis).encode("ascii")).digest()[:16]
    return (
        "#pragma once\n"
        f'#define FORK_DEVNET_NETWORK_NAME "{NETWORK}"\n'
        f"#define FORK_DEVNET_HAS_GENESIS {int(bool(report))}\n"
        f'#define FORK_DEVNET_GENESIS_HASH "{genesis}"\n'
        f'#define FORK_DEVNET_GENESIS_TX_HASH "{tx_hash}"\n'
        f'#define FORK_DEVNET_GENESIS_TX_HEX "{blob}"\n'
        f"#define FORK_DEVNET_GENESIS_OUTPUT_COUNT {count}\n"
        "#define FORK_DEVNET_NETWORK_ID_BYTES " + ", ".join(f"0x{x:02x}" for x in network_id) + "\n"
    )


def main():
    if len(sys.argv) != 3:
        raise ValueError("Usage: configure-devnet.py HEADER REPORT_OR_EMPTY")
    output = pathlib.Path(sys.argv[1])
    data = render(sys.argv[2] or None)
    output.parent.mkdir(parents=True, exist_ok=True)
    if not output.exists() or output.read_text(encoding="ascii") != data:
        output.write_text(data, encoding="ascii")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError) as exc:
        sys.exit(f"devnet configuration failed: {exc}")

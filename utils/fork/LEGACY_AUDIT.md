# Native v1: closed legacy boundaries and remaining verification

Updated 2027-01-01. This is the current inventory; earlier audit reports and
all historical fixture sources remain in Git revisions 6531d64 and fa25542.
The native branch is an independent development network, not a released mainnet.

| Boundary | Current code status |
|---|---|
| Consensus | Native wire version 1; PoS is enabled from genesis, without activation heights or height-dependent alias windows. The same strict consecutive PoS limit applies to main/alternative chains and staking RPC. PoW, Zarcanum and uncapped issuance (10M initial + ordinary block rewards) remain. |
| Wire types | Retired confidential output tag 38 and transaction-extra timestamp tag 27 removed from wire/Boost/type registries; block timestamps use the header. |
| Encryption | CPA1/OpenSSL is the sole active encryption format. Removed internal ChaCha stream, legacy KDF and its bypass, encrypted wallet files/archives, local app config and wallet-data RPC replaced by authenticated, domain-separated AEAD; mandatory scrypt for password-protected local storage. |
| Wallet | Only current archive accepted; previous wallet files deliberately not auto-migrated. Current confidential output indexes and selection only; removed old transparent amount buckets and mixed-input fallback. Seed format itself unchanged. |
| RPC | Canonical JSON-RPC endpoint, one submitblock object request, confidential output lookup by index, one binary confidential decoy method; no old duplicate JSON routes or amount-specific output statistics. Binary synchronization remains. |
| Storage | LMDB only; alternate MDBX dependency, selector and runtime option removed. Existing native LMDB folder names unchanged. Formation 114, DB 129.3, wallet cache 180, pool 148, P2P archive 130, peerlist 121. Flat output index; per-block counts and alternative-chain ranges replace amount-keyed data. New network ID derived from genesis and native-ring-policy-v1. |
| Network | Removed inherited minimum peer build 600, debug peer bypass, UPnP and NTP code/options; explicit peers and peer median time remain. No remote build-number schedule; network ID and native validation determine compatibility. |
| Full node | Checkpoints and irreversible pruning removed, including RPC/P2P/CLI switches and validation bypasses. Full signatures/proofs/attachments retained. Ordinary service entries have one canonical attachment route; the old permanence flag is rejected. Stratum requires an actually synchronized core. |
| Archive | Exact current versions, without transition macros or older layouts. Fixed serialization version emission/validation. |
| Ring consensus | Main and alternative branches use the same reference checker, with exact candidate height, source height, coinbase maturity, output key, mix attributes, and minimum decoys. Alternative PoS also applies the last-PoW reference cutoff; ordinary alternative transactions check attachments and explicit asset IDs. |
| Access policy | Removed historical signature RPC format label, weak-password and unauthenticated wallet-RPC flags, and arbitrary connectivity override. Explicit offline operation only on loopback; status reports offline, not synchronized. |
| Dead code / builds | Removed obsolete overloads, reward parameters, seed helpers, retired crypto and network source files and miniupnp gitlink; unused CLSAG-GG and commented GGXG, test-only block-template callback, timestamp toggle, and test-generator access removed. Replaced mandatory Python genesis configuration and boundary tests with CMake/Bash. |
| Native functionality retained | Assets, proof anchors, alias, marketplace, swap, payment IDs, maturity, confidential proofs, hybrid consensus, native CLI and wallet RPC. |
| Verification | Source cleanup and shared ring-policy correction complete for enumerated findings; full linked build and fresh-chain acceptance still required. See NATIVE_INTEGRATION_GATE.md. |

## Non-legacy elements deliberately preserved

- Cryptographic domain separation labels embedded in current algorithms (even
  historical ZANO_HDS strings), curve arithmetic, seed dictionary, native asset
  ID, active serialization tags, proofs, hybrid consensus and genesis.
  These are cryptographic/protocol contracts, not product branding.
- Production library sources and copyright/license notices, even when inherited.
- Optional alternative ECDSA implementation, preserved as an optional
  dependency and not silently selected by the native build script.

## Verification

- Current Bash source-boundary and shell syntax checks passed. CMake report generator/test and linked tests require the build environment. Standalone ring-policy boundary test passed under UBSan. The native AEAD standalone executable covers all domains,
  multi-record wallet archives, mutation, wrong context/password, truncation,
  reordering, and empty archives.
- Native CTest includes linked proof/wire, RPC serializer and fork-choice tests.
  These, full build and runtime were not executed here: the builder is
  unavailable and the local source mirror lacks the required Boost/vendor tree.
- CPA1 is unchanged in this pass; review of cryptography remains open. The complete wallet archive is authenticated before Boost parsing; although
  individual records are bounded to 1 MiB, the decoded archive is held in memory.
- Keep prior binaries, wallet files, seeds and data directories. Use a fresh
  directory and restore keys from seed/previous software where necessary.
  The previous native network is deliberately incompatible.

Do not mark D-026 closed before the single [native integration gate](NATIVE_INTEGRATION_GATE.md)
passes. Dependency security review remains open. Old fixtures remain in Git,
but deletion is not equivalent to porting all their useful assertions.

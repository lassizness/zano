# Native v1: closed legacy boundaries and remaining verification

Updated 2027-01-01. This is the current inventory; earlier audit reports and
all historical fixture sources remain in Git revisions 6531d64 and fa25542.
The native branch is an independent development network, not a released mainnet.

| Boundary | Current code status |
|---|---|
| Protocol | One native block/transaction version (1); no Zano activation schedule or historical transaction variants. Modern confidential proofs and hybrid PoW/PoS remain. |
| Network | Independent genesis/configuration, no foreign seed/maintainer identity, old predownload, debug P2P, checkpoints or foreign storage auto-deletion. |
| Wallet | No external wrap/custody W, whitelist or old payment service P. Current per-destination payment ID, assets, marketplace, alias, swap and maturity remain. No absolute-lock API. |
| Encryption | Active payload/swap/offline signing/seed uses CPA1 with OpenSSL AEAD and purpose separation. ChaCha8 and its stream/wrappers removed. Protected legacy seeds rejected; unprotected 26-word backups preserved. |
| RPC | One confidential decoy method, fixed native sync protocol, strict request fields for changed request types. JWT HS256 with native access-token header and standard JWT encoding; no browser-origin authorization on wallet RPC. |
| Storage | DB 126.3, wallet 177, pool 145, peer 127 from the AEAD package. Prior data not removed or upgraded. Current cleanup does not change archive/network identifiers. |
| Branding | Software version 1.0.0.1; cryptoplatformd, cryptoplatform-wallet, cryptoplatform-tool. Compact and full/auditable addresses use original native prefixes and bytes; transaction-type numeric values retained. |
| UI / build | Upstream Qt/WebChannel, layout submodule, app assets, packaging, third-party GUI options, Cake Wallet branches, old CI and examples removed. Native CLI, wallet RPC, embedded wallet manager/plain API remain. |
| Tests | Historical core/functional/performance/gtest generators and old hash/crypto references retired from this tree; active fast/tree vectors retained, new native fixtures cover current protocol. Previous complete coverage not yet demonstrated. |
| Dependency inventory | See DEPENDENCIES.md: compiled vendors distinguished from optional backend and removed UI/test dependencies. Security/version review remains open. |

## Non-legacy elements deliberately preserved

- Cryptographic domain separation labels embedded in current algorithms (even
  historical ZANO_HDS strings), curve arithmetic, seed dictionary, native asset
  ID, active serialization tags, proofs, hybrid consensus and genesis.
  These are cryptographic/protocol contracts, not product branding.
- Production library sources and copyright/license notices, even when inherited.
- Optional alternative DB and ECDSA implementation, preserved as optional
  dependencies and not silently selected by the native build script.

## Verification

- Nine standalone C++17 native regression programs with UBSan; known-answer
  fast/tree vectors (337 cases) with UBSan and no-recovery passed in isolated
  C/C++ compilation using the actual hash source and extracted vendor warning
  header plus a minimal local preprocessor stringize shim (Boost not installed).
- Empty Keccak input no longer calls memcpy with nullptr and zero count.
- Four Python native-boundary tests, three genesis-configuration tests,
  Bash syntax and diff check passed.
- Native CTest also contains linked transaction/proof/payload/seed, real
  RPC serializer and fork-choice tests; full native build/link and runtime
  have not been executed because core-build is unavailable.

Do not mark D-026 closed based on static removal or standalone tests alone.
The remaining work is the single [native integration gate](NATIVE_INTEGRATION_GATE.md)
and dependency security review; futures are recorded there, rather than further
piecemeal scans of code already retired. Old fixtures are recoverable from Git,
but deletion is not equivalent to porting all their useful assertions.

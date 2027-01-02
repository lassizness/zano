# Native v1: single integration gate

Scope: the current branch, from genesis. No repetition of old devnet smoke
results and no mainnet deployment. Historic fixture sources remain available in
the parent commit fa25542b24546290ab2b4a7ab37943589a93dd76; deletion of a disabled
test harness is not evidence of equivalent coverage.

## One build and regression pass

Use a fresh build directory (old executables may remain in an existing build).
Keep the previous binary, wallet files, unprotected seed backups and data
directories; do not overwrite or migrate the previous network.

```bash
git submodule update --init --recursive -- contrib/jwt-cpp
export BOOST_ROOT=/root/zano-deps/boost
export OPENSSL_ROOT_DIR=/root/zano-deps/openssl
export BUILD_DIR="$PWD/build/native-v1-clean"
# Prepare a manifest/report if one is not already available using the
# documented native genesis procedure. Use the same genesis on both nodes.
FORK_DEVNET_GENESIS_REPORT=/absolute/path/to/native-genesis-report.txt bash utils/fork/build-local.sh all
```

Binaries: build/native-v1-clean/src/cryptoplatformd,
cryptoplatform-wallet, cryptoplatform-tool. Software version 1.0.0.1
(commit suffix); block and transaction wire version remain 1. DB/pool/wallet
archive versions are 129.3/148/180 respectively. The network UUID now includes native-ring-policy-v1. Previous wallets and node data are not accepted; recover keys using the seed or the previous binary, preserving originals.

## Acceptance matrix

| Current feature | Acceptance, not a status claim |
|---|---|
| Linked native CTest | All targets pass: CMake genesis report validation, Bash source boundary, exact archive-version rejection, shared ring-reference policy, real proof serialization, confidential payload/seed recovery, strict RPC deserializer, hybrid fork choice and known-answer hash cases. |
| Fresh chain | Two isolated nodes agree on genesis, full block 1+ verification, tip and emission; reject invalid signatures/balance/range proofs from genesis (no checkpoints); test mined and accepted PoS blocks, no activation heights or former protocols; exercise the consecutive PoS limit on main and alternative chains and compare staking RPC. |
| Transfers | Fund two fresh wallets, wait required maturity, send confidential transfers, validate receipts and fee/asset totals; reject duplicate spend and bad proof; verify per-output payment ID; verify complete service attachments remain available after resync/restart. |
| Reorg / persistence | Confirm a payment on one branch, build a competing stronger branch, reconnect; verify orphaned payment, rollback, mempool re-entry/rejection, no duplicate balance, restart persistence and subsequent block relay; verify flat output IDs and alt-chain output ranges before and after the split; for both common-ancestor and alt-branch sources, reject mixed no-mix references, undersized rings, immature coinbase/ordinary outputs and null keys; test exact maturity boundary, PoS last-PoW cutoff, attachments and asset ID policy. Test stronger branch promotion with full proofs and state validation; standalone rule tests are not a reorg execution. |
| RPC auth | Start wallet RPC on loopback with a test secret; correct HS256 token in CryptoPlatform-Access-Token succeeds, missing/wrong/replayed token and altered body fail; old header fails, any browser Origin yields 403; external RPC without a JWT secret must not start; empty or wrong secret/token denied. |
| Encryption | Sender and receiver recover comments/ordinary service payload; watch-only cannot recover isolated body; mutation fails; offline signing/submit and Ionic context round-trip; reject older encrypted frames and retired protected seeds. Reopen fresh wallets with correct/wrong passwords, mutate/truncate/reorder wallet archive records; verify application config and wallet-data RPC scopes. |
| RPC schema | All former HTTP JSON shortcuts rejected; equivalent /json_rpc methods work. submitblock accepts object only, get_confidential_output accepts index only; binary sync/decoy calls work; retired service_entries_permanent rejected; Stratum refuses an unsynchronized core. Connected-but-lagging node cannot override readiness. Explicit offline daemon with loopback RPC supports local calls and reports state 6, external bind is rejected. Signature validation returns status only. Weak wallet passwords rejected at creation/restoration/change/watch-only export. |
| Native business primitives | Proof Anchor include/verify and tamper; issue/transfer/burn assets with current ownership proofs, alias registration/update; marketplace and swap if retained in supported surface. |
| Fixed storage | Both chain and pool use LMDB directly, retaining the native LMDB directory names and schema. Verify fresh startup, restart on the same data-dir, and rejection of the removed `--db-engine` option. No automatic migration or deletion of previous database files. |
| Dependency audit | Record exact installed versions and vendor pins; review vulnerabilities and release notes before public deployment. |

Do not mark D-026 closed unless actual results are recorded. The former
historical harness held scenarios beyond today's linked test suite; retained
review cases above must be implemented/run on native fixtures before relying
on those guarantees. Current standalone tests are not a full consensus audit.

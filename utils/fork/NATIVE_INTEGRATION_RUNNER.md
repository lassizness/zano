# Native v1 integration runner (Bash)

Use the already-built native devnet executables, CTest suite and the matching
genesis report. Linux dependencies: Bash, CTest, curl, jq, OpenSSL CLI,
iproute2 (ss), standard coreutils/sed/grep. No Python, new wallet SDK, node
service, or CI dependency is needed by this runner.

## Run on the build host

```bash
cd /root/zano-native-v1
git pull --ff-only origin core/native-protocol-v1
bash utils/fork/native-integration.sh --self-test
bash utils/fork/native-integration.sh --full
```

Exit the original founder/project wallet processes cleanly before the run, to
avoid copying files while they are being written. The existing daemons may
remain running. Only use **devnet** wallets. Enter the two test wallet passwords
at the hidden prompts. They are supplied to child wallets by stdin, not
command-line arguments. Do not send passwords, mnemonics or wallet files in
test results. The random local JWT secret is specific to the run.

Defaults: `BUILD_DIR=$PWD/build/native-v1` (repository root), original input
wallets in `$HOME/cp-devnet-native-v1/wallets/{founder,project}.wallet`, genesis
report from CMakeCache.txt or `$HOME/cp-devnet-native-v1/allocations.tsv.fork-genesis.txt`.
Override `BUILD_DIR`, `DEVNET` or `FORK_DEVNET_GENESIS_REPORT` if needed.

The runner requires the compiled premine to be 1M founder + 9M project CPDEV.
It creates a separate fresh chain, copies the wallets and clears their cached
history **only in the copies**. Both nodes and both Wallet RPC endpoints are
bound to loopback; ports are 26321–26323 and 26331–26333 by default. This is
a private local test, not a way to run mainnet. Original node data and wallet
files are not modified; do not point QA at production wallets.

`--smoke` runs native CTest, genesis, PoW, exact accounting/maturity, API
authentication, CPA1 encryption, invalid transfers, confirmed confidential
payments, Payment ID, Proof Anchor, duplicate spend/version rejection and
persistence/catch-up. `--full` (default) does all of those plus PoS, competing
branches/reorg/reconfirmation and asset deploy/transfer/emit/burn.

Mining time is nondeterministic: the full run may take hours, especially
on a CPU. `QA_MINING_THREADS=2` and `QA_TIMEOUT=5400` seconds per mining wait
are defaults; `QA_START_TIMEOUT=120` seconds per startup/sync wait.
`QA_PORT_BASE=27320` selects a different set of ports. A FAIL or timeout stops
the run instead of claiming later scenarios passed. A fresh run starts from
genesis again; it is not a continuation of an earlier QA directory.

The protected run directory is printed at startup and exit:
`$HOME/cp-native-qa/native.XXXXXXXX/`. It contains `results.tsv` (PASS/FAIL/SKIP),
per-process logs, CTest output, isolated node databases and wallet copies.
Only the runner's child processes are stopped on normal exit/error/interrupt.
Share `results.tsv` and relevant sanitized error lines, never the wallet
copies, raw logs containing secrets, or the full run directory.

## Security regression

After a successful full run, run the separate `--security` mode on a
copy of that run. See [NATIVE_SECURITY_RUNNER.md](NATIVE_SECURITY_RUNNER.md)
for commands, exact consensus checks and remaining coverage.

## Limits

Local Bash syntax and helper self-tests exercise JSON request construction,
exact integer arithmetic and JWT signing; they do not prove live integration.
Actual PASS results require the user's compiled native binaries and genesis.
The full run exercises the common end-to-end paths, not the entire
[NATIVE_INTEGRATION_GATE.md](NATIVE_INTEGRATION_GATE.md) acceptance matrix.
Dedicated native fixtures are still needed for targeted malformed
ring/signature/range/balance proofs, alternate-chain maturity/PoS limits,
wallet recovery and offline signing, asset ownership rejection, retained
application payloads and exhaustive RPC/storage/consensus boundary testing.
Proof Anchor checks are RPC observations on two validating nodes, not a
standalone inclusion verifier. Do not mark the integration gate or security
audit complete on the basis of this script alone.

# Native v1 negative integration tests (Bash)

Run after a successful `native-integration.sh --full`. This is a separate
security-focused QA mode, using the same native binaries and test wallets.
There is no new runtime, build target, Python dependency or SDK.

```bash
cd /root/zano-native-v1
git pull --ff-only origin core/native-protocol-v1
bash utils/fork/native-integration.sh --self-test
QA_BASE_RUN=/root/cp-native-qa/native.9pm5MZp7 \
  bash utils/fork/native-integration.sh --security
```

Set `QA_BASE_RUN` to your own completed full run; the supplied path is an
example. The original QA processes must be stopped (successful shutdown).
The runner verifies the baseline's results, copies its wallets and both
node databases into a new protected directory under `QA_RUN_ROOT`
(default `$HOME/cp-native-qa`), and checks genesis, synchronized tips and
empty pools. It never writes into the source run or uses live/mainnet
wallets. Copies use reflinks when supported and sparse-file copying.
Allow space for additional database copies. Native CTests run again, but
there is no need to recompile an unchanged build.

Enter the founder and project **test wallet** passwords locally. Keep
the default ports (26321–26323/26331–26333) free, or select a different
range with `QA_PORT_BASE`. Only one new payment-containing PoW block is
required in the normal case; CPU mining still has nondeterministic
duration. Defaults for mining threads and timeouts are the same as
the ordinary integration runner.

## Scenarios

- Baseline integrity: both copied nodes use the compiled genesis,
  exactly the same tip and emission, and empty transaction pools.
- Native binary block sync: full proofs, correct protocol version and
  explicit status on a foreign genesis or unsupported version.
- Readiness and schema: an unconnected online node cannot serve mining
  or block-submit RPCs; intentional offline mode can. Reject malformed
  block/transaction schemas and the retired HTTP JSON shortcut.
- Real signed fixture: construct a payment and a different signed
  payment spending at least one of the same key images on a separate
  branch; mine the first payment and obtain the exact full block and
  transaction from the native binary RPC.
- Submit distinct invalid block-version and transaction-version variants.
- Submit the same mined block with one altered CLSAG signature scalar,
  one altered balance proof scalar, or one altered range proof scalar.
  Each case uses a new copy of the pre-payment node, verifies the
  expected RPC code and consensus log, and asserts that height, tip,
  emission and transaction count remain unchanged.
- Positive control: accept the original unmodified block and
  transaction on the second node, with its exact original block hash.
- Confirmed double spend: submit the separately signed conflicting
  transaction to that node; verify rejection by the daemon and no
  change in chain state or pool size.

The runner does not treat arbitrary transport errors or wrong proof
diagnostics as successful negative tests. The proof tests use a valid
block's original PoW and change the explicit transaction proof bytes,
not a fabricated transaction in the wallet API.

## Results / limits

Every completed scenario writes PASS to `results.tsv`. An interrupted
or failed scenario stops the run and preserves its data and logs.
Send only the result table and relevant sanitized error lines, never
wallet files, private keys, passwords, or raw authentication logs.

The codec and script have local self-tests; live scenario results require
running against the built daemon and wallets. This supplements rather
than replaces the previous full regression. It is not a security audit
or a mainnet readiness certificate. Further work includes targeted
alternate-chain proof rejection and PoS/maturity/ring limits, asset
ownership and issuance limits, recovery/offline signing, and hostile
network/resource-load cases.

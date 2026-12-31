# CryptoPlatform — native devnet core

Experimental independent blockchain, based on the open-source Zano core.
The supported build profile is `crypto-platform-devnet-native-v1`; native
block and transaction formats start at version 1. This is a development
network, not a production release.

- [Manual Linux build and genesis preparation](utils/fork/README.md)
- [Inventory of removed and outstanding inherited components](utils/fork/LEGACY_AUDIT.md)
- [Dependencies and review boundaries](utils/fork/DEPENDENCIES.md)
- [Single native integration gate](utils/fork/NATIVE_INTEGRATION_GATE.md)

Use Boost >= 1.83, OpenSSL >= 3.0 and the pinned vendor submodules. Build locally:

```bash
git submodule update --init --recursive -- contrib/miniupnp contrib/jwt-cpp
export BOOST_ROOT=/root/zano-deps/boost
export OPENSSL_ROOT_DIR=/root/zano-deps/openssl
bash utils/fork/build-local.sh prepare
# After generating and verifying the native genesis report:
FORK_DEVNET_GENESIS_REPORT=/path/to/native-genesis-report.json bash utils/fork/build-local.sh all
```

The previous networks, old databases and old wallet transaction/state formats
are not supported. Keep keys and backups; never point the development daemon
at a production chain or delete old data to make a build work. The upstream GUI, retired test harness and packaging have been removed from the native branch. Current executables: cryptoplatformd, cryptoplatform-wallet, cryptoplatform-tool.

The upstream copyright notices and [MIT license](LICENSE) are retained.

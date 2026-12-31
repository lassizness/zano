# Native v1 dependency inventory (2027-01-01)

Scope: source/build reachability and pinned revisions, not a vulnerability
assessment or upstream release check. Do not update consensus or storage
libraries blindly; the full linked build and native integration gate are required.
The source snapshot for the inventory is fa25542b24546290ab2b4a7ab37943589a93dd76.

| Component | Source / observed version | Required by native CLI |
|---|---|---|
| Boost | prepared external installation, minimum 1.83 | C++ support, networking, serialization, multiprecision |
| OpenSSL | prepared external installation, minimum 3.0 | AEAD, HKDF, scrypt, TLS, ECDSA, hashes |
| jwt-cpp | gitlink 364a5572f4b46bb9f4304cb1c92acec8ddb2c620 | wallet RPC HS256 authentication |
| bitcoin-secp256k1 | gitlink a5269373fa13ff845f654d81b90629dd78495641 | optional alternative ECDSA backend, not fetched or built by the supported script |
| LMDB | bundled fork; header declares 0.9.70, date 2015-12-19 | default blockchain and pool storage |
| MDBX | bundled; header declares major/minor 0.3 | optional alternate storage |
| Ethash | bundled 0.4.3 | native PoW longhash |
| zlib | bundled 1.3.1 | compressed service attachments and network utilities |
| epee | bundled snapshot | HTTP/P2P, storage codecs and helpers |
| eos_portable_archive | bundled snapshot | wallet/persistent serialization |
| Native curve/arithmetic sources | repository crypto/ | confidential transactions, Zarcanum, balance/range/asset proofs |

The UPnP gitlink and NTP client are removed. The GUI Qt/WebEngine/WebChannel and upstream UI gitlink, old gtest harness,
JavaScript example dependencies and old DMG packaging helpers are removed.
Licenses and attribution for retained code remain intact. The optional
secp256k1 revision remains pinned for an explicitly selected alternative build;
build-local uses OpenSSL only and no longer requires that submodule. Genesis configuration and native boundary tests use CMake and Bash, not Python. No external
cryptography providers or browser extension are needed by wallet RPC.

Before public deployment: reconcile version manifests on the actual builder
(Boost/OpenSSL exact versions, vendor gitlinks and bundled source hashes), review
known vulnerabilities and upstream fixes, review JWT replay/expiry and
network exposure policy, validate any future DB or crypto update against
consensus/proof/hash vectors and the integration gate. Old LMDB/MDBX lineage is
specifically a review priority; the header versions do not prove safety or
upstream compatibility. This audit does not certify any vendor as secure.

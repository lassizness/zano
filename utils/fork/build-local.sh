#!/usr/bin/env bash
# Manual Linux build, no CI, deployment or network daemon startup.
set -euo pipefail

root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)"
devnet="${FORK_DEVNET:-0}"
report="${FORK_DEVNET_GENESIS_REPORT:-}"
if [[ "$devnet" == 1 ]]; then
  build_dir="${BUILD_DIR:-$root/build/fork-devnet-modern}"
else
  build_dir="${BUILD_DIR:-$root/build/fork-local}"
fi
jobs="${BUILD_JOBS:-2}"
mode="${1:-build}"

case "$mode" in
  build|test|all|prepare) ;;
  *) echo "Usage: bash utils/fork/build-local.sh [build|test|all|prepare]" >&2; exit 2 ;;
esac
if [[ "$devnet" == 1 ]]; then
  [[ "$mode" == prepare || "$mode" == build ]] || { echo "Devnet supports prepare/build only" >&2; exit 2; }
  if [[ "$mode" == prepare ]]; then
    [[ -z "$report" ]] || { echo "Unset FORK_DEVNET_GENESIS_REPORT for prepare" >&2; exit 2; }
  else
    [[ -n "$report" && -f "$report" ]] || { echo "Set FORK_DEVNET_GENESIS_REPORT to a local devnet report" >&2; exit 2; }
    report="$(cd "$(dirname "$report")" && pwd)/$(basename "$report")"
  fi
  command -v python3 >/dev/null || { echo "Missing python3" >&2; exit 1; }
  tests=FALSE
elif [[ "$devnet" == 0 && "$mode" != prepare && -z "$report" ]]; then
  tests=TRUE
else
  echo "Use FORK_DEVNET=1 for prepare or a devnet genesis report" >&2; exit 2
fi
[[ "$jobs" =~ ^[1-9][0-9]*$ ]] || { echo "BUILD_JOBS must be positive" >&2; exit 2; }
for tool in git cmake c++; do
  command -v "$tool" >/dev/null || { echo "Missing required tool: $tool" >&2; exit 1; }
done
: "${BOOST_ROOT:?Set BOOST_ROOT to the prepared Boost >= 1.83 installation}"
: "${OPENSSL_ROOT_DIR:?Set OPENSSL_ROOT_DIR to the prepared OpenSSL installation}"
[[ -d "$BOOST_ROOT" && -d "$OPENSSL_ROOT_DIR" ]] || { echo "Dependency installation not found" >&2; exit 1; }

cd "$root"
submodules="$(git submodule status --recursive)"
if grep -Eq '^[-+U]' <<< "$submodules"; then
  echo "Submodules missing or at unexpected revisions. Run git submodule update --init --recursive first." >&2
  exit 1
fi

# The upstream test binaries can be very resource intensive. Run in an isolated
# development machine; never start the unmodified upstream daemon against public peers.
mkdir -p "$build_dir"
build_dir="$(cd "$build_dir" && pwd)"
git rev-parse HEAD | tee "$build_dir/source-commit.txt"
printf '%s\n' "$submodules" > "$build_dir/submodules.txt"
cmake --version > "$build_dir/toolchain.txt"
c++ --version >> "$build_dir/toolchain.txt"
printf 'BOOST_ROOT=%s\nOPENSSL_ROOT_DIR=%s\n' "$BOOST_ROOT" "$OPENSSL_ROOT_DIR" >> "$build_dir/toolchain.txt"

cmake -S "$root" -B "$build_dir" \
  -DCMAKE_BUILD_TYPE=Release -DBUILD_GUI=FALSE -DBUILD_TESTS="$tests" \
  -DFORK_DEVNET="$devnet" -DFORK_DEVNET_GENESIS_REPORT="$report" \
  -DTESTNET=FALSE -DSTATIC=TRUE \
  -DBOOST_ROOT="$BOOST_ROOT" -DOPENSSL_ROOT_DIR="$OPENSSL_ROOT_DIR" \
  2>&1 | tee "$build_dir/configure.log"

if [[ "$mode" != test ]]; then
  cmake --build "$build_dir" --parallel "$jobs" --target daemon simplewallet connectivity_tool \
    2>&1 | tee "$build_dir/build.log"
fi

if [[ "$mode" == test || "$mode" == all ]]; then
  cmake --build "$build_dir" --parallel "$jobs" --target unit_tests functional_tests coretests \
    2>&1 | tee "$build_dir/build-tests.log"
  cd "$build_dir"
  tests/unit_tests 2>&1 | tee unit-tests.log
  tests/functional_tests --crypto-tests='crypto_*' 2>&1 | tee crypto-tests.log
  tests/coretests --multiprocess-run=2 2>&1 | tee core-tests.log
fi

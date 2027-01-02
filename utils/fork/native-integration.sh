#!/usr/bin/env bash
# Native-v1 live integration runner. Never writes to the original devnet.
set +x
set -Eeuo pipefail
umask 077
export LC_ALL=C

ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)"
BUILD_DIR="${BUILD_DIR:-$ROOT/build/native-v1}"
DEVNET="${DEVNET:-$HOME/cp-devnet-native-v1}"
REPORT="${FORK_DEVNET_GENESIS_REPORT:-}"
if [[ -z "$REPORT" && -r "$BUILD_DIR/CMakeCache.txt" ]]; then
  REPORT="$(sed -n 's/^FORK_DEVNET_GENESIS_REPORT:[^=]*=//p' "$BUILD_DIR/CMakeCache.txt")"
fi
REPORT="${REPORT:-$DEVNET/allocations.tsv.fork-genesis.txt}"
RUN_ROOT="${QA_RUN_ROOT:-$HOME/cp-native-qa}"
PORT="${QA_PORT_BASE:-26320}"
THREADS="${QA_MINING_THREADS:-2}"
TIMEOUT="${QA_TIMEOUT:-5400}"
START_TIMEOUT="${QA_START_TIMEOUT:-120}"
COIN=1000000000000
FEE=10000000000
GENESIS_TOTAL=10000000000000000000
NATIVE=d6329b5b1f7c0805b5c345f4957554002a2f557845f64d7645dae0e051a6498a
MODE="${1:---full}"
case "$MODE" in
  --smoke|--full|--security|--self-test) ;;
  --help|-h) echo "Usage: $0 [--full|--smoke|--security|--self-test]"; exit 0 ;;
  *) echo "Unknown option: $MODE" >&2; exit 2 ;;
esac
[[ $# -le 1 ]] || exit 2

die() { echo "FAIL: $*" >&2; exit 1; }
need() { command -v "$1" >/dev/null || die "Missing command: $1"; }
source "$ROOT/utils/fork/native-security.sh"
# Decimal addition without machine-word overflow or jq floating-point rounding.
decimal_add() {
  local a="$1" b="$2" i j digit carry=0 out="" x y
  [[ "$a" =~ ^[0-9]+$ && "$b" =~ ^[0-9]+$ ]] || return 1
  i=${#a}; j=${#b}
  while (( i || j || carry )); do
    x=0; y=0
    if (( i )); then i=$((i-1)); x=${a:i:1}; fi
    if (( j )); then j=$((j-1)); y=${b:j:1}; fi
    digit=$((10#$x+10#$y+carry)); carry=$((digit/10))
    out="$((digit%10))$out"
  done
  printf '%s\n' "${out:-0}"
}
decimal_gt() {
  local a="$1" b="$2"
  [[ "$a" =~ ^(0|[1-9][0-9]*)$ && "$b" =~ ^(0|[1-9][0-9]*)$ ]] || return 1
  (( ${#a} > ${#b} )) || { (( ${#a} == ${#b} )) && [[ "$a" > "$b" ]]; }
}
# Both balance fields are uint64_t JSON integers. Read the original decimal
# lexeme, not jq's double (jq 1.6 rounds some values above 2^53).
uint_field() {
  local response="$1" field="$2" match value
  [[ "$field" =~ ^[a-z_]+$ ]] || return 1
  match="$(grep -oE "\"$field\"[[:space:]]*:[[:space:]]*\"?[0-9]+\"?" <<<"$response")" || return 1
  [[ "$match" != *$'\n'* ]] || return 1
  value="${match#*:}"; value="${value//[[:space:]\"]/}"
  [[ "$value" =~ ^[0-9]+$ ]] || return 1
  printf '%s\n' "$value"
}
b64url() { openssl base64 -A | tr '+/' '-_' | tr -d '='; }
jwt() {
  local body="$1" key="$2" hash salt header payload message
  hash="$(printf '%s' "$body" | openssl dgst -sha256 -r | cut -d' ' -f1)" || return 1
  salt="$(openssl rand -hex 16)" || return 1
  header="$(printf '%s' '{"alg":"HS256","typ":"JWT"}' | b64url)" || return 1
  payload="$(jq -cn --arg hash "$hash" --arg salt "$salt" --argjson exp "$(( $(date +%s)+60 ))"     '{body_hash:$hash,salt:$salt,exp:$exp}' | b64url)" || return 1
  message="$header.$payload"
  printf '%s.' "$message"
  printf '%s' "$message" | openssl dgst -sha256 -hmac "$key" -binary | b64url
}
request() {
  local params="${2-}"
  [[ -n "$params" ]] || params='{}'
  jq -cn --arg method "$1" --argjson params "$params" '{jsonrpc:"2.0",id:"qa",method:$method,params:$params}'
}
# Return entire JSON-RPC response unmodified so amount lexemes remain exact.
rpc_raw() {
  local endpoint="$1" method="$2" params="${3-}" body token
  if [[ -z "$params" ]]; then params='{}'; fi
  body="$(request "$method" "$params")" || return 1
  local headers=(-H 'Content-Type: application/json')
  if [[ "$endpoint" == "$W1" || "$endpoint" == "$W2" ]]; then
    token="$(jwt "$body" "$JWT_SECRET")" || return 1
    headers+=(-H "CryptoPlatform-Access-Token: $token")
  fi
  curl -fsS --noproxy '*' --connect-timeout 3 --max-time 25     "${headers[@]}" --data-binary "$body" "http://127.0.0.1:$endpoint/json_rpc"
}
rpc() {
  local reply
  reply="$(rpc_raw "$@")" || return 1
  if ! jq -e '(.error == null) and (.result | type == "object") and ((.result.status // "OK") == "OK")' >/dev/null <<<"$reply"; then
    echo "RPC $2 on port $1 rejected: $(jq -c '{error,status:.result.status}' <<<"$reply" 2>/dev/null || echo invalid-json)" >&2
    return 1
  fi
  printf '%s\n' "$reply"
}
expect_reject() {
  local reply
  reply="$(rpc_raw "$@")" || die "Transport error (not a verified rejection): $2"
  jq -e '(.error != null) or ((.result.status // "OK") != "OK")' >/dev/null <<<"$reply" ||
    die "Unexpected success: $2"
}
assert_eq() { [[ "$1" == "$2" ]] || die "$3: got $1 expected $2"; }
assert_hash() { [[ "$1" =~ ^[0-9a-f]{64}$ && "$1" != "$(printf '%064d' 0)" ]] || die "Invalid hash: $1"; }
json_hash() { jq -er "$1 | select(type==\"string\" and test(\"^[0-9a-f]{64}$\"))"; }

# getinfo is available even while core RPC is blocked. A synchronized
# connection does not imply the separate core synchronization flag is set.
# Native daemon_network_state_online == 2; 6 (offline) is not accepted here.
same_tip_info() {
  jq -en --argjson a "$1" --argjson b "$2" '
    $a.result.protocol_version == 1 and $b.result.protocol_version == 1 and
    $a.result.daemon_network_state == 2 and $b.result.daemon_network_state == 2 and
    $a.result.synchronized_connections_count >= 1 and $b.result.synchronized_connections_count >= 1 and
    ($a.result.height | type=="number" and .>=1) and
    ($a.result.last_block_hash | type=="string" and test("^[0-9a-f]{64}$")) and
    $a.result.height == $b.result.height and $a.result.last_block_hash == $b.result.last_block_hash' >/dev/null
}
info() { rpc "$1" getinfo '{"flags":1048575}'; }
core_ready() { rpc "$1" getblockheaderbyheight '{"height":0}' >/dev/null; }
same_tip() {
  local a b
  a="$(info "$D1")" || return 1; b="$(info "$D2")" || return 1
  if ! same_tip_info "$a" "$b"; then
    printf 'Node %s: %s\n' "$D1" "$(jq -c '.result | {protocol_version,daemon_network_state,synchronized_connections_count,height,last_block_hash}' <<<"$a")" >&2
    printf 'Node %s: %s\n' "$D2" "$(jq -c '.result | {protocol_version,daemon_network_state,synchronized_connections_count,height,last_block_hash}' <<<"$b")" >&2
    return 1
  fi
  # Exercise the actual readiness-gated RPC on both peers. Still return
  # failure if either says Core is busy; wait_for will retry.
  core_ready "$D1" && core_ready "$D2"
}

for cmd in jq openssl curl grep cut date tr; do need "$cmd"; done
if [[ "$MODE" == --self-test ]]; then
  assert_eq "$(decimal_add 9000000000000000000 1000000000000000000)" "$GENESIS_TOTAL" decimal
  assert_eq "$(decimal_add 999 1)" 1000 carry
  assert_eq "$(uint_field '{"result":{"balance":9000000000000000001}}' balance)" 9000000000000000001 exact
  assert_eq "$(uint_field '{"total_coins":"10000000000000000001"}' total_coins)" 10000000000000000001 exact_string
  decimal_gt 100000000000000000001 100000000000000000000 || die decimal_compare
  if decimal_gt 999 1000 || decimal_gt 100 100; then die decimal_compare; fi
  b="$(request getbalance '{}')"
  jq -e '.params == {} and .method == "getbalance"' <<<"$b" >/dev/null
  jq -e '.params == {"height":1}' <<<"$(request sample '{"height":1}')" >/dev/null
  jq -e '.params == {}' <<<"$(request example)" >/dev/null
  tok="$(jwt "$b" ephemeral-test-key)"
  IFS=. read -r h p s <<<"$tok"
  assert_eq "$s" "$(printf '%s.%s' "$h" "$p" | openssl dgst -sha256 -hmac ephemeral-test-key -binary | b64url)" JWT
  # Regression: same height, hash and synchronized peer count are not
  # enough while either core is still synchronizing or gated RPC is busy.
  (
    D1=1 D2=2
    online='{"result":{"protocol_version":1,"daemon_network_state":2,"synchronized_connections_count":1,"height":1,"last_block_hash":"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"}}'
    syncing="$(jq -c '.result.daemon_network_state=1' <<<"$online")"
    offline="$(jq -c '.result.daemon_network_state=6' <<<"$online")"
    diverged="$(jq -c '.result.last_block_hash="bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb"' <<<"$online")"
    same_tip_info "$online" "$online" || die "ready peers rejected"
    if same_tip_info "$online" "$syncing" || same_tip_info "$syncing" "$online" ||
       same_tip_info "$online" "$offline" || same_tip_info "$online" "$diverged"; then
      die "unready or divergent peers accepted"
    fi
    busy=2
    rpc() {
      case "$2" in
        getinfo) printf '%s\n' "$online" ;;
        getblockheaderbyheight) [[ "$1" != "$busy" ]] ;;
        *) return 1 ;;
      esac
    }
    if same_tip; then die "busy peer accepted"; fi
    busy=1
    if same_tip; then die "busy listener accepted"; fi
    busy=0
    same_tip || die "both ready peers rejected"
  )
  for cmd in od sed; do need "$cmd"; done
  security_self_test
  echo "Self-test PASS"; exit 0
fi
for cmd in ss mktemp cp sed sleep ctest; do need "$cmd"; done
for n in "$PORT" "$THREADS" "$TIMEOUT" "$START_TIMEOUT"; do
  [[ "$n" =~ ^[1-9][0-9]*$ ]] || die "Invalid positive integer setting: $n"
done
(( PORT >= 1024 && PORT <= 65515 && THREADS <= 64 )) || die "Invalid port/thread setting"
D1=$((PORT+2)); D2=$((PORT+12)); W1=$((PORT+3)); W2=$((PORT+13))
P1=$((PORT+1)); P2=$((PORT+11))
DAEMON="$BUILD_DIR/src/cryptoplatformd"
WALLET="$BUILD_DIR/src/cryptoplatform-wallet"
[[ -x "$DAEMON" && -x "$WALLET" ]] || die "Build native binaries first"
[[ -f "$REPORT" ]] || die "Missing genesis report: $REPORT"
GENESIS="$(sed -n 's/^genesis_hash=//p' "$REPORT")"; assert_hash "$GENESIS"
grep -Fxq 'network=crypto-platform-devnet-native-v1' "$REPORT" || die "Wrong genesis report network"
grep -Fxq "atomic_total=$GENESIS_TOTAL" "$REPORT" || die "Wrong genesis allocation"
grep -Fxq 'matches_compiled_premine=yes' "$REPORT" || die "Premine does not match"
grep -Fxq 'output_count=2' "$REPORT" || die "Expected two premine outputs"
SOURCE_WALLETS="$DEVNET/wallets"
if [[ "$MODE" == --security ]]; then
  for cmd in od awk realpath find ps; do need "$cmd"; done
  security_prepare_source
  SOURCE_WALLETS="$SEC_BASE/wallets"
fi
for role in founder project; do
  [[ -f "$SOURCE_WALLETS/$role.wallet" ]] || die "Missing premine wallet $role"
done
for port in "$P1" "$P2" "$D1" "$D2" "$W1" "$W2"; do
  [[ -z "$(ss -H -ltn "sport = :$port")" ]] || die "Port $port already occupied; set QA_PORT_BASE"
done
# Read passwords once. They are passed on stdin, not via argv or reports.
if [[ -z "${FOUNDER_PASSWORD:-}" ]]; then
  read -rsp 'Founder test wallet password: ' FOUNDER_PASSWORD </dev/tty; echo
fi
if [[ -z "${PROJECT_PASSWORD:-}" ]]; then
  read -rsp 'Project test wallet password: ' PROJECT_PASSWORD </dev/tty; echo
fi
[[ -n "$FOUNDER_PASSWORD" && -n "$PROJECT_PASSWORD" ]] || die "Empty password"
# Do not export inherited environment secrets to child processes.
export -n FOUNDER_PASSWORD PROJECT_PASSWORD
JWT_SECRET="$(openssl rand -hex 32)"
mkdir -p "$RUN_ROOT"
RUN="$(mktemp -d "$RUN_ROOT/native.XXXXXXXX")"
mkdir -p "$RUN"/{wallets,node1,node2,logs}
cp -- "$SOURCE_WALLETS/founder.wallet" "$RUN/wallets/"
cp -- "$SOURCE_WALLETS/project.wallet" "$RUN/wallets/"
RESULT="$RUN/results.tsv"
printf 'scenario\tstatus\tdetail\n' >"$RESULT"
STAGE=setup
N1= N2= F1= F2=
stop_pid() {
  local name="$1" pid="${!1}" end
  [[ -n "$pid" ]] || return 0
  if kill -0 "$pid" 2>/dev/null; then
    kill -TERM "$pid" 2>/dev/null || true
    end=$((SECONDS+30))
    while kill -0 "$pid" 2>/dev/null && (( SECONDS < end )); do sleep 1; done
    if kill -0 "$pid" 2>/dev/null; then
      echo "Process $name did not stop gracefully; terminating isolated QA process" >&2
      kill -KILL "$pid" 2>/dev/null || true
      wait "$pid" 2>/dev/null || true
      printf -v "$name" ''
      return 1
    fi
  fi
  local rc=0
  wait "$pid" || rc=$?
  printf -v "$name" ''
  # A normal signal-driven shutdown may report 143 on some builds.
  [[ "$rc" == 0 || "$rc" == 143 ]]
}
stop_all() {
  local rc=0 name
  for name in F1 F2 N2 N1; do stop_pid "$name" || rc=1; done
  return "$rc"
}
cleanup() {
  local rc=$?
  trap - EXIT INT TERM
  stop_all || rc=1
  if (( rc )); then printf '%s\tFAIL\tsee logs\n' "$STAGE" >>"$RESULT"; fi
  echo "Results: $RESULT" >&2
  echo "Logs and isolated data: $RUN" >&2
  unset FOUNDER_PASSWORD PROJECT_PASSWORD JWT_SECRET
  exit "$rc"
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
trap 'printf "ERROR: stage %s, line %s\n" "$STAGE" "$LINENO" >&2' ERR
pass() { printf '%s\tPASS\t%s\n' "$STAGE" "$*" >>"$RESULT"; echo "PASS: $STAGE — $*"; }
skip() { printf '%s\tSKIP\t%s\n' "$1" "$2" >>"$RESULT"; }
stage() { STAGE="$1"; echo; echo "=== $STAGE ==="; }
wait_for() {
  local duration="$1" label="$2"; shift 2
  local until=$((SECONDS+duration)) started=$SECONDS next_notice=$((SECONDS+30))
  echo "Waiting: $label"
  local last="$RUN/logs/wait-last.log"
  until "$@" >/dev/null 2>"$last"; do
    if (( SECONDS >= until )); then
      [[ ! -s "$last" ]] || cat "$last" >&2
      die "Timeout: $label"
    fi
    if (( SECONDS >= next_notice )); then
      printf 'Still waiting (%ss): %s\n' "$((SECONDS-started))" "$label"
      if [[ "$1" == at_height && -s "$last" ]]; then cat "$last"; fi
      next_notice=$((SECONDS+30))
    fi
    sleep 2
  done
}
height() { info "$1" | jq -er '.result.height'; }
tip() { info "$1" | jq -er '.result.last_block_hash'; }
rpc_listening() { info "$1" >/dev/null; }
at_height() {
  local h
  h="$(height "$1")" || return 1
  if (( h >= $2 )); then return 0; fi
  printf '  Current chain size: %s / %s\n' "$h" "$2" >&2
  return 1
}
start_node() {
  local name="$1" dir="$2" p2p="$3" rp="$4" mode="$5"
  local opts=()
  case "$mode" in
    standalone) opts+=(--offline-mode) ;;
    peer) opts+=(--add-priority-node "127.0.0.1:$P1" --use-only-priority-nodes) ;;
    listener) ;;
    *) die "Invalid node mode";;
  esac
  mkdir -p "$RUN/logs/$dir"
  "$DAEMON" --data-dir "$RUN/$dir" --p2p-bind-ip 127.0.0.1 --p2p-bind-port "$p2p"     --rpc-bind-ip 127.0.0.1 --rpc-bind-port "$rp" --allow-local-ip --no-console     --log-dir "$RUN/logs/$dir" "${opts[@]}" </dev/null >>"$RUN/logs/$dir.console.log" 2>&1 &
  printf -v "$name" '%s' "$!"
  wait_for "$START_TIMEOUT" "$dir RPC listening" rpc_listening "$rp"
}
start_pair() {
  start_node N1 node1 "$P1" "$D1" listener
  start_node N2 node2 "$P2" "$D2" peer
  wait_for "$START_TIMEOUT" 'both cores ready, synchronized nodes with identical tip' same_tip
}
start_wallet() {
  local name="$1" role="$2" wp="$3" rp="$4" password="$5" stake="${6:-no}"
  local args=()
  [[ "$stake" == no ]] || args+=(--do-pos-mining)
  "$WALLET" --wallet-file="$RUN/wallets/$role.wallet" --daemon-address="http://127.0.0.1:$rp"     --rpc-bind-ip=127.0.0.1 --rpc-bind-port="$wp" --jwt-secret="$JWT_SECRET"     --log-file="$RUN/logs/$role.log" "${args[@]}"     < <(printf '%s\n' "$password") >>"$RUN/logs/$role.console.log" 2>&1 &
  printf -v "$name" '%s' "$!"
  wait_for "$START_TIMEOUT" "$role wallet RPC" address_ready "$wp"
}
address_ready() { rpc "$1" getaddress '{}' | jq -e '.result.address | length>0' >/dev/null; }
start_wallets() {
  start_wallet F1 founder "$W1" "$D1" "$FOUNDER_PASSWORD"
  start_wallet F2 project "$W2" "${1:-$D2}" "$PROJECT_PASSWORD"
}
wallet_sync() {
  local top h
  h="$(height "$2")" || return 1
  top="$(rpc "$1" get_wallet_info '{"collect_utxo_data":false}' | jq -er '.result.current_height')" || return 1
  (( top == h-1 ))
}
sync_wallets() {
  wait_for "$START_TIMEOUT" 'founder synced' wallet_sync "$W1" "$D1"
  wait_for "$START_TIMEOUT" 'project synced' wallet_sync "$W2" "${1:-$D2}"
}
balance() { local r; r="$(rpc "$1" getbalance '{}')" || return 1; uint_field "$r" balance; }
wallet_balance_is() { local b; b="$(balance "$1")" || return 1; [[ "$b" == "$2" ]]; }
mine_start() {
  rpc "$1" start_mining "$(jq -cn --arg a "$2" --argjson n "$THREADS" '{miner_address:$a,threads_count:$n}')" >/dev/null
}
mine_stop() { rpc "$1" stop_mining '{}' >/dev/null; }
mine_to() {
  local port="$1" target="$2" h
  h="$(height "$port")"
  if (( h < target )); then
    mine_start "$port" "$FOUNDER"
    wait_for "$TIMEOUT" "chain size >= $target on $port" at_height "$port" "$target"
    mine_stop "$port"
  fi
}
pair_and_wallets() {
  wait_for "$START_TIMEOUT" 'tips converge' same_tip
  sync_wallets
}
tx_params() { jq -cn --arg tx "$1" '{tx_hash:$tx}'; }
confirmed() {
  rpc "$1" get_tx_details "$(tx_params "$2")" |
    jq -e --arg tx "$2" '.result.tx_info.id==$tx and .result.tx_info.keeper_block>=1' >/dev/null
}
confirm_mine() {
  local port="$1"; shift; local tx
  mine_start "$port" "$FOUNDER"
  for tx in "$@"; do wait_for "$TIMEOUT" "transaction $tx confirmed" confirmed "$port" "$tx"; done
  mine_stop "$port"
}
get_tx_hex() {
  rpc "$1" gettransactions "$(jq -cn --arg t "$2" '{txs_hashes:[$t]}')" |
    jq -er '.result.txs_as_hex[0] | select(type=="string" and test("^[0-9a-fA-F]+$"))'
}
transfer_params() {
  local addr="$1" amount="$2" anchor="${3:-}" asset="${4:-$NATIVE}"
  jq -cn --arg a "$addr" --arg asset "$asset" --argjson amt "$amount" --argjson fee "$FEE" --arg root "$anchor"     '{destinations:[{address:$a,amount:$amt,asset_id:$asset,payment_id:0}],fee:$fee,mixin:15,comment:"native QA",service_entries:[],out_ids_to_spend:[],proof_anchor_root:$root}'
}
send_tx() { rpc "$1" transfer "$2" | json_hash '.result.tx_hash'; }
integrated() {
  rpc "$1" make_integrated_address "$(jq -cn --arg p "$2" '{payment_id:$p}')" | jq -er '.result.integrated_address'
}
payment_is() {
  rpc "$1" get_payments "$(jq -cn --arg p "$2" '{payment_id:$p,allow_locked_transactions:true}')" |
    jq -e --arg tx "$3" --argjson amount "$4" '.result.payments | length==1 and .[0].tx_hash==$tx and .[0].amount==$amount' >/dev/null
}
raw_params() { jq -cn --arg h "$1" '{tx_as_hex:$h,tx_as_base64:""}'; }

echo "Isolated run: $RUN (original devnet is read-only)"
stage native_ctest
ctest --test-dir "$BUILD_DIR" -N -R '^native_' >"$RUN/logs/ctest-list.log"
grep -Eq 'Total Tests: [1-9][0-9]*$' "$RUN/logs/ctest-list.log" || die "No native CTest targets; configure/build the test suite"
ctest --test-dir "$BUILD_DIR" --output-on-failure -R '^native_' >"$RUN/logs/ctest.log" 2>&1 || {
  cat "$RUN/logs/ctest.log" >&2
  die "Native CTest failed"
}
pass 'all discovered native CTest targets passed'
if [[ "$MODE" == --security ]]; then
  security_run
  stage shutdown
  stop_all
  pass 'isolated processes stopped'
  echo "Integration $MODE PASS. Results: $RESULT"
  exit 0
fi
stage wallet_reset
# Reset only the copied wallets' cached transfers, never their private keys.
for role in founder project; do
  password="$FOUNDER_PASSWORD"; [[ "$role" == founder ]] || password="$PROJECT_PASSWORD"
  printf '%s\n' "$password" | "$WALLET" --offline-mode --wallet-file="$RUN/wallets/$role.wallet"     --log-file="$RUN/logs/$role.reset.log" resync >>"$RUN/logs/$role.reset.console.log" 2>&1
done
unset password
stage genesis_and_network
start_pair
for node in "$D1" "$D2"; do
  assert_eq "$(height "$node")" 1 genesis_chain_size
  r="$(rpc "$node" getblockheaderbyheight '{"height":0}')"
  assert_eq "$(jq -r '.result.block_header.hash' <<<"$r")" "$GENESIS" genesis_hash
  assert_eq "$(uint_field "$(info "$node")" total_coins)" "$GENESIS_TOTAL" genesis_emission
done
start_wallets
FOUNDER="$(rpc "$W1" getaddress '{}' | jq -er '.result.address')"
PROJECT="$(rpc "$W2" getaddress '{}' | jq -er '.result.address')"
[[ "$FOUNDER" != "$PROJECT" ]] || die "Same wallet"
wait_for "$START_TIMEOUT" 'founder genesis allocation' wallet_balance_is "$W1" 1000000000000000000
wait_for "$START_TIMEOUT" 'project genesis allocation' wallet_balance_is "$W2" 9000000000000000000
pass 'same genesis, two peers, exact 1M / 9M premine'
stage pow_and_maturity
mine_to "$D1" 31
pair_and_wallets
h="$(height "$D1")"
expected_founder=$((1000000000000000000+(h-1)*COIN))
assert_eq "$(balance "$W1")" "$expected_founder" founder_rewards
assert_eq "$(balance "$W2")" 9000000000000000000 project_unchanged
assert_eq "$(uint_field "$(info "$D1")" total_coins)" "$(decimal_add "$expected_founder" 9000000000000000000)" emission
r="$(rpc "$D2" getblockheaderbyheight '{"height":1}')"
jq -e '.result.block_header | .major_version==1 and .minor_version==0 and .reward_known and .reward==1000000000000' <<<"$r" >/dev/null
b="$(rpc "$W1" getbalance '{}')"
unlocked="$(uint_field "$b" unlocked_balance)"
(( unlocked > 1000000000000000000 && unlocked < expected_founder )) || die "Coinbase maturity accounting"
pass "chain size $h, gross rewards and exact emission"
stage rpc_auth
body="$(request getbalance '{}')"; token="$(jwt "$body" "$JWT_SECRET")"
auth_code() {
  curl -sS --noproxy '*' --connect-timeout 3 --max-time 15 -o /dev/null -w '%{http_code}'     -H 'Content-Type: application/json' "$@" --data-binary "$body" "http://127.0.0.1:$W1/json_rpc"
}
assert_eq "$(auth_code)" 401 missing_JWT
assert_eq "$(auth_code -H "CryptoPlatform-Access-Token: $(jwt "$body" wrong-test-key)")" 401 wrong_JWT
assert_eq "$(auth_code -H "CryptoPlatform-Access-Token: $token")" 200 valid_JWT
assert_eq "$(auth_code -H "CryptoPlatform-Access-Token: $token")" 401 replay_JWT
assert_eq "$(auth_code -H "CryptoPlatform-Access-Token: $(jwt "${body} " "$JWT_SECRET")")" 401 changed_body
assert_eq "$(auth_code -H "Zano-Access-Token: $(jwt "$body" "$JWT_SECRET")")" 401 retired_header
assert_eq "$(auth_code -H "CryptoPlatform-Access-Token: $(jwt "$body" "$JWT_SECRET")" -H 'Origin: https://qa.invalid')" 403 browser_origin
pass 'missing, wrong, valid, replayed, modified, retired and Origin checks'
stage aead
clear="$(printf '%s' 'native QA encryption sample' | openssl base64 -A)"
enc="$(rpc "$W1" encrypt_data "$(jq -cn --arg b "$clear" '{buff:$b}')" | jq -er '.result.res_buff')"
[[ "$enc" != "$clear" ]] || die "Plaintext returned"
enc_params="$(jq -cn --arg b "$enc" '{buff:$b}')"
assert_eq "$(rpc "$W1" decrypt_data "$enc_params" | jq -er '.result.res_buff')" "$clear" plaintext_roundtrip
expect_reject "$W2" decrypt_data "$enc_params"
# Truncate an encoded frame by four characters. Authentication must not succeed.
expect_reject "$W1" decrypt_data "$(jq -cn --arg b "${enc:0:${#enc}-4}" '{buff:$b}')"
pass 'CPA1 round-trip; wrong wallet and truncated data rejected'
stage invalid_transfer
params="$(transfer_params "$PROJECT" 100000000000000)"
expect_reject "$W1" transfer "$(jq -c '.fee=0' <<<"$params")"
expect_reject "$W1" transfer "$(jq -c '.proof_anchor_root="broken"' <<<"$params")"
expect_reject "$W1" transfer "$(jq -c '.destinations[0].amount=9000000000000000000' <<<"$params")"
expect_reject "$W1" transfer "$(jq -c '.payment_id="1234"' <<<"$params")"
pass 'zero fee, bad anchor, insufficient funds, retired RPC field'
stage payments_and_anchor
before_h="$(height "$D1")"; before_f="$(balance "$W1")"; before_p="$(balance "$W2")"
PID_TAG=1122334455667788
addr="$(integrated "$W1" "$PID_TAG")"
ROOT_HASH="$(openssl rand -hex 32)"
tx1_reply="$(rpc "$W1" transfer "$params")"
tx1="$(json_hash '.result.tx_hash' <<<"$tx1_reply")"
used="$(jq -ce '.result.used_out_ids | select(length>0)' <<<"$tx1_reply")"
tx2="$(send_tx "$W2" "$(transfer_params "$addr" 10000000000000 "$ROOT_HASH")")"
assert_hash "$tx1"; assert_hash "$tx2"
confirm_mine "$D1" "$tx1" "$tx2"
pair_and_wallets
for node in "$D1" "$D2"; do
  for tx in "$tx1" "$tx2"; do
    confirmed "$node" "$tx"
    r="$(rpc "$node" get_tx_details "$(tx_params "$tx")")"
    jq -e --argjson fee "$FEE" '.result.tx_info.fee==$fee and .result.tx_info.amount_known==false' >/dev/null <<<"$r"
  done
  r="$(rpc "$node" get_proof_anchor "$(tx_params "$tx2")")"
  jq -e --arg root "$ROOT_HASH" --arg genesis "$GENESIS" '.result.root==$root and .result.genesis_hash==$genesis and .result.confirmations>=1' >/dev/null <<<"$r"
  expect_reject "$node" get_proof_anchor "$(tx_params "$tx1")"
done
wait_for "$START_TIMEOUT" 'confirmed payment ID' payment_is "$W1" "$PID_TAG" "$tx2" 10000000000000
after_h="$(height "$D1")"
assert_eq "$(balance "$W1")" "$((before_f+(after_h-before_h)*COIN-90000000000000-FEE))" founder_after_transfers
assert_eq "$(balance "$W2")" "$((before_p+90000000000000-FEE))" project_after_transfers
assert_eq "$(uint_field "$(info "$D1")" total_coins)" "$(decimal_add "$(balance "$W1")" "$(balance "$W2")")" balances_and_emission
printf 'tx1=%s\ntx2=%s\nroot=%s\n' "$tx1" "$tx2" "$ROOT_HASH" >"$RUN/payments.txt"
pass 'two directions, commission, private amounts, Payment ID and anchor on both nodes'
stage rejected_spend_and_wire
expect_reject "$W1" transfer "$(jq -c --argjson ids "$used" '.out_ids_to_spend=$ids' <<<"$params")"
hex="$(get_tx_hex "$D1" "$tx1")"
[[ "${hex:0:2}" == 01 ]] || die "Unexpected native transaction version"
expect_reject "$D2" sendrawtransaction "$(raw_params "02${hex:2}")"
pass 'wallet rejects spent outputs; daemon rejects wrong native wire version'
stage restart_and_catchup
before_f="$(balance "$W1")"; before_p="$(balance "$W2")"; saved_tip="$(tip "$D1")"
stop_all
start_pair; start_wallets; sync_wallets
assert_eq "$(tip "$D1")" "$saved_tip" persisted_tip
assert_eq "$(balance "$W1")" "$before_f" persisted_founder
assert_eq "$(balance "$W2")" "$before_p" persisted_project
# Stop the recipient and its node; run the other node explicitly offline.
stop_all
start_node N1 node1 "$P1" "$D1" standalone
h="$(height "$D1")"; mine_to "$D1" "$((h+3))"
new_tip="$(tip "$D1")"; stop_pid N1
start_pair; start_wallets; sync_wallets
assert_eq "$(tip "$D2")" "$new_tip" catchup_tip
assert_eq "$(balance "$W2")" "$before_p" project_no_duplicate_balance
assert_eq "$(balance "$W1")" "$((before_f+($(height "$D1")-h)*COIN))" founder_catchup_rewards
pass 'restart from saved files; lagging node catches up'
if [[ "$MODE" == --smoke ]]; then
  skip pos 'run --full'
  skip reorg 'run --full'
  skip assets 'run --full'
else
  stage pos
  # The PoS wallet needs mature outputs with an adequate decoy pool.
  mine_to "$D1" "$(( $(height "$D1")+11 ))"; pair_and_wallets
  old_pos="$(info "$D1" | jq -er '.result.last_pos_timestamp')"
  stop_pid F2
  start_wallet F2 project "$W2" "$D2" "$PROJECT_PASSWORD" yes
  pos_found() { local t; t="$(info "$D1" | jq -er '.result.last_pos_timestamp')" || return 1; (( t > old_pos )); }
  wait_for "$TIMEOUT" 'a new PoS block accepted on node1' pos_found
  stop_pid F2
  wait_for "$START_TIMEOUT" 'PoS tip converged' same_tip
  pos_tip="$(tip "$D1")"
  r="$(rpc "$D1" get_main_block_details "$(jq -cn --arg id "$pos_tip" '{id:$id}')")"
  jq -e '.result.block_details.type==0 and .result.block_details.is_orphan==false' >/dev/null <<<"$r"
  start_wallet F2 project "$W2" "$D2" "$PROJECT_PASSWORD"
  pair_and_wallets
  pass "accepted PoS block $pos_tip, propagated to both nodes"
  stage reorg
  mine_to "$D1" "$(( $(height "$D1")+11 ))"; pair_and_wallets
  stop_all
  start_node N1 node1 "$P1" "$D1" standalone
  start_node N2 node2 "$P2" "$D2" standalone
  start_wallets "$D1"; sync_wallets "$D1"
  ptag=aabbccddeeff1234
  reorg_addr="$(integrated "$W2" "$ptag")"
  reorg_tx="$(send_tx "$W1" "$(transfer_params "$reorg_addr" 5000000000000)")"
  confirm_mine "$D1" "$reorg_tx"; sync_wallets "$D1"
  wait_for "$START_TIMEOUT" 'payment on branch A' payment_is "$W2" "$ptag" "$reorg_tx" 5000000000000
  branch_a="$(tip "$D1")"; ha="$(height "$D1")"
  pow_work() {
    rpc "$1" get_main_block_details "$(jq -cn --arg id "$(tip "$1")" '{id:$id}')" |
      jq -er '.result.block_details | select(.type==1) | .cumulative_diff_precise_adjusted | select(test("^[0-9]+$"))'
  }
  work_a="$(pow_work "$D1")"
  reorg_hex="$(get_tx_hex "$D1" "$reorg_tx")"
  # This valid transaction is unknown on B. Corrupt the last byte before
  # submitting; later the original bytes must be accepted. A format or proof
  # failure is valid here; this is not a separate consensus-proof-vector test.
  last="${reorg_hex: -2}"; bad="$(printf '%02x' "$((16#$last ^ 1))")"
  expect_reject "$D2" sendrawtransaction "$(raw_params "${reorg_hex:0:${#reorg_hex}-2}$bad")"
  mine_to "$D2" "$((ha+5))"
  # Both branches share identical PoS history and diverge only by PoW.
  # Ensure greater adjusted accumulated PoW, not just greater height.
  work_b="$(pow_work "$D2")"
  deadline=$((SECONDS+TIMEOUT))
  while ! decimal_gt "$work_b" "$work_a"; do
    (( SECONDS < deadline )) || die "Branch B did not accumulate greater PoW"
    mine_to "$D2" "$(( $(height "$D2")+1 ))"
    work_b="$(pow_work "$D2")"
  done
  branch_b="$(tip "$D2")"
  printf 'A=%s adjusted_pow=%s\nB=%s adjusted_pow=%s\n' "$branch_a" "$work_a" "$branch_b" "$work_b" >"$RUN/fork.txt"
  [[ "$branch_a" != "$branch_b" ]] || die "Branches did not diverge"
  stop_all
  start_pair
  assert_eq "$(tip "$D1")" "$branch_b" stronger_branch_selected
  [[ "$(tip "$D1")" != "$branch_a" ]] || die "Orphan tip still main"
  r="$(rpc_raw "$D1" get_tx_details "$(tx_params "$reorg_tx")")"
  jq -e '(.error.code == -14) or (.result.tx_info.keeper_block==-1)' <<<"$r" >/dev/null ||
    die "Orphan payment still confirmed, or unverifiable RPC response"
  start_wallets; sync_wallets
  # Orphaned valid tx may already be back in pool; if not, resubmit exact bytes.
  r="$(rpc_raw "$D1" get_tx_details "$(tx_params "$reorg_tx")")"
  if ! jq -e --arg tx "$reorg_tx" '.result.tx_info.id==$tx and .result.tx_info.keeper_block==-1' >/dev/null <<<"$r"; then
    rpc "$D1" sendrawtransaction "$(raw_params "$reorg_hex")" >/dev/null
  fi
  confirm_mine "$D1" "$reorg_tx"; pair_and_wallets
  wait_for "$START_TIMEOUT" 'exactly one payment after reorg' payment_is "$W2" "$ptag" "$reorg_tx" 5000000000000
  pass "divergent branches, corrupted tx rejected, replacement B and one reconfirmed payment"
  stage assets
  # Wait for the ordinary confidential inputs to mature between operations.
  mature() { mine_to "$D1" "$(( $(height "$D1")+11 ))"; pair_and_wallets; }
  dests() { jq -cn --arg a "$1" --argjson amt "$2" --arg asset "$NATIVE" '[{address:$a,amount:$amt,asset_id:$asset,payment_id:0}]'; }
  asset_info() { rpc "$D2" get_asset_info "$(jq -cn --arg a "$asset" '{asset_id:$a}')"; }
  asset_supply() { asset_info | jq -er '.result.asset_descriptor.current_supply'; }
  asset_balance() { rpc "$1" getbalance '{}' | jq -er --arg a "$asset" '.result.balances[]|select(.asset_info.asset_id==$a)|.total'; }
  mature
  r="$(rpc "$W1" deploy_asset "$(jq -cn --argjson d "$(dests "$FOUNDER" 1000)"     '{destinations:$d,asset_descriptor:{total_max_supply:2000,current_supply:1000,decimal_point:0,ticker:"CPQA",full_name:"CryptoPlatform QA",meta_info:"",hidden_supply:false},do_not_split_destinations:false}')")"
  asset="$(json_hash '.result.new_asset_id' <<<"$r")"; tx="$(json_hash '.result.tx_id' <<<"$r")"
  confirm_mine "$D1" "$tx"; pair_and_wallets; assert_eq "$(asset_supply)" 1000 initial_asset_supply
  for w in "$W1" "$W2"; do rpc "$w" assets_whitelist_add "$(jq -cn --arg a "$asset" '{asset_id:$a}')" >/dev/null; done
  mature
  tx="$(send_tx "$W1" "$(transfer_params "$PROJECT" 100 '' "$asset")")"
  confirm_mine "$D1" "$tx"; pair_and_wallets; assert_eq "$(asset_balance "$W2")" 100 recipient_asset
  mature
  r="$(rpc "$W1" emit_asset "$(jq -cn --arg a "$asset" --argjson d "$(dests "$FOUNDER" 200)" '{asset_id:$a,destinations:$d,do_not_split_destinations:false}')")"
  tx="$(json_hash '.result.tx_id' <<<"$r")"; confirm_mine "$D1" "$tx"; pair_and_wallets
  assert_eq "$(asset_supply)" 1200 emitted_asset_supply
  mature
  r="$(rpc "$W1" burn_asset "$(jq -cn --arg a "$asset" '{asset_id:$a,burn_amount:50,point_tx_to_address:"",native_amount:0,service_entries:[]}')")"
  tx="$(json_hash '.result.tx_id' <<<"$r")"; confirm_mine "$D1" "$tx"; pair_and_wallets
  assert_eq "$(asset_supply)" 1150 burned_asset_supply
  assert_eq "$(asset_balance "$W1")" 1050 founder_asset
  assert_eq "$(asset_balance "$W2")" 100 project_asset
  pass "asset $asset: deploy, transfer, emit, burn"
fi
stage shutdown
stop_all
pass 'isolated processes stopped'
echo "Integration $MODE PASS. Results: $RESULT"

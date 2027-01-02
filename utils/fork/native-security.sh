#!/usr/bin/env bash
# Sourced by native-integration.sh. All tests use copies of a stopped devnet.
# The limited Epee portable-storage codec below handles the existing
# /getblocks.bin RPC; no SDK, interpreter, or new daemon endpoint is needed.

PS_HEADER=011101010101020101

hex_of() { od -An -v -tx1 | tr -d '[:space:]'; }
hex_to_bytes() {
  local h="$1" escaped
  [[ "$h" =~ ^([0-9a-fA-F]{2})+$ ]] || return 1
  escaped="$(sed 's/../\\x&/g' <<<"$h")" || return 1
  printf '%b' "$escaped"
}
# Epee packed sizes: two low bits select 1/2/4/8 little-endian bytes.
ps_le_hex() {
  local n="$1" count="$2" i
  for ((i=0;i<count;i++)); do printf '%02x' "$(( (n >> (8*i)) & 255 ))"; done
}
ps_size_hex() {
  local n="$1"
  (( n >= 0 && n <= 1073741823 )) || return 1
  if (( n < 64 )); then ps_le_hex "$((n*4))" 1
  elif (( n < 16384 )); then ps_le_hex "$((n*4+1))" 2
  else ps_le_hex "$((n*4+2))" 4; fi
}
ps_key_hex() { printf '%02x' "${#1}"; printf '%s' "$1" | hex_of; }
ps_getblocks_request() {
  local h="$1" ids="$2" version="$3" proofs="$4"
  [[ "$ids" =~ ^([0-9a-f]{64})+$ ]] || return 1
  [[ "$proofs" == 0 || "$proofs" == 1 ]] || return 1
  printf '%s' "$PS_HEADER"
  ps_size_hex 4
  ps_key_hex block_ids; printf '0a'; ps_size_hex "$((${#ids}/2))"; printf '%s' "$ids"
  ps_key_hex include_proofs; printf '0b%02x' "$proofs"
  ps_key_hex minimum_height; printf '05'; ps_le_hex "$h" 8
  ps_key_hex protocol_version; printf '05'; ps_le_hex "$version" 8
}
# Parse the binary response as bounded hex, preserving exact byte sequences.
# Read functions update PS_POS and PS_VALUE in the caller, not a subshell.
ps_take() {
  local n="$1"
  (( n >= 0 && n <= (${#PS_HEX}-PS_POS)/2 )) || return 1
  PS_VALUE="${PS_HEX:PS_POS:n*2}"
  PS_POS=$((PS_POS+2*n))
}
ps_uint() {
  local n="$1" i v=0
  ps_take "$n" || return 1
  # Only metadata sizes/heights are decoded to numbers; output indexes are skipped.
  if (( n == 8 )) && (( 16#${PS_VALUE:14:2} >= 128 )); then return 1; fi
  for ((i=n-1;i>=0;i--)); do v=$(( (v<<8) | 16#${PS_VALUE:i*2:2} )); done
  PS_VALUE="$v"
}
ps_size() {
  local tag n
  (( PS_POS+2 <= ${#PS_HEX} )) || return 1
  tag=$((16#${PS_HEX:PS_POS:2} & 3))
  n=$((1<<tag))
  ps_uint "$n" || return 1
  PS_VALUE=$((PS_VALUE>>2))
}
ps_string() {
  local n
  ps_size || return 1; n="$PS_VALUE"
  ps_take "$n"
}
ps_name() {
  local n
  ps_uint 1 || return 1; n="$PS_VALUE"
  (( n > 0 && n <= 80 )) || return 1
  ps_take "$n" || return 1
  PS_VALUE="$(hex_to_bytes "$PS_VALUE")" || return 1
  [[ "$PS_VALUE" =~ ^[a-zA-Z0-9_]+$ ]]
}
ps_skip_item() {
  local t="$1" depth="$2" n i
  (( depth <= 8 )) || return 1
  if (( t & 128 )); then
    ps_size || return 1; n="$PS_VALUE"
    (( n <= 20000 )) || return 1
    for ((i=0;i<n;i++)); do ps_skip_item "$((t&127))" "$((depth+1))" || return 1; done
    return 0
  fi
  case "$t" in
    1|5|9) ps_take 8 ;;
    2|6) ps_take 4 ;;
    3|7) ps_take 2 ;;
    4|8|11) ps_take 1 ;;
    10) ps_string ;;
    12)
      ps_size || return 1; n="$PS_VALUE"
      (( n <= 128 )) || return 1
      for ((i=0;i<n;i++)); do
        ps_name && ps_uint 1 || return 1
        ps_skip_item "$PS_VALUE" "$((depth+1))" || return 1
      done ;;
    *) return 1 ;;
  esac
}
ps_block_section() {
  local capture="$1" n i k t j count
  ps_size || return 1; n="$PS_VALUE"; (( n<=32 )) || return 1
  for ((i=0;i<n;i++)); do
    ps_name || return 1; k="$PS_VALUE"; ps_uint 1 || return 1; t="$PS_VALUE"
    case "$k:$t" in
      block:10)
        ps_string || return 1
        if (( capture )); then PS_BLOCK="$PS_VALUE"; fi ;;
      txs:138)
        ps_size || return 1; count="$PS_VALUE"; (( count<=1000 )) || return 1
        for ((j=0;j<count;j++)); do
          ps_string || return 1
          if (( capture )); then PS_TXS+=("$PS_VALUE"); fi
        done ;;
      compact:11)
        ps_uint 1 || return 1
        if (( capture )); then PS_COMPACT="$PS_VALUE"; fi ;;
      *) ps_skip_item "$t" 0 || return 1 ;;
    esac
  done
}
ps_decode_getblocks() {
  local PS_HEX="$1" PS_POS=0 PS_VALUE n i k t j blocks
  PS_BLOCK= PS_TXS=() PS_COMPACT= PS_STATUS= PS_START= PS_CURRENT= PS_PROTOCOL=
  [[ "$PS_HEX" =~ ^([0-9a-f]{2})+$ ]] || return 1
  ps_take 9 && [[ "$PS_VALUE" == "$PS_HEADER" ]] || return 1
  ps_size || return 1; n="$PS_VALUE"; (( n<=32 )) || return 1
  for ((i=0;i<n;i++)); do
    ps_name || return 1; k="$PS_VALUE"; ps_uint 1 || return 1; t="$PS_VALUE"
    case "$k:$t" in
      blocks:140)
        ps_size || return 1; blocks="$PS_VALUE"; (( blocks<=1000 )) || return 1
        for ((j=0;j<blocks;j++)); do ps_block_section "$((j==0))" || return 1; done ;;
      status:10) ps_string || return 1; PS_STATUS="$(hex_to_bytes "$PS_VALUE")" || return 1 ;;
      start_height:5) ps_uint 8 || return 1; PS_START="$PS_VALUE" ;;
      current_height:5) ps_uint 8 || return 1; PS_CURRENT="$PS_VALUE" ;;
      protocol_version:5) ps_uint 8 || return 1; PS_PROTOCOL="$PS_VALUE" ;;
      *) ps_skip_item "$t" 0 || return 1 ;;
    esac
  done
  (( PS_POS == ${#PS_HEX} )) && [[ -n "$PS_STATUS" && -n "$PS_PROTOCOL" && -n "$PS_START" && -n "$PS_CURRENT" ]]
}
qa_getblocks() {
  local port="$1" h="$2" ids="$3" version="$4" req answer
  req="$(ps_getblocks_request "$h" "$ids" "$version" 1)" || die "encode getblocks.bin"
  hex_to_bytes "$req" >"$RUN/getblocks.request" || die "binary request"
  # Bound the response to the small isolated devnet. Never accept transport
  # failure or malformed encoding as a successful negative test.
  curl -fsS --noproxy '*' --connect-timeout 3 --max-time 25 --max-filesize 8388608 \
    -H 'Content-Type: application/octet-stream' --data-binary @"$RUN/getblocks.request" \
    "http://127.0.0.1:$port/getblocks.bin" >"$RUN/getblocks.response" || die "binary RPC transport"
  answer="$(hex_of <"$RUN/getblocks.response")"
  ps_decode_getblocks "$answer" || die "Invalid portable-storage response"
}
mutate_scalar() {
  local hex="$1" needle="$2" before after last new
  [[ "$hex" =~ ^([0-9a-f]{2})+$ && "$needle" =~ ^[0-9a-f]{64}$ && "$hex" == *"$needle"* ]] || return 1
  before="${hex%%"$needle"*}"; after="${hex#*"$needle"}"
  # One occurrence on a byte boundary; do not corrupt lengths or type tags.
  (( ${#before}%2==0 )) && [[ "$after" != *"$needle"* ]] || return 1
  last="${needle:0:2}"; new="$(printf '%02x' "$((16#$last ^ 1))")"
  printf '%s%s%s%s\n' "$before" "$new" "${needle:2}" "$after"
}
security_self_test() (
  local req fixture needle='1122334455667788990011223344556677889900112233445566778899001122'
  assert_eq "$(ps_size_hex 63)" fc size63
  assert_eq "$(ps_size_hex 64)" 0101 size64
  assert_eq "$(ps_size_hex 16384)" 02000100 size16384
  assert_eq "$(hex_to_bytes 01020aff | hex_of)" 01020aff bytes
  req="$(ps_getblocks_request 7 "$needle" 1 1)"
  assert_eq "$req" "${PS_HEADER}1009626c6f636b5f6964730a80${needle}0e696e636c7564655f70726f6f66730b010e6d696e696d756d5f6865696768740507000000000000001070726f746f636f6c5f76657273696f6e050100000000000000" request_vector
  # Real wire layout fixture: one section, full block, tx string, uint64 array,
  # nested output-index section and top-level heights/protocol/status.
  fixture="${PS_HEADER}14"
  fixture+="$(ps_key_hex blocks)8c04"
  fixture+="18$(ps_key_hex block)0a080102$(ps_key_hex txs)8a04080304"
  fixture+="$(ps_key_hex compact)0b00$(ps_key_hex coinbase_global_outs)85040500000000000000"
  fixture+="$(ps_key_hex tx_global_outs)8c0404$(ps_key_hex v)85040600000000000000"
  fixture+="$(ps_key_hex unused)0a0461"
  fixture+="$(ps_key_hex current_height)050800000000000000"
  fixture+="$(ps_key_hex protocol_version)050100000000000000"
  fixture+="$(ps_key_hex start_height)050700000000000000"
  fixture+="$(ps_key_hex status)0a084f4b"
  ps_decode_getblocks "$fixture" || die "portable response fixture"
  assert_eq "$PS_BLOCK" 0102 block
  assert_eq "${PS_TXS[0]}" 0304 transaction
  assert_eq "$PS_STATUS:$PS_PROTOCOL:$PS_CURRENT:$PS_START:$PS_COMPACT" "OK:1:8:7:0" metadata
  if ps_decode_getblocks "${fixture:0:${#fixture}-2}"; then die "truncated binary accepted"; fi
  assert_eq "$(qa_block_params 01 02)" '{"b":"01","explicit_txs":[{"blob":"02"}]}' submitblock_schema
  assert_eq "$(mutate_scalar "00${needle}ff" "$needle")" "0010${needle:2}ff" scalar
  if mutate_scalar "$needle$needle" "$needle" || mutate_scalar "0${needle}0" "$needle"; then die "ambiguous scalar accepted"; fi
)

# A completed --full result is the only supported source. Never modify it.
security_source_idle() {
  local dir="$1" processes
  processes="$(ps -eo args=)" || die "Cannot inspect baseline process state"
  if awk -v d="$dir/" '
    index($0,d) && $0 ~ /(^|[\/ ])cryptoplatform(d|-wallet)([ ]|$)/ {found=1}
    END {exit !found}' <<<"$processes"; then die "QA baseline still has a daemon/wallet process"; fi
}
security_prepare_source() {
  [[ -n "${QA_BASE_RUN:-}" ]] || die 'Set QA_BASE_RUN to a completed --full run'
  SEC_BASE="$(realpath -e -- "$QA_BASE_RUN")" || die "Missing baseline"
  [[ "$(dirname "$SEC_BASE")" == "$(realpath -e -- "$RUN_ROOT")" && "$(basename "$SEC_BASE")" == native.* ]] ||
    die "Baseline must be a native.* directory directly under QA_RUN_ROOT"
  [[ -f "$SEC_BASE/results.tsv" && -d "$SEC_BASE/node1" && -d "$SEC_BASE/node2" && -d "$SEC_BASE/wallets" ]] || die "Incomplete baseline"
  awk -F '\t' '$2=="FAIL"{bad=1} $1=="assets"&&$2=="PASS"{a=1} $1=="reorg"&&$2=="PASS"{r=1} $1=="shutdown"&&$2=="PASS"{s=1} END{exit !(a&&r&&s&&!bad)}' "$SEC_BASE/results.tsv" ||
    die "Baseline must be a successfully completed full run"
  local links
  links="$(find "$SEC_BASE/node1" "$SEC_BASE/node2" "$SEC_BASE/wallets" -type l -print -quit)" || die "Cannot inspect baseline directories"
  [[ -z "$links" ]] || die "Baseline contains symlinks"
  security_source_idle "$SEC_BASE"
}
qa_clone_dir() {
  local source="$1" dest="$2"
  mkdir -p "$dest"
  cp -a --reflink=auto --sparse=always "$source/." "$dest/"
}
security_copy_nodes() {
  security_source_idle "$SEC_BASE"
  qa_clone_dir "$SEC_BASE/node1" "$RUN/node1"
  qa_clone_dir "$SEC_BASE/node2" "$RUN/node2"
  printf 'baseline=%s\n' "$(basename "$SEC_BASE")" >"$RUN/security-baseline.txt"
}
# Strict protocol assertions: an HTTP failure, wrong error code, or a BUSY
# response can never masquerade as an invalid proof being rejected.
rpc_error_is() {
  local port="$1" method="$2" params="$3" code="$4" r
  r="$(rpc_raw "$port" "$method" "$params")" || die "Transport error: $method"
  jq -e --argjson code "$code" '.error.code==$code' <<<"$r" >/dev/null ||
    die "$method: expected JSON-RPC error $code, got $(jq -c '{error,status:.result.status}' <<<"$r")"
}
qa_chain_snapshot() {
  local r
  r="$(info "$1")" || return 1
  jq -ce '.result | {height,last_block_hash,total_coins,tx_count}' <<<"$r"
}
qa_pool_size() { info "$1" | jq -er '.result.tx_pool_size'; }
qa_tx_details() { rpc "$1" get_tx_details "$(tx_params "$2")"; }
qa_tx_json() { jq -er '.result.tx_info.object_in_json' | openssl base64 -A -d | jq -ce 'select(.version==1)'; }
qa_tx_blob() { jq -er '.result.tx_info.blob' | openssl base64 -A -d | hex_of; }
qa_block_params() { jq -cn --arg b "$1" --arg tx "$2" '{b:$b,explicit_txs:[{blob:$tx}]}'; }
qa_bad_raw() {
  local port="$1" hex="$2" r
  r="$(rpc_raw "$port" sendrawtransaction "$(raw_params "$hex")")" || die "raw tx transport error"
  jq -e '.error==null and .result.status=="Failed"' <<<"$r" >/dev/null ||
    die "Expected actual tx rejection, got $(jq -c '{error,status:.result.status}' <<<"$r")"
}
# Each test gets a pristine database with the same parent. The mined
# block is byte-identical in proof cases; only one scalar in explicit_txs
# changes. Tx ID is a hash of the prefix, so its original PoW remains valid.
qa_probe_block() {
  local label="$1" b="$2" tx="$3" code="$4" reason="${5:-}" dir="probe-$1"
  qa_clone_dir "$RUN/node2" "$RUN/$dir"
  start_node N2 "$dir" "$P2" "$D2" standalone
  assert_eq "$(qa_chain_snapshot "$D2")" "$PARENT_SNAPSHOT" probe_parent
  rpc_error_is "$D2" submitblock "$(qa_block_params "$b" "$tx")" "$code"
  assert_eq "$(qa_chain_snapshot "$D2")" "$PARENT_SNAPSHOT" rejected_block_state
  # Flush logs on shutdown, then verify the actual consensus path.
  stop_pid N2
  if [[ -n "$reason" ]]; then
    grep -R -Fq -- "$reason" "$RUN/logs/$dir" "$RUN/logs/$dir.console.log" ||
      die "Expected consensus diagnostic: $reason (see $dir logs)"
  fi
  pass "$label rejected; height, tip, emission and transaction count unchanged"
}
security_run() {
  stage security_baseline
  security_copy_nodes
  # Confirm copied databases really are the same chain before any test.
  start_pair
  for node in "$D1" "$D2"; do
    r="$(rpc "$node" getblockheaderbyheight '{"height":0}')"
    assert_eq "$(jq -r '.result.block_header.hash' <<<"$r")" "$GENESIS" baseline_genesis
    assert_eq "$(qa_pool_size "$node")" 0 baseline_empty_pool
  done
  start_wallets; sync_wallets
  FOUNDER="$(rpc "$W1" getaddress '{}' | jq -er '.result.address')"
  PROJECT="$(rpc "$W2" getaddress '{}' | jq -er '.result.address')"
  [[ "$FOUNDER" != "$PROJECT" ]] || die "identical wallets"
  PARENT_HEIGHT="$(height "$D1")"; PARENT="$(tip "$D1")"; assert_hash "$PARENT"
  (( PARENT_HEIGHT>=31 )) || die "baseline too short"
  PARENT_SNAPSHOT="$(qa_chain_snapshot "$D1")"
  assert_eq "$(qa_chain_snapshot "$D2")" "$PARENT_SNAPSHOT" baseline_peer_state
  pass "copied full run; matching genesis, tip and empty pools at chain size $PARENT_HEIGHT"

  stage binary_protocol
  qa_getblocks "$D1" "$((PARENT_HEIGHT-1))" "$PARENT$GENESIS" 1
  assert_eq "$PS_STATUS:$PS_PROTOCOL:$PS_START:$PS_CURRENT:$PS_COMPACT" "OK:1:$((PARENT_HEIGHT-1)):$PARENT_HEIGHT:0" native_full_sync
  [[ "$PS_BLOCK" == 01* ]] || die "missing full native block"
  qa_getblocks "$D1" "$((PARENT_HEIGHT-1))" "$PARENT$GENESIS" 2
  assert_eq "$PS_STATUS:$PS_PROTOCOL" BAD_ARG:1 retired_protocol
  qa_getblocks "$D1" "$((PARENT_HEIGHT-1))" "$(printf '%064d' 0)" 1
  assert_eq "$PS_STATUS" GENESIS_MISMATCH foreign_genesis
  pass 'full binary sync OK; wrong protocol and foreign genesis rejected'

  stage isolated_readiness
  stop_all
  start_node N1 node1 "$P1" "$D1" listener
  assert_eq "$(info "$D1" | jq -er '.result.daemon_network_state')" 0 disconnected_state
  tmpl="$(jq -cn --arg a "$FOUNDER" '{wallet_address:$a,pos_block:false}')"
  rpc_error_is "$D1" getblocktemplate "$tmpl" -9
  rpc_error_is "$D1" submitblock '{"b":"01","explicit_txs":[]}' -9
  r="$(rpc_raw "$D1" getheight '{}')"
  assert_eq "$(jq -r '.result.status' <<<"$r")" BUSY disconnected_height
  stop_pid N1
  start_node N1 node1 "$P1" "$D1" standalone
  assert_eq "$(info "$D1" | jq -er '.result.daemon_network_state')" 6 explicit_offline_state
  rpc "$D1" getblocktemplate "$tmpl" >/dev/null
  pass 'disconnected online node refuses mining/submit; explicit offline mode works'

  stage rpc_schema_boundary
  rpc "$D1" get_confidential_output '{"index":0}' >/dev/null
  expect_reject "$D1" get_confidential_output '{"index":0,"amount":0}'
  expect_reject "$D1" submitblock '["01"]'
  rpc_error_is "$D1" submitblock '{"b":"01","explicit_txs":[]}' -6
  # Removed HTTP JSON shortcut must not serve a successful request.
  status="$(curl -sS --noproxy '*' --connect-timeout 3 --max-time 10 -o "$RUN/legacy-http.response" -w '%{http_code}' \
    -H 'Content-Type: application/json' --data '{}' "http://127.0.0.1:$D1/getheight")" || die "legacy HTTP transport"
  [[ "$status" == 404 ]] || die "Expected HTTP 404 for retired shortcut, got $status"
  assert_eq "$(qa_chain_snapshot "$D1")" "$PARENT_SNAPSHOT" rpc_boundary_state
  pass 'native object schemas; malformed block rejected; retired HTTP path unavailable'

  stage signed_fixture
  # A separate clone of the founder wallet makes a truly conflicting
  # signed spend on an isolated copy of the pre-spend chain.
  cp -- "$RUN/wallets/founder.wallet" "$RUN/wallets/founder_conflict.wallet"
  qa_clone_dir "$RUN/node2" "$RUN/conflict"
  start_wallet F1 founder "$W1" "$D1" "$FOUNDER_PASSWORD"
  wait_for "$START_TIMEOUT" 'founder synced to fixture parent' wallet_sync "$W1" "$D1"
  start_node N2 conflict "$P2" "$D2" standalone
  start_wallet F2 founder_conflict "$W2" "$D2" "$FOUNDER_PASSWORD"
  wait_for "$START_TIMEOUT" 'conflict wallet synced' wallet_sync "$W2" "$D2"
  assert_eq "$(rpc "$W2" getaddress '{}' | jq -er '.result.address')" "$FOUNDER" conflict_wallet
  p="$(transfer_params "$PROJECT" "$COIN")"
  r="$(rpc "$W1" transfer "$p")"
  TX="$(json_hash '.result.tx_hash' <<<"$r")"
  ids="$(jq -ce '.result.used_out_ids | select(length>0)' <<<"$r")"
  # Same selected UTXOs, different ordinary payment, different tx ID.
  p="$(jq -c --argjson ids "$ids" --argjson amount "$((COIN/2))" '.out_ids_to_spend=$ids|.destinations[0].amount=$amount' <<<"$p")"
  r="$(rpc "$W2" transfer "$p")"
  CONFLICT_TX="$(json_hash '.result.tx_hash' <<<"$r")"
  [[ "$TX" != "$CONFLICT_TX" ]] || die "conflicting tx ID identical"
  r="$(qa_tx_details "$D2" "$CONFLICT_TX")"
  CONFLICT_HEX="$(qa_tx_blob <<<"$r")"; [[ "$CONFLICT_HEX" =~ ^01([0-9a-f]{2})+$ ]] || die "no conflicting blob"
  conflict_images="$(jq -ce '[.result.tx_info.ins[].key_image] | select(length>0)' <<<"$r")"
  stop_pid F2; stop_pid N2
  confirm_mine "$D1" "$TX"
  r="$(qa_tx_details "$D1" "$TX")"
  assert_eq "$(jq -er '.result.tx_info.keeper_block' <<<"$r")" "$PARENT_HEIGHT" first_child_fixture
  VALID_TX_HEX="$(get_tx_hex "$D1" "$TX")"
  assert_eq "$(qa_tx_blob <<<"$r")" "$VALID_TX_HEX" tx_blob_consistency
  jq -e --argjson other "$conflict_images" '[.result.tx_info.ins[].key_image] | any(. as $k | $other | index($k)!=null)' <<<"$r" >/dev/null ||
    die "Fixture did not spend the same key image"
  TX_JSON="$(qa_tx_json <<<"$r")"
  qa_getblocks "$D1" "$PARENT_HEIGHT" "$PARENT$GENESIS" 1
  assert_eq "$PS_STATUS:$PS_START:$PS_COMPACT" "OK:$PARENT_HEIGHT:0" mined_full_block
  assert_eq "${#PS_TXS[@]}" 1 fixture_tx_count
  assert_eq "${PS_TXS[0]}" "$VALID_TX_HEX" mined_exact_tx
  BLOCK_HEX="$PS_BLOCK"
  [[ "$BLOCK_HEX" == 01* && "${BLOCK_HEX:18:64}" == "$PARENT" && "${BLOCK_HEX: -64}" == "$TX" ]] ||
    die "Mined block layout or parent mismatch"
  BLOCK_ID="$(rpc "$D1" getblockheaderbyheight "$(jq -cn --argjson h "$PARENT_HEIGHT" '{height:$h}')" | jq -er '.result.block_header.hash')"
  assert_hash "$BLOCK_ID"
  pass 'one mined valid block, exact binary block/tx obtained; distinct signed conflict with a common key image'

  stage consensus_wire_version
  qa_probe_block block_version "02${BLOCK_HEX:2}" "$VALID_TX_HEX" -6
  stage consensus_tx_version
  qa_probe_block tx_version "$BLOCK_HEX" "02${VALID_TX_HEX:2}" -6

  stage consensus_signature
  sig="$(jq -er '[.signatures[].ZC_sig.clsags_ggx.c|select(type=="string")][0]' <<<"$TX_JSON")"
  bad="$(mutate_scalar "$VALID_TX_HEX" "$sig")" || die "Could not uniquely locate CLSAG scalar"
  qa_probe_block clsag "$BLOCK_HEX" "$bad" -7 'with wrong inputs'
  stage consensus_balance
  balance_scalar="$(jq -er '[.proofs[].zc_balance_proof.dss.c|select(type=="string")][0]' <<<"$TX_JSON")"
  bad="$(mutate_scalar "$VALID_TX_HEX" "$balance_scalar")" || die "Could not uniquely locate balance scalar"
  qa_probe_block balance_proof "$BLOCK_HEX" "$bad" -7 'check_tx_balance failed'
  stage consensus_range
  range_scalar="$(jq -er '[.proofs[].zc_outs_range_proof.bpp.r|select(type=="string")][0]' <<<"$TX_JSON")"
  bad="$(mutate_scalar "$VALID_TX_HEX" "$range_scalar")" || die "Could not uniquely locate range scalar"
  qa_probe_block range_proof "$BLOCK_HEX" "$bad" -7 'failed to verify multiple rangeproofs'

  stage consensus_valid_control
  # The unmodified original mined block must be accepted by a pristine peer.
  start_node N2 node2 "$P2" "$D2" standalone
  assert_eq "$(qa_chain_snapshot "$D2")" "$PARENT_SNAPSHOT" positive_control_parent
  rpc "$D2" submitblock "$(qa_block_params "$BLOCK_HEX" "$VALID_TX_HEX")" >/dev/null
  assert_eq "$(height "$D2")" "$((PARENT_HEIGHT+1))" positive_control_height
  assert_eq "$(tip "$D2")" "$BLOCK_ID" positive_control_hash
  confirmed "$D2" "$TX"
  pass 'same block with unchanged proofs accepted; exact original block ID'

  stage consensus_double_spend
  before="$(qa_chain_snapshot "$D2")"; pool="$(qa_pool_size "$D2")"
  qa_bad_raw "$D2" "$CONFLICT_HEX"
  assert_eq "$(qa_chain_snapshot "$D2")" "$before" conflict_state
  assert_eq "$(qa_pool_size "$D2")" "$pool" conflict_pool
  rpc_error_is "$D2" get_tx_details "$(tx_params "$CONFLICT_TX")" -14
  pass 'independently signed conflicting spend rejected by daemon, not only wallet'
  stop_all
}

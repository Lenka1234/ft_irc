#!/usr/bin/env bash
set -u
set -o pipefail

HOST="${1:-127.0.0.1}"
PORT="${2:-6667}"
PASS="${3:-1234}"

KEEP_TMP="${KEEP_TMP:-0}"
VERBOSE="${VERBOSE:-0}"
TIMEOUT="${TIMEOUT:-8}"

TMPDIR="$(mktemp -d)"
CHAN="#stress_$((RANDOM%90000+10000))"
FIFO_A="$TMPDIR/a.in"; OUT_A="$TMPDIR/a.out"; FD_A=""
FIFO_B="$TMPDIR/b.in"; OUT_B="$TMPDIR/b.out"; FD_B=""
FIFO_D="$TMPDIR/d.in"; OUT_D="$TMPDIR/d.out"; FD_D=""
FIFO_E="$TMPDIR/e.in"; OUT_E="$TMPDIR/e.out"; FD_E=""

PID_A=""; PID_B=""; PID_D=""; PID_E=""

say() { printf '%s\n' "$*"; }
dbg() { if [ "$VERBOSE" = "1" ]; then printf '%s\n' "$*" >&2; fi; }

cleanup() {
  set +e
  if [ -n "${FD_A:-}" ]; then eval "exec ${FD_A}>&-"; fi
  if [ -n "${FD_B:-}" ]; then eval "exec ${FD_B}>&-"; fi
  if [ -n "${FD_D:-}" ]; then eval "exec ${FD_D}>&-"; fi
  if [ -n "${FD_E:-}" ]; then eval "exec ${FD_E}>&-"; fi

  if [ -n "${PID_A:-}" ]; then kill "$PID_A" 2>/dev/null; fi
  if [ -n "${PID_B:-}" ]; then kill "$PID_B" 2>/dev/null; fi
  if [ -n "${PID_D:-}" ]; then kill "$PID_D" 2>/dev/null; fi
  if [ -n "${PID_E:-}" ]; then kill "$PID_E" 2>/dev/null; fi

  if [ "$KEEP_TMP" = "1" ]; then
    say "[SCRIPT] keeping TMPDIR=$TMPDIR"
  else
    rm -rf "$TMPDIR" 2>/dev/null || true
  fi
}
trap cleanup EXIT

start_client() {
  # args: fifo out nick var_fd var_pid
  local fifo="$1" out="$2" nick="$3" __fdvar="$4" __pidvar="$5"
  mkfifo "$fifo"
  : > "$out"
  ( nc -C "$HOST" "$PORT" <"$fifo" >>"$out" 2>&1 ) &
  local pid="$!"
  # open writer after reader exists
  sleep 0.05
  local fd=""
  exec {fd}>"$fifo"
  eval "$__fdvar=$fd"
  eval "$__pidvar=$pid"

  # register
  printf 'PASS %s\r\n' "$PASS" >&$fd
  printf 'NICK %s\r\n' "$nick" >&$fd
  printf 'USER %s 0 * :%s\r\n' "$nick" "$nick" >&$fd
}

start_raw() {
  # args: fifo out var_fd var_pid
  local fifo="$1" out="$2" __fdvar="$3" __pidvar="$4"
  mkfifo "$fifo"
  : > "$out"
  ( nc -C "$HOST" "$PORT" <"$fifo" >>"$out" 2>&1 ) &
  local pid="$!"
  sleep 0.05
  local fd=""
  exec {fd}>"$fifo"
  eval "$__fdvar=$fd"
  eval "$__pidvar=$pid"
}

send_fd() {
  local fd="$1"; shift
  # one or more full IRC lines WITHOUT trailing \r\n; we'll add CRLF
  while [ "$#" -gt 0 ]; do
    printf '%s\r\n' "$1" >&$fd
    shift
  done
}

wait_for() {
  # args: file regex label [timeout]
  local file="$1" re="$2" label="$3" t="${4:-$TIMEOUT}"
  local end=$(( $(date +%s) + t ))
  while [ "$(date +%s)" -lt "$end" ]; do
    if grep -E -q "$re" "$file"; then
      say "[PASS] $label"
      return 0
    fi
    sleep 0.05
  done
  say "[FAIL] $label"
  say "       (pattern: $re)"
  say "---- tail $(basename "$file") ----"
  tail -n 25 "$file" 2>/dev/null || true
  say "-------------------------"
  return 1
}

count_lines() { grep -E "$2" "$1" 2>/dev/null | wc -l | tr -d ' '; }

fail=0
say "[SCRIPT] TMPDIR=$TMPDIR"
say "[SCRIPT] CHAN=$CHAN"

start_client "$FIFO_A" "$OUT_A" "a" FD_A PID_A
start_client "$FIFO_B" "$OUT_B" "b" FD_B PID_B

wait_for "$OUT_A" ":ircserv 001 a" "A registered" 5 || fail=$((fail+1))
wait_for "$OUT_B" ":ircserv 001 b" "B registered" 5 || fail=$((fail+1))

send_fd "$FD_A" "JOIN $CHAN"
send_fd "$FD_B" "JOIN $CHAN"

wait_for "$OUT_A" "JOIN $CHAN" "A joined $CHAN" 5 || fail=$((fail+1))
wait_for "$OUT_B" "JOIN $CHAN" "B joined $CHAN" 5 || fail=$((fail+1))

# 1) Rapid-fire
say "=== 1) Rapid-fire ==="
before="$(count_lines "$OUT_A" "PONG")"
i=1
while [ "$i" -le 200 ]; do
  printf 'PING :rf_%s\r\n' "$i" >&$FD_A
  i=$((i+1))
done

# wait for PONGs
end=$(( $(date +%s) + 4 ))
got=0
while [ "$(date +%s)" -lt "$end" ]; do
  now="$(count_lines "$OUT_A" "PONG")"
  got=$((now - before))
  if [ "$got" -ge 180 ]; then
    break
  fi
  sleep 0.05
done

if [ "$got" -ge 180 ]; then
  say "[PASS] Rapid-fire — Got $got PONGs (>=180)"
else
  say "[FAIL] Rapid-fire — Got $got PONGs (>=180)"
  fail=$((fail+1))
fi

# 2) Malformed lines
say "=== 2) Malformed lines ==="
c0="$(count_lines "$OUT_A" " 461 a ")"
send_fd "$FD_A" "MODE" "TOPIC" "INVITE" "KICK" "PRIVMSG"
sleep 0.3
c1="$(count_lines "$OUT_A" " 461 a ")"
if [ $((c1 - c0)) -ge 3 ]; then
  say "[PASS] Malformed args — Saw multiple 461s"
else
  say "[FAIL] Malformed args — Too few 461s"
  tail -n 40 "$OUT_A" || true
  fail=$((fail+1))
fi

# NOTICE should be silent on bad targets (no 401)
n0="$(count_lines "$OUT_A" " 401 a ")"
send_fd "$FD_A" "NOTICE noSuchNick :hello" "NOTICE #noSuchChan :hello"
sleep 0.2
n1="$(count_lines "$OUT_A" " 401 a ")"
if [ "$n1" -eq "$n0" ]; then
  say "[PASS] NOTICE silent on bad targets (no 401)"
else
  say "[FAIL] NOTICE produced 401 (should be silent)"
  fail=$((fail+1))
fi

# 3) Whitespace tolerance (broadcasts visible to B)
say "=== 3) Whitespace tolerance ==="
send_fd "$FD_A" "MODE   $CHAN    +i" "TOPIC    $CHAN    :space test"
wait_for "$OUT_B" "MODE $CHAN \+i" "B saw MODE broadcast" 4 || fail=$((fail+1))
wait_for "$OUT_B" "TOPIC $CHAN :space test" "B saw TOPIC broadcast" 4 || fail=$((fail+1))

# IMPORTANT: reset invite-only so later JOIN tests don't get stuck behind +i
send_fd "$FD_A" "MODE $CHAN -i"
wait_for "$OUT_B" "MODE $CHAN -i" "B saw MODE -i reset" 4 || true

# 4) Block send
say "=== 4) Block send ==="
start_raw "$FIFO_D" "$OUT_D" FD_D PID_D
# send a block in ONE write to fifo (PASS+NICK+USER+JOIN+PING)
{
  printf 'PASS %s\r\n' "$PASS"
  printf 'NICK d2\r\n'
  printf 'USER d2 0 * :d2\r\n'
  printf 'JOIN %s\r\n' "$CHAN"
  printf 'PING :block\r\n'
} >&$FD_D
wait_for "$OUT_D" ":ircserv 001 d2" "Block send registered" 5 || fail=$((fail+1))
wait_for "$OUT_D" "JOIN $CHAN" "Block send joined" 5 || fail=$((fail+1))
wait_for "$OUT_D" "PONG" "Block send got PONG" 5 || fail=$((fail+1))

# 5) Long line + recovery
say "=== 5) Long line + recovery ==="
start_client "$FIFO_E" "$OUT_E" "e" FD_E PID_E
wait_for "$OUT_E" ":ircserv 001 e" "E registered" 5 || fail=$((fail+1))
send_fd "$FD_E" "JOIN $CHAN"
wait_for "$OUT_E" "JOIN $CHAN" "E joined $CHAN" 5 || fail=$((fail+1))

# send 70k-ish line
{
  printf 'PRIVMSG %s :' "$CHAN"
  yes A | tr -d '\n' | head -c 70000
  printf '\r\n'
  printf 'PING :after_long\r\n'
} >&$FD_E

wait_for "$OUT_E" "PONG" "E got PONG after long input" 6 || fail=$((fail+1))

say "=== SUMMARY ==="
if [ "$fail" -eq 0 ]; then
  say "Passed: 5"
  say "Failed: 0"
  say "All server stress tests passed."
else
  say "Failed: $fail"
  say "Some server stress tests failed. TMPDIR=$TMPDIR"
fi

exit "$fail"

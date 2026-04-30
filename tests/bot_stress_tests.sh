#!/usr/bin/env bash
# tests/bot_stress_tests.sh
# Stress test for Trillian-Astra (exercises all commands under load).
#
# Usage:
# KEEP_TMP=1 TIMEOUT=6 BOT_BIN=./trillian_astra bash ./tests/bot_stress_tests.sh 127.0.0.1 6667 1234 '#t' Trillian-Astra

#!/usr/bin/env bash
set -u
set -o pipefail

HOST="${1:-127.0.0.1}"
PORT="${2:-6667}"
PASS="${3:-1234}"
CHAN="${4:-#t}"
BOT_NICK="${5:-Trillian-Astra}"

BOT_BIN="${BOT_BIN:-./trillian_astra}"
KEEP_TMP="${KEEP_TMP:-0}"
VERBOSE="${VERBOSE:-0}"
TIMEOUT="${TIMEOUT:-8}"

TMPDIR="$(mktemp -d)"
FIFO_A="$TMPDIR/a.in"; OUT_A="$TMPDIR/a.out"; FD_A=""; PID_A=""
BOT_LOG="$TMPDIR/bot.log"; BOT_PID=""

say() { printf '%s\n' "$*"; }

cleanup() {
  set +e
  if [ -n "${BOT_PID:-}" ]; then kill "$BOT_PID" 2>/dev/null; fi
  if [ -n "${FD_A:-}" ]; then eval "exec ${FD_A}>&-"; fi
  if [ -n "${PID_A:-}" ]; then kill "$PID_A" 2>/dev/null; fi
  if [ "$KEEP_TMP" = "1" ]; then
    say "[SCRIPT] keeping TMPDIR=$TMPDIR"
  else
    rm -rf "$TMPDIR" 2>/dev/null || true
  fi
}
trap cleanup EXIT

start_client() {
  local fifo="$1" out="$2" nick="$3" __fdvar="$4" __pidvar="$5"
  mkfifo "$fifo"
  : > "$out"
  ( nc -C "$HOST" "$PORT" <"$fifo" >>"$out" 2>&1 ) &
  local pid="$!"
  sleep 0.05
  local fd=""
  exec {fd}>"$fifo"
  eval "$__fdvar=$fd"
  eval "$__pidvar=$pid"

  printf 'PASS %s\r\n' "$PASS" >&$fd
  printf 'NICK %s\r\n' "$nick" >&$fd
  printf 'USER %s 0 * :%s\r\n' "$nick" "$nick" >&$fd
}

send_fd() {
  local fd="$1"; shift
  while [ "$#" -gt 0 ]; do
    printf '%s\r\n' "$1" >&$fd
    shift
  done
}

wait_for() {
  local file="$1" re="$2" label="$3" t="${4:-10}"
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
  tail -n 40 "$file" 2>/dev/null || true
  return 1
}

count_lines() { grep -E "$2" "$1" 2>/dev/null | wc -l | tr -d ' '; }

fail=0
say "[SCRIPT] TMPDIR=$TMPDIR"
say "[SCRIPT] CHAN=$CHAN BOT=$BOT_NICK TIMEOUT=${TIMEOUT}s"

say "[TEST] Start A + channel"
start_client "$FIFO_A" "$OUT_A" "a" FD_A PID_A
wait_for "$OUT_A" ":ircserv 001 a" "A registered" 6 || fail=$((fail+1))
send_fd "$FD_A" "JOIN $CHAN"
wait_for "$OUT_A" "JOIN $CHAN" "A joined $CHAN" 6 || fail=$((fail+1))

say "[TEST] Start bot"
( "$BOT_BIN" "$HOST" "$PORT" "$PASS" "$BOT_NICK" >"$BOT_LOG" 2>&1 ) &
BOT_PID="$!"
wait_for "$OUT_A" ":${BOT_NICK}![^ ]+ JOIN $CHAN" "Bot joined $CHAN" 10 || fail=$((fail+1))

# make bot op (so op-only commands don't spam errors during stress)
send_fd "$FD_A" "MODE $CHAN +o $BOT_NICK"
sleep 0.3
send_fd "$FD_A" "PRIVMSG $CHAN :!names $CHAN"
wait_for "$OUT_A" ":${BOT_NICK}![^ ]+ PRIVMSG $CHAN :.*names in $CHAN" "Bot ready (names cached)" 8 || fail=$((fail+1))

say "[TEST] Command blizzard"
before="$(count_lines "$OUT_A" ":${BOT_NICK}![^ ]+ PRIVMSG $CHAN :")"

end=$(( $(date +%s) + TIMEOUT ))
i=0
while [ "$(date +%s)" -lt "$end" ]; do
  # mix commands; keep them short and mostly non-op to avoid server state churn
  send_fd "$FD_A" \
    "PRIVMSG $CHAN :!ping" \
    "PRIVMSG $CHAN :!roll" \
    "PRIVMSG $CHAN :!8ball test" \
    "PRIVMSG $CHAN :!motivation" \
    "PRIVMSG $CHAN :!fortune" \
    "PRIVMSG $CHAN :!stats" \
    "PRIVMSG $CHAN :!time"
  i=$((i+1))
  sleep 0.05
done

sleep 0.6
after="$(count_lines "$OUT_A" ":${BOT_NICK}![^ ]+ PRIVMSG $CHAN :")"
delta=$((after - before))

# Expect at least 40 replies; adjust with TIMEOUT if you like
need=40
if [ "$TIMEOUT" -ge 12 ]; then need=60; fi

if [ "$delta" -ge "$need" ]; then
  say "[PASS] Bot kept replying under load (replies +$delta)"
else
  say "[FAIL] Too few bot replies under load (replies +$delta, need >=$need)"
  fail=$((fail+1))
fi

if kill -0 "$BOT_PID" 2>/dev/null; then
  say "[PASS] Bot process still alive"
else
  say "[FAIL] Bot process died"
  fail=$((fail+1))
fi

if grep -E -qi "(send failed|recv failed|errno)" "$BOT_LOG" 2>/dev/null; then
  say "[FAIL] bot.log contains send/recv/errno failures"
  tail -n 60 "$BOT_LOG" || true
  fail=$((fail+1))
else
  say "[PASS] bot.log clean of send/recv/errno"
fi

say "=== SUMMARY ==="
if [ "$fail" -eq 0 ]; then
  say "Bot stress test passed. Trillian-Astra survived."
else
  say "Bot stress test failed. TMPDIR=$TMPDIR"
fi

exit "$fail"

#!/usr/bin/env bash
# tests/bot_stress_tests.sh
# Usage:
#   BOT_BIN=./trillian_astra bash ./tests/bot_stress_tests.sh 127.0.0.1 6667 mypassword '#t' Trillian-Astra
#
# Goal:
# - Shake the bot with lots of commands and make sure it stays connected,
#   keeps replying (with rate-limits allowed), and doesn't wedge the server.

set -u
set -o pipefail

HOST="${1:-127.0.0.1}"
PORT="${2:-6667}"
PASS="${3:-mypassword}"
CHAN="${4:-#t}"
BOT_NICK="${5:-Trillian-Astra}"
BOT_BIN="${BOT_BIN:-./trillian_astra}"

TMPDIR="$(mktemp -d)"
FIFO_A="$TMPDIR/a.in"
OUT_A="$TMPDIR/a.out"
BOT_LOG="$TMPDIR/bot.log"

echo "[SCRIPT] TMPDIR=$TMPDIR"

cleanup() {
  [[ -n "${BOT_PID:-}" ]] && kill "$BOT_PID" 2>/dev/null || true
  [[ -n "${PID_A:-}" ]] && kill "$PID_A" 2>/dev/null || true
  exec 3>&- 2>/dev/null || true
  if [[ "${KEEP_TMP:-0}" == "1" ]]; then
    echo "[SCRIPT] keeping logs in $TMPDIR"
  else
    rm -rf "$TMPDIR"
  fi
}
trap cleanup EXIT

mkfifo "$FIFO_A"
: > "$OUT_A"; : > "$BOT_LOG"
exec 3<>"$FIFO_A"

sendA(){ printf "%b" "$1" >&3; }

nc -C "$HOST" "$PORT" <"$FIFO_A" >>"$OUT_A" 2>&1 & PID_A=$!
sleep 0.5

echo "[TEST] Register A and create ${CHAN}"
sendA "PASS ${PASS}\nNICK a\nUSER a 0 * :A\nJOIN ${CHAN}\n"
sleep 0.8

echo "[TEST] Start bot"
"${BOT_BIN}" "$HOST" "$PORT" "$PASS" "$BOT_NICK" >"$BOT_LOG" 2>&1 & BOT_PID=$!
sleep 1.0

echo "[TEST] Give bot op + refresh op cache"
sendA "MODE ${CHAN} +o ${BOT_NICK}\n"
sleep 0.4
sendA "PRIVMSG ${CHAN} :!names ${CHAN}\n"
sleep 1.0

BOT_PRIVMSG_RE=":${BOT_NICK}![^ ]+ PRIVMSG ${CHAN} :"

count_replies() {
  grep -aE "${BOT_PRIVMSG_RE}" "$OUT_A" | wc -l | tr -d ' '
}

alive_server() {
  # quick check: ask server PING and see PONG from server? (server answers PING with PONG)
  local before
  before="$(wc -l < "$OUT_A" | tr -d ' ')"
  sendA "PING :stress\n"
  local start
  start="$(date +%s)"
  while true; do
    if tail -n "+$((before+1))" "$OUT_A" | grep -aEq "^PONG :stress|^:ircserv .* PONG"; then
      return 0
    fi
    local now
    now="$(date +%s)"
    if (( now - start >= 3 )); then
      return 1
    fi
    sleep 0.10
  done
}

echo "[TEST] Burst commands (rate limit allowed)"
before="$(count_replies)"

# 1) fast burst (should not crash)
i=0
while (( i < 120 )); do
  sendA "PRIVMSG ${CHAN} :!ping\n"
  sendA "PRIVMSG ${CHAN} :!roll\n"
  sendA "PRIVMSG ${CHAN} :!8ball stress?\n"
  # every 10 cycles, toggle harmless stuff
  if (( (i % 10) == 0 )); then
    sendA "PRIVMSG ${CHAN} :!stats\n"
  fi
  i=$((i+1))
done

sleep 2.5
after="$(count_replies)"
delta=$((after-before))

if (( delta >= 20 )); then
  echo "[PASS] Bot replied during burst (replies +$delta)"
else
  echo "[FAIL] Too few bot replies during burst (replies +$delta). Bot may be wedged."
  exit 1
fi

echo "[TEST] Quiet mode + allowlist (op-only can still talk)"
sendA "PRIVMSG ${CHAN} :!quiet on\n"
sleep 0.4
sendA "PRIVMSG ${CHAN} :!help ping\n"
sleep 0.8
if grep -aEq "${BOT_PRIVMSG_RE}.*!ping" "$OUT_A"; then
  echo "[PASS] Bot still responds to op during quiet"
else
  echo "[FAIL] Bot didn't respond to op during quiet"
  exit 1
fi
sendA "PRIVMSG ${CHAN} :!quiet off\n"
sleep 0.4

echo "[TEST] Long-ish message handling (bot shouldn't crash)"
sendA "PRIVMSG ${CHAN} :!8ball $(printf 'x%.0s' {1..800})\n"
sleep 0.8

if alive_server; then
  echo "[PASS] Server still alive after stress"
else
  echo "[FAIL] Server PONG check failed after stress"
  exit 1
fi

echo "=== SUMMARY ==="
echo "Bot stress test passed. Trillian-Astra survived the cosmic sandstorm."

#!/usr/bin/env bash
# tests/bot_tests.sh
# Reliable functional test for Trillian-Astra (covers every command).
#
# Usage:
#   BOT_BIN=./trillian_astra bash ./tests/bot_tests.sh 127.0.0.1 6667 mypassword '#t' Trillian-Astra
#
# Tips:
#   KEEP_TMP=1   keep logs
#   TIMEOUT=6    longer waits on slow machines

set -u
set -o pipefail

HOST="${1:-127.0.0.1}"
PORT="${2:-6667}"
PASS="${3:-mypassword}"
CHAN="${4:-#t}"
BOT_NICK="${5:-Trillian-Astra}"
BOT_BIN="${BOT_BIN:-./trillian_astra}"

TIMEOUT="${TIMEOUT:-5}"

TMPDIR="$(mktemp -d)"
FIFO_A="$TMPDIR/a.in"; FIFO_B="$TMPDIR/b.in"; FIFO_C="$TMPDIR/c.in"
OUT_A="$TMPDIR/a.out"; OUT_B="$TMPDIR/b.out"; OUT_C="$TMPDIR/c.out"
BOT_LOG="$TMPDIR/bot.log"

echo "[SCRIPT] TMPDIR=$TMPDIR"

cleanup() {
  [[ -n "${BOT_PID:-}" ]] && kill "$BOT_PID" 2>/dev/null || true
  [[ -n "${PID_A:-}" ]] && kill "$PID_A" 2>/dev/null || true
  [[ -n "${PID_B:-}" ]] && kill "$PID_B" 2>/dev/null || true
  [[ -n "${PID_C:-}" ]] && kill "$PID_C" 2>/dev/null || true
  exec 3>&- 2>/dev/null || true
  exec 4>&- 2>/dev/null || true
  exec 5>&- 2>/dev/null || true
  if [[ "${KEEP_TMP:-0}" == "1" ]]; then
    echo "[SCRIPT] keeping logs in $TMPDIR"
  else
    rm -rf "$TMPDIR"
  fi
}
trap cleanup EXIT

mkfifo "$FIFO_A" "$FIFO_B" "$FIFO_C"
: > "$OUT_A"; : > "$OUT_B"; : > "$OUT_C"; : > "$BOT_LOG"

# Open FIFOs read+write to avoid blocking and prevent EOF from closing nc stdin.
exec 3<>"$FIFO_A"
exec 4<>"$FIFO_B"
exec 5<>"$FIFO_C"

sendA(){ printf "%b" "$1" >&3; }
sendB(){ printf "%b" "$1" >&4; }
sendC(){ printf "%b" "$1" >&5; }

nc -C "$HOST" "$PORT" <"$FIFO_A" >>"$OUT_A" 2>&1 & PID_A=$!
nc -C "$HOST" "$PORT" <"$FIFO_B" >>"$OUT_B" 2>&1 & PID_B=$!
nc -C "$HOST" "$PORT" <"$FIFO_C" >>"$OUT_C" 2>&1 & PID_C=$!

mark() { wc -l < "$1" | tr -d ' '; }

expect_since() {
  local file="$1" since="$2" pat="$3" label="$4" timeout="${5:-$TIMEOUT}"
  local start now
  start="$(date +%s)"
  while true; do
    if tail -n "+$((since+1))" "$file" | grep -aEq "$pat"; then
      echo "[PASS] $label"
      return 0
    fi
    now="$(date +%s)"
    if (( now - start >= timeout )); then
      echo "[FAIL] $label"
      echo "       (pattern: $pat)"
      return 1
    fi
    sleep 0.10
  done
}

expect_absent_since() {
  local file="$1" since="$2" pat="$3" label="$4" timeout="${5:-2}"
  local start now
  start="$(date +%s)"
  while true; do
    if tail -n "+$((since+1))" "$file" | grep -aEq "$pat"; then
      echo "[FAIL] $label"
      echo "       (unexpected pattern: $pat)"
      return 1
    fi
    now="$(date +%s)"
    if (( now - start >= timeout )); then
      echo "[PASS] $label"
      return 0
    fi
    sleep 0.10
  done
}

failures=0
check(){ "$@" || failures=$((failures+1)); }

BOT_PRIVMSG_RE=":${BOT_NICK}![^ ]+ PRIVMSG ${CHAN} :"

sleep 0.4

echo "[TEST] Register A (op) and create ${CHAN}"
m="$(mark "$OUT_A")"
sendA "PASS ${PASS}\nNICK a\nUSER a 0 * :A\nJOIN ${CHAN}\n"
check expect_since "$OUT_A" "$m" ":ircserv 001 a" "A registered"
check expect_since "$OUT_A" "$m" "JOIN ${CHAN}" "A joined ${CHAN}"

echo "[TEST] Start bot: ${BOT_BIN}"
m="$(mark "$OUT_A")"
"${BOT_BIN}" "$HOST" "$PORT" "$PASS" "$BOT_NICK" >"$BOT_LOG" 2>&1 & BOT_PID=$!
check expect_since "$OUT_A" "$m" ":${BOT_NICK}![^ ]+ JOIN ${CHAN}" "Bot joined ${CHAN}" 8

echo "[TEST] Give bot operator: MODE ${CHAN} +o ${BOT_NICK}"
m="$(mark "$OUT_A")"
sendA "MODE ${CHAN} +o ${BOT_NICK}\n"
# Optional broadcast (don’t count as failure)
expect_since "$OUT_A" "$m" "MODE ${CHAN} \\+o ${BOT_NICK}" "Saw MODE +o broadcast (optional)" 2 || true

echo "[TEST] Refresh bot op cache via !names"
m="$(mark "$OUT_A")"
sendA "PRIVMSG ${CHAN} :!names ${CHAN}\n"
check expect_since "$OUT_A" "$m" "${BOT_PRIVMSG_RE}.*requesting NAMES" "!names acknowledged"
check expect_since "$OUT_A" "$m" "${BOT_PRIVMSG_RE}.*names in ${CHAN}:" "!names results printed"

echo "[TEST] !help / !help <cmd>"
m="$(mark "$OUT_A")"
sendA "PRIVMSG ${CHAN} :!help\n"
check expect_since "$OUT_A" "$m" "${BOT_PRIVMSG_RE}.*Commands:" "!help shows command list"
m="$(mark "$OUT_A")"
wait 1.1s
sendA "PRIVMSG ${CHAN} :!help roll\n"
check expect_since "$OUT_A" "$m" "${BOT_PRIVMSG_RE}.*!roll" "!help roll shows roll help"

echo "[TEST] !theme"
m="$(mark "$OUT_A")"
sendA "PRIVMSG ${CHAN} :!theme\n"
check expect_since "$OUT_A" "$m" "${BOT_PRIVMSG_RE}.*themes:.*neon.*cozy.*42.*girly" "!theme shows themes"
m="$(mark "$OUT_A")"
sendA "PRIVMSG ${CHAN} :!theme girly\n"
check expect_since "$OUT_A" "$m" "${BOT_PRIVMSG_RE}.*theme set to girly" "!theme girly sets theme"

echo "[TEST] !colors"
m="$(mark "$OUT_A")"
sendA "PRIVMSG ${CHAN} :!colors off\n"
check expect_since "$OUT_A" "$m" "${BOT_PRIVMSG_RE}.*colors.*OFF" "!colors off acknowledged"
m="$(mark "$OUT_A")"
sendA "PRIVMSG ${CHAN} :!colors on\n"
check expect_since "$OUT_A" "$m" "${BOT_PRIVMSG_RE}.*colors.*ON" "!colors on acknowledged"

echo "[TEST] !about / !uptime / !time / !stats / !rules"
m="$(mark "$OUT_A")"
sendA "PRIVMSG ${CHAN} :!about\n"
check expect_since "$OUT_A" "$m" "${BOT_PRIVMSG_RE}.*Trillian-Astra" "!about replied"
m="$(mark "$OUT_A")"
sendA "PRIVMSG ${CHAN} :!uptime\n"
check expect_since "$OUT_A" "$m" "${BOT_PRIVMSG_RE}.*uptime:" "!uptime replied"
m="$(mark "$OUT_A")"
sendA "PRIVMSG ${CHAN} :!time\n"
check expect_since "$OUT_A" "$m" "${BOT_PRIVMSG_RE}.*time:" "!time replied"
m="$(mark "$OUT_A")"
sendA "PRIVMSG ${CHAN} :!stats\n"
check expect_since "$OUT_A" "$m" "${BOT_PRIVMSG_RE}.*stats:" "!stats replied"
m="$(mark "$OUT_A")"
sendA "PRIVMSG ${CHAN} :!rules\n"
check expect_since "$OUT_A" "$m" "${BOT_PRIVMSG_RE}.*Rules:" "!rules replied"

echo "[TEST] !motivation / !fortune"
m="$(mark "$OUT_A")"
sendA "PRIVMSG ${CHAN} :!motivation\n"
check expect_since "$OUT_A" "$m" "${BOT_PRIVMSG_RE}" "!motivation produced a reply"
m="$(mark "$OUT_A")"
sendA "PRIVMSG ${CHAN} :!fortune\n"
check expect_since "$OUT_A" "$m" "${BOT_PRIVMSG_RE}.*Recommendation" "!fortune includes Recommendation"

echo "[TEST] !ping / !roll / !8ball"
m="$(mark "$OUT_A")"
sendA "PRIVMSG ${CHAN} :!ping\n"
check expect_since "$OUT_A" "$m" "${BOT_PRIVMSG_RE}.*pong" "!ping -> pong"
m="$(mark "$OUT_A")"
sendA "PRIVMSG ${CHAN} :!roll\n"
check expect_since "$OUT_A" "$m" "${BOT_PRIVMSG_RE}.*rolled [0-9]+/100" "!roll -> rolled N/100"
m="$(mark "$OUT_A")"
sendA "PRIVMSG ${CHAN} :!8ball will i pass?\n"
check expect_since "$OUT_A" "$m" "${BOT_PRIVMSG_RE}.*🎱" "!8ball replied"

echo "[TEST] !selftest (expects 2 lines: status + RTT follow-up)"
m="$(mark "$OUT_A")"
sendA "PRIVMSG ${CHAN} :!selftest\n"
check expect_since "$OUT_A" "$m" "${BOT_PRIVMSG_RE}.*selftest:" "!selftest status"
check expect_since "$OUT_A" "$m" "${BOT_PRIVMSG_RE}.*RTT" "!selftest RTT follow-up" 8

echo "[TEST] !welcome on/off + join-trigger"
m="$(mark "$OUT_A")"
sendA "PRIVMSG ${CHAN} :!welcome on\n"
check expect_since "$OUT_A" "$m" "${BOT_PRIVMSG_RE}.*welcome messages: ON" "!welcome on"

# Register B and join -> should get welcome
echo "[TEST] Register B and join (welcome should trigger)"
mB="$(mark "$OUT_B")"; mA="$(mark "$OUT_A")"
sendB "PASS ${PASS}\nNICK b\nUSER b 0 * :B\nJOIN ${CHAN}\n"
check expect_since "$OUT_B" "$mB" ":ircserv 001 b" "B registered"
check expect_since "$OUT_B" "$mB" "JOIN ${CHAN}" "B joined ${CHAN}"
check expect_since "$OUT_A" "$mA" "${BOT_PRIVMSG_RE}.*welcome to ${CHAN}" "welcome message on join (B)" 6

m="$(mark "$OUT_A")"
sendA "PRIVMSG ${CHAN} :!welcome off\n"
check expect_since "$OUT_A" "$m" "${BOT_PRIVMSG_RE}.*welcome messages: OFF" "!welcome off"

# Register C and join -> should NOT get welcome
echo "[TEST] Register C and join (welcome should NOT trigger)"
mC="$(mark "$OUT_C")"; mA="$(mark "$OUT_A")"
sendC "PASS ${PASS}\nNICK c\nUSER c 0 * :C\nJOIN ${CHAN}\n"
check expect_since "$OUT_C" "$mC" ":ircserv 001 c" "C registered"
check expect_since "$OUT_C" "$mC" "JOIN ${CHAN}" "C joined ${CHAN}"
check expect_absent_since "$OUT_A" "$mA" "${BOT_PRIVMSG_RE}.*welcome to ${CHAN}" "welcome OFF suppresses welcome" 3

echo "[TEST] !quiet on/off (ops-only)"
m="$(mark "$OUT_A")"
sendA "PRIVMSG ${CHAN} :!quiet on\n"
check expect_since "$OUT_A" "$m" "${BOT_PRIVMSG_RE}.*quiet mode: ON" "!quiet on"

# non-op B tries a command -> should be ignored in channel (no pong)
m="$(mark "$OUT_A")"
sendB "PRIVMSG ${CHAN} :!ping\n"
check expect_absent_since "$OUT_A" "$m" "${BOT_PRIVMSG_RE}.*pong" "quiet ON ignores non-op commands" 2

m="$(mark "$OUT_A")"
sendA "PRIVMSG ${CHAN} :!quiet off\n"
check expect_since "$OUT_A" "$m" "${BOT_PRIVMSG_RE}.*quiet mode: OFF" "!quiet off"

echo "[TEST] !invite / !kick / !op (ops-only; requester A must be op, bot must be op)"
# Ensure invite-only mode so invite matters
sendA "MODE ${CHAN} +i\n"
sleep 0.3

# Make B leave, then attempt rejoin -> should be blocked
mA="$(mark "$OUT_A")"
sendB "PART ${CHAN} :leaving\n"
check expect_since "$OUT_A" "$mA" ":b!b@localhost PART ${CHAN}" "B parted"
mB="$(mark "$OUT_B")"
sendB "JOIN ${CHAN}\n"
check expect_since "$OUT_B" "$mB" ":ircserv 473 b ${CHAN}" "B blocked by +i (473)"

# Ask bot to invite B (as op A)
mA="$(mark "$OUT_A")"; mB="$(mark "$OUT_B")"
sendA "PRIVMSG ${CHAN} :!invite b ${CHAN}\n"
check expect_since "$OUT_A" "$mA" "${BOT_PRIVMSG_RE}.*inviting b to ${CHAN}" "bot acknowledged invite"
check expect_since "$OUT_B" "$mB" "INVITE b ${CHAN}" "B received INVITE" 6
sendB "JOIN ${CHAN}\n"
check expect_since "$OUT_B" "$mB" "JOIN ${CHAN}" "B joined after invite" 6

# Ask bot to op B (if implemented)
mA="$(mark "$OUT_A")"
sendA "PRIVMSG ${CHAN} :!op b ${CHAN}\n"
# Optional: allow either “giving operator” message or MODE broadcast
expect_since "$OUT_A" "$mA" "${BOT_PRIVMSG_RE}.*(giving operator|MODE .*\\+o b)" "!op acknowledged (optional)" 3 || true

# Ask bot to kick B
mA="$(mark "$OUT_A")"; mB="$(mark "$OUT_B")"
sendA "PRIVMSG ${CHAN} :!kick b ${CHAN} testing kick\n"
check expect_since "$OUT_A" "$mA" "${BOT_PRIVMSG_RE}.*kicking b" "bot acknowledged kick"
check expect_since "$OUT_B" "$mB" "KICK ${CHAN} b" "B received KICK" 6

echo "[TEST] Unknown command"
m="$(mark "$OUT_A")"
sendA "PRIVMSG ${CHAN} :!nope\n"
check expect_since "$OUT_A" "$m" "${BOT_PRIVMSG_RE}.*unknown command" "unknown command handled"

echo "=== SUMMARY ==="
echo "Failed: $failures"
if (( failures == 0 )); then
  echo "All bot tests passed. Trillian-Astra survived."
  exit 0
else
  echo "Some bot tests failed. Logs are in: $TMPDIR"
  echo "Tip: KEEP_TMP=1 rerun to keep them around."
  exit 1
fi

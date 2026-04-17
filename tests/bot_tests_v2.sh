#!/usr/bin/env bash
# tests/bot_tests.sh
# Usage:
#   BOT_BIN=./trillian_astra bash ./tests/bot_tests.sh 127.0.0.1 6667 mypassword '#t' Trillian-Astra


set -u
set -o pipefail

HOST="${1:-127.0.0.1}"
PORT="${2:-6667}"
PASS="${3:-mypassword}"
CHAN="${4:-#t}"
BOT_NICK="${5:-Trillian-Astra}"
BOT_BIN="${BOT_BIN:-./trillian_astra}"

SLEEP_SHORT="${SLEEP_SHORT:-0.35}"
SLEEP_MED="${SLEEP_MED:-0.60}"
TIMEOUT="${TIMEOUT:-4}"

TMPDIR="$(mktemp -d)"
FIFO_A="$TMPDIR/a.in"
FIFO_B="$TMPDIR/b.in"
FIFO_C="$TMPDIR/c.in"
OUT_A="$TMPDIR/a.out"
OUT_B="$TMPDIR/b.out"
OUT_C="$TMPDIR/c.out"
BOT_LOG="$TMPDIR/bot.log"

echo "[SCRIPT] TMPDIR=$TMPDIR"

cleanup() {
  # stop bot + nc
  [[ -n "${BOT_PID:-}" ]] && kill "$BOT_PID" 2>/dev/null || true
  [[ -n "${PID_A:-}" ]] && kill "$PID_A" 2>/dev/null || true
  [[ -n "${PID_B:-}" ]] && kill "$PID_B" 2>/dev/null || true
  [[ -n "${PID_C:-}" ]] && kill "$PID_C" 2>/dev/null || true

  # close fifo fds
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

# ---- helpers ----
mkfifo "$FIFO_A" "$FIFO_B" "$FIFO_C"
: > "$OUT_A"; : > "$OUT_B"; : > "$OUT_C"; : > "$BOT_LOG"

# Open FIFOs read+write to prevent blocking and prevent EOF from closing nc stdin.
exec 3<>"$FIFO_A"
exec 4<>"$FIFO_B"
exec 5<>"$FIFO_C"

sendA(){ printf "%b" "$1" >&3; }
sendB(){ printf "%b" "$1" >&4; }
sendC(){ printf "%b" "$1" >&5; }

# Start 3 persistent nc clients
nc -C "$HOST" "$PORT" <"$FIFO_A" >>"$OUT_A" 2>&1 & PID_A=$!
nc -C "$HOST" "$PORT" <"$FIFO_B" >>"$OUT_B" 2>&1 & PID_B=$!
nc -C "$HOST" "$PORT" <"$FIFO_C" >>"$OUT_C" 2>&1 & PID_C=$!

# Grep only *new* lines since last check (avoids matching earlier command list etc.)
expect_new() {
  local file="$1"
  local pat="$2"
  local label="$3"
  local timeout="${4:-$TIMEOUT}"

  local before
  before="$(wc -l < "$file" | tr -d ' ')"
  local start
  start="$(date +%s)"

  while true; do
    # tail from the next line after 'before'
    if tail -n "+$((before+1))" "$file" | grep -aEq "$pat"; then
      echo "[PASS] $label"
      return 0
    fi

    local now
    now="$(date +%s)"
    if (( now - start >= timeout )); then
      echo "[FAIL] $label"
      echo "       (pattern: $pat)"
      return 1
    fi
    sleep 0.10
  done
}

# Expect that a pattern does NOT appear in new lines for a time window
expect_absent_new() {
  local file="$1"
  local pat="$2"
  local label="$3"
  local timeout="${4:-2}"

  local before
  before="$(wc -l < "$file" | tr -d ' ')"
  local start
  start="$(date +%s)"

  while true; do
    if tail -n "+$((before+1))" "$file" | grep -aEq "$pat"; then
      echo "[FAIL] $label"
      echo "       (unexpected pattern: $pat)"
      return 1
    fi
    local now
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

sleep "$SLEEP_MED"

echo "[TEST] Register A (op) and create ${CHAN}"
sendA "PASS ${PASS}\nNICK a\nUSER a 0 * :A\nJOIN ${CHAN}\n"
check expect_new "$OUT_A" ":ircserv 001 a" "A registered"
check expect_new "$OUT_A" "JOIN ${CHAN}" "A joined ${CHAN}"

echo "[TEST] Start bot: ${BOT_BIN}"
"${BOT_BIN}" "$HOST" "$PORT" "$PASS" "$BOT_NICK" >"$BOT_LOG" 2>&1 & BOT_PID=$!
sleep "$SLEEP_MED"
check expect_new "$OUT_A" ":${BOT_NICK}![^ ]+ JOIN ${CHAN}" "Bot joined ${CHAN}"

echo "[TEST] Give bot operator: MODE ${CHAN} +o ${BOT_NICK}"
sendA "MODE ${CHAN} +o ${BOT_NICK}\n"
# (optional broadcast; don't fail hard if your server doesn't echo MODE to sender)
expect_new "$OUT_A" "MODE ${CHAN} \\+o ${BOT_NICK}" "Saw MODE +o broadcast (optional)" 2 || true

echo "[TEST] Refresh bot op cache via !names"
sendA "PRIVMSG ${CHAN} :!names ${CHAN}\n"
check expect_new "$OUT_A" "${BOT_PRIVMSG_RE}.*requesting NAMES" "!names acknowledged"
check expect_new "$OUT_A" "${BOT_PRIVMSG_RE}.*names in ${CHAN}:" "!names results printed"

echo "[TEST] !help / !help <cmd>"
sendA "PRIVMSG ${CHAN} :!help\n"
check expect_new "$OUT_A" "${BOT_PRIVMSG_RE}.*Commands:" "!help shows command list"
sendA "PRIVMSG ${CHAN} :!help roll\n"
check expect_new "$OUT_A" "${BOT_PRIVMSG_RE}.*!roll" "!help roll shows roll help"

echo "[TEST] !theme"
sendA "PRIVMSG ${CHAN} :!theme\n"
check expect_new "$OUT_A" "${BOT_PRIVMSG_RE}.*themes: neon, cozy, 42, girly" "!theme shows themes"
sendA "PRIVMSG ${CHAN} :!theme girly\n"
check expect_new "$OUT_A" "${BOT_PRIVMSG_RE}.*theme set to girly" "!theme girly sets theme"

echo "[TEST] !colors"
sendA "PRIVMSG ${CHAN} :!colors off\n"
check expect_new "$OUT_A" "${BOT_PRIVMSG_RE}.*colors OFF" "!colors off acknowledged"
sendA "PRIVMSG ${CHAN} :!colors on\n"
check expect_new "$OUT_A" "${BOT_PRIVMSG_RE}.*colors ON" "!colors on acknowledged"

echo "[TEST] !about / !uptime / !time / !stats / !rules"
sendA "PRIVMSG ${CHAN} :!about\n"
check expect_new "$OUT_A" "${BOT_PRIVMSG_RE}.*themed IRC bot" "!about replied"
sendA "PRIVMSG ${CHAN} :!uptime\n"
check expect_new "$OUT_A" "${BOT_PRIVMSG_RE}.*uptime:" "!uptime replied"
sendA "PRIVMSG ${CHAN} :!time\n"
check expect_new "$OUT_A" "${BOT_PRIVMSG_RE}.*time:" "!time replied"
sendA "PRIVMSG ${CHAN} :!stats\n"
check expect_new "$OUT_A" "${BOT_PRIVMSG_RE}.*stats:" "!stats replied"
sendA "PRIVMSG ${CHAN} :!rules\n"
check expect_new "$OUT_A" "${BOT_PRIVMSG_RE}.*Rules:" "!rules replied"

echo "[TEST] !motivation / !fortune"
sendA "PRIVMSG ${CHAN} :!motivation\n"
check expect_new "$OUT_A" "${BOT_PRIVMSG_RE}" "!motivation produced a reply"
sendA "PRIVMSG ${CHAN} :!fortune\n"
check expect_new "$OUT_A" "${BOT_PRIVMSG_RE}.*Recommendation:" "!fortune includes Recommendation"

echo "[TEST] !ping / !roll / !8ball"
sendA "PRIVMSG ${CHAN} :!ping\n"
check expect_new "$OUT_A" "${BOT_PRIVMSG_RE}.*pong" "!ping -> pong"
sendA "PRIVMSG ${CHAN} :!roll\n"
check expect_new "$OUT_A" "${BOT_PRIVMSG_RE}.*rolled [0-9]+/100" "!roll -> rolled N/100"
sendA "PRIVMSG ${CHAN} :!8ball will i pass?\n"
check expect_new "$OUT_A" "${BOT_PRIVMSG_RE}.*(Signs point|Absolutely|Yes|Nope|Ask again|Cannot predict|Very doubtful|42 says)" "!8ball replied"

echo "[TEST] !selftest (expects 2 lines: status + RTT)"
sendA "PRIVMSG ${CHAN} :!selftest\n"
check expect_new "$OUT_A" "${BOT_PRIVMSG_RE}.*selftest: connected=" "!selftest status"
check expect_new "$OUT_A" "${BOT_PRIVMSG_RE}.*RTT" "!selftest RTT follow-up" 6

echo "[TEST] !welcome on/off + join-trigger"
sendA "PRIVMSG ${CHAN} :!welcome on\n"
check expect_new "$OUT_A" "${BOT_PRIVMSG_RE}.*welcome messages: ON" "!welcome on"

# Register B and join -> should get welcome
sendB "PASS ${PASS}\nNICK b\nUSER b 0 * :B\nJOIN ${CHAN}\n"
check expect_new "$OUT_B" ":ircserv 001 b" "B registered"
check expect_new "$OUT_B" "JOIN ${CHAN}" "B joined ${CHAN}"
check expect_new "$OUT_A" "${BOT_PRIVMSG_RE}.*welcome to ${CHAN}" "welcome message on join (B)"

sendA "PRIVMSG ${CHAN} :!welcome off\n"
check expect_new "$OUT_A" "${BOT_PRIVMSG_RE}.*welcome messages: OFF" "!welcome off"

# Register C and join -> should NOT get welcome
sendC "PASS ${PASS}\nNICK c\nUSER c 0 * :C\nJOIN ${CHAN}\n"
check expect_new "$OUT_C" ":ircserv 001 c" "C registered"
check expect_new "$OUT_C" "JOIN ${CHAN}" "C joined ${CHAN}"
check expect_absent_new "$OUT_A" "${BOT_PRIVMSG_RE}.*welcome to ${CHAN}" "welcome OFF suppresses welcome" 3

echo "[TEST] !quiet on/off (ops-only)"
# quiet on (A is op)
sendA "PRIVMSG ${CHAN} :!quiet on\n"
check expect_new "$OUT_A" "${BOT_PRIVMSG_RE}.*quiet mode: ON" "!quiet on"

# non-op B tries a command -> should be ignored in channel (no pong)
sendB "PRIVMSG ${CHAN} :!ping\n"
check expect_absent_new "$OUT_A" "${BOT_PRIVMSG_RE}.*pong" "quiet ON ignores non-op commands" 2

sendA "PRIVMSG ${CHAN} :!quiet off\n"
check expect_new "$OUT_A" "${BOT_PRIVMSG_RE}.*quiet mode: OFF" "!quiet off"

echo "[TEST] !invite / !kick (ops-only; bot must be op and op cache known)"
# Ensure invite-only mode so invite matters
sendA "MODE ${CHAN} +i\n"
expect_new "$OUT_A" "MODE ${CHAN} \\+i" "MODE +i broadcast (optional)" 2 || true

# Make B leave, then attempt rejoin -> should be blocked
sendB "PART ${CHAN} :leaving\n"
check expect_new "$OUT_A" ":b!b@localhost PART ${CHAN}" "B parted"
sendB "JOIN ${CHAN}\n"
check expect_new "$OUT_B" ":ircserv 473 b ${CHAN}" "B blocked by +i (473)"

# Ask bot to invite B (as op A)
sendA "PRIVMSG ${CHAN} :!invite b ${CHAN}\n"
check expect_new "$OUT_A" "${BOT_PRIVMSG_RE}.*inviting b to ${CHAN}" "bot acknowledged invite"
check expect_new "$OUT_B" "INVITE b ${CHAN}" "B received INVITE"
sendB "JOIN ${CHAN}\n"
check expect_new "$OUT_B" "JOIN ${CHAN}" "B joined after invite"

# Ask bot to kick B
sendA "PRIVMSG ${CHAN} :!kick b ${CHAN} testing kick\n"
check expect_new "$OUT_A" "${BOT_PRIVMSG_RE}.*kicking b" "bot acknowledged kick"
check expect_new "$OUT_B" "KICK ${CHAN} b" "B received KICK"

echo "[TEST] Unknown command"
sendA "PRIVMSG ${CHAN} :!nope\n"
check expect_new "$OUT_A" "${BOT_PRIVMSG_RE}.*unknown command" "unknown command handled"

echo "=== SUMMARY ==="
passed=$(( (failures==0) ? 1 : 0 ))
echo "Failed: $failures"
if (( failures == 0 )); then
  echo "All bot tests passed. Trillian-Astra is purring."
  exit 0
else
  echo "Some bot tests failed. Logs are in: $TMPDIR"
  echo "Tip: KEEP_TMP=1 rerun to keep them around."
  exit 1
fi

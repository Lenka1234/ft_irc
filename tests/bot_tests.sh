#!/usr/bin/env bash
# tests/bot_tests.sh
# Reliable functional test for Trillian-Astra (covers every command).
#
# Usage:
#   BOT_BIN=./trillian_astra bash ./tests/bot_tests.sh 127.0.0.1 6667 1234 '#t' Trillian-Astra
#
# Tips:
#   KEEP_TMP=1   keep logs
#   TIMEOUT=6    longer waits on slow machines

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
TIMEOUT="${TIMEOUT:-10}"

TMPDIR="$(mktemp -d)"
FIFO_A="$TMPDIR/a.in"; OUT_A="$TMPDIR/a.out"; FD_A=""; PID_A=""
FIFO_B="$TMPDIR/b.in"; OUT_B="$TMPDIR/b.out"; FD_B=""; PID_B=""
FIFO_C="$TMPDIR/c.in"; OUT_C="$TMPDIR/c.out"; FD_C=""; PID_C=""
BOT_LOG="$TMPDIR/bot.log"; BOT_PID=""

say() { printf '%s\n' "$*"; }
dbg() { if [ "$VERBOSE" = "1" ]; then printf '%s\n' "$*" >&2; fi; }

cleanup() {
  set +e
  if [ -n "${BOT_PID:-}" ]; then kill "$BOT_PID" 2>/dev/null; fi
  if [ -n "${FD_A:-}" ]; then eval "exec ${FD_A}>&-"; fi
  if [ -n "${FD_B:-}" ]; then eval "exec ${FD_B}>&-"; fi
  if [ -n "${FD_C:-}" ]; then eval "exec ${FD_C}>&-"; fi
  if [ -n "${PID_A:-}" ]; then kill "$PID_A" 2>/dev/null; fi
  if [ -n "${PID_B:-}" ]; then kill "$PID_B" 2>/dev/null; fi
  if [ -n "${PID_C:-}" ]; then kill "$PID_C" 2>/dev/null; fi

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
  tail -n 40 "$file" 2>/dev/null || true
  say "-------------------------"
  return 1
}

count_lines() { grep -E "$2" "$1" 2>/dev/null | wc -l | tr -d ' '; }

fail=0
say "[SCRIPT] TMPDIR=$TMPDIR"
say "[SCRIPT] CHAN=$CHAN BOT=$BOT_NICK"

say "[TEST] Register A and create $CHAN"
start_client "$FIFO_A" "$OUT_A" "a" FD_A PID_A
wait_for "$OUT_A" ":ircserv 001 a" "A registered" 6 || fail=$((fail+1))
send_fd "$FD_A" "JOIN $CHAN"
wait_for "$OUT_A" "JOIN $CHAN" "A joined $CHAN" 6 || fail=$((fail+1))

# A should be op
send_fd "$FD_A" "NAMES $CHAN"
wait_for "$OUT_A" " 353 a = $CHAN :.*@a" "A is operator (@a in NAMES)" 6 || fail=$((fail+1))

say "[TEST] Start bot: $BOT_BIN"
( "$BOT_BIN" "$HOST" "$PORT" "$PASS" "$BOT_NICK" >"$BOT_LOG" 2>&1 ) &
BOT_PID="$!"

wait_for "$OUT_A" ":${BOT_NICK}![^ ]+ JOIN $CHAN" "Bot joined $CHAN" 10 || fail=$((fail+1))

# give bot op
say "[TEST] Give bot operator"
send_fd "$FD_A" "MODE $CHAN +o $BOT_NICK"
send_fd "$FD_A" "NAMES $CHAN"
wait_for "$OUT_A" " 353 a = $CHAN :.*@${BOT_NICK}" "Bot is operator (@$BOT_NICK in NAMES)" 8 || fail=$((fail+1))

# warm up bot cache
say "[TEST] Refresh bot cache via !names"
send_fd "$FD_A" "PRIVMSG $CHAN :!names $CHAN"
wait_for "$OUT_A" ":${BOT_NICK}![^ ]+ PRIVMSG $CHAN :.*requesting NAMES" "!names acknowledged" 8 || fail=$((fail+1))
wait_for "$OUT_A" ":${BOT_NICK}![^ ]+ PRIVMSG $CHAN :.*names in $CHAN" "!names results printed" 8 || fail=$((fail+1))

say "[TEST] Basic commands"
send_fd "$FD_A" "PRIVMSG $CHAN :!help" "PRIVMSG $CHAN :!help roll"
wait_for "$OUT_A" ":${BOT_NICK}![^ ]+ PRIVMSG $CHAN :.*Commands:" "!help list" 6 || fail=$((fail+1))
wait_for "$OUT_A" ":${BOT_NICK}![^ ]+ PRIVMSG $CHAN :.*!roll" "!help roll" 6 || fail=$((fail+1))

send_fd "$FD_A" "PRIVMSG $CHAN :!theme"
wait_for "$OUT_A" ":${BOT_NICK}![^ ]+ PRIVMSG $CHAN :.*themes: neon, cozy, 42, girly" "!theme list" 6 || fail=$((fail+1))
send_fd "$FD_A" "PRIVMSG $CHAN :!theme girly"
wait_for "$OUT_A" ":${BOT_NICK}![^ ]+ PRIVMSG $CHAN :.*theme set to girly" "!theme set" 6 || fail=$((fail+1))

send_fd "$FD_A" "PRIVMSG $CHAN :!colors off"
wait_for "$OUT_A" ":${BOT_NICK}![^ ]+ PRIVMSG $CHAN :.*colors OFF" "!colors off" 6 || fail=$((fail+1))
send_fd "$FD_A" "PRIVMSG $CHAN :!colors on"
wait_for "$OUT_A" ":${BOT_NICK}![^ ]+ PRIVMSG $CHAN :.*colors ON" "!colors on" 6 || fail=$((fail+1))

send_fd "$FD_A" "PRIVMSG $CHAN :!about" "PRIVMSG $CHAN :!uptime" "PRIVMSG $CHAN :!time" "PRIVMSG $CHAN :!stats" "PRIVMSG $CHAN :!rules"
wait_for "$OUT_A" ":${BOT_NICK}![^ ]+ PRIVMSG $CHAN :.*themed IRC bot" "!about" 6 || fail=$((fail+1))
wait_for "$OUT_A" ":${BOT_NICK}![^ ]+ PRIVMSG $CHAN :.*uptime:" "!uptime" 6 || fail=$((fail+1))
wait_for "$OUT_A" ":${BOT_NICK}![^ ]+ PRIVMSG $CHAN :.*time:" "!time" 6 || fail=$((fail+1))
wait_for "$OUT_A" ":${BOT_NICK}![^ ]+ PRIVMSG $CHAN :.*stats:" "!stats" 6 || fail=$((fail+1))
wait_for "$OUT_A" ":${BOT_NICK}![^ ]+ PRIVMSG $CHAN :.*Rules:" "!rules" 6 || fail=$((fail+1))

send_fd "$FD_A" "PRIVMSG $CHAN :!motivation" "PRIVMSG $CHAN :!fortune"
wait_for "$OUT_A" ":${BOT_NICK}![^ ]+ PRIVMSG $CHAN :" "!motivation reply" 6 || fail=$((fail+1))
wait_for "$OUT_A" ":${BOT_NICK}![^ ]+ PRIVMSG $CHAN :.*Recommendation:" "!fortune reply" 6 || fail=$((fail+1))

send_fd "$FD_A" "PRIVMSG $CHAN :!ping" "PRIVMSG $CHAN :!roll" "PRIVMSG $CHAN :!8ball will i pass"
wait_for "$OUT_A" ":${BOT_NICK}![^ ]+ PRIVMSG $CHAN :.*pong" "!ping" 6 || fail=$((fail+1))
wait_for "$OUT_A" ":${BOT_NICK}![^ ]+ PRIVMSG $CHAN :.*rolled [0-9]+/100" "!roll" 6 || fail=$((fail+1))
wait_for "$OUT_A" ":${BOT_NICK}![^ ]+ PRIVMSG $CHAN :.*🎱" "!8ball" 6 || fail=$((fail+1))

send_fd "$FD_A" "PRIVMSG $CHAN :!selftest"
wait_for "$OUT_A" ":${BOT_NICK}![^ ]+ PRIVMSG $CHAN :.*selftest: connected=" "!selftest status" 6 || fail=$((fail+1))
wait_for "$OUT_A" ":${BOT_NICK}![^ ]+ PRIVMSG $CHAN :.*RTT" "!selftest RTT" 8 || fail=$((fail+1))

say "[TEST] Welcome toggle"
send_fd "$FD_A" "PRIVMSG $CHAN :!welcome on"
wait_for "$OUT_A" ":${BOT_NICK}![^ ]+ PRIVMSG $CHAN :.*welcome messages: ON" "!welcome on" 6 || fail=$((fail+1))

start_client "$FIFO_B" "$OUT_B" "b" FD_B PID_B
wait_for "$OUT_B" ":ircserv 001 b" "B registered" 6 || fail=$((fail+1))
send_fd "$FD_B" "JOIN $CHAN"
wait_for "$OUT_B" "JOIN $CHAN" "B joined $CHAN" 6 || fail=$((fail+1))
wait_for "$OUT_A" ":${BOT_NICK}![^ ]+ PRIVMSG $CHAN :.*welcome to $CHAN" "welcome triggered on join" 6 || fail=$((fail+1))

send_fd "$FD_A" "PRIVMSG $CHAN :!welcome off"
wait_for "$OUT_A" ":${BOT_NICK}![^ ]+ PRIVMSG $CHAN :.*welcome messages: OFF" "!welcome off" 6 || fail=$((fail+1))

before="$(count_lines "$OUT_A" "welcome to $CHAN")"
start_client "$FIFO_C" "$OUT_C" "c" FD_C PID_C
wait_for "$OUT_C" ":ircserv 001 c" "C registered" 6 || fail=$((fail+1))
send_fd "$FD_C" "JOIN $CHAN"
wait_for "$OUT_C" "JOIN $CHAN" "C joined $CHAN" 6 || fail=$((fail+1))
sleep 1.5
after="$(count_lines "$OUT_A" "welcome to $CHAN")"
if [ "$after" -eq "$before" ]; then
  say "[PASS] welcome OFF suppresses welcome"
else
  say "[FAIL] welcome OFF did not suppress welcome"
  fail=$((fail+1))
fi

say "[TEST] Quiet toggle (ops-only)"
send_fd "$FD_A" "PRIVMSG $CHAN :!quiet on"
wait_for "$OUT_A" ":${BOT_NICK}![^ ]+ PRIVMSG $CHAN :.*quiet mode: ON" "!quiet on" 6 || fail=$((fail+1))

before="$(count_lines "$OUT_A" ":${BOT_NICK}![^ ]+ PRIVMSG $CHAN :.*pong")"
send_fd "$FD_B" "PRIVMSG $CHAN :!ping"
sleep 0.8
after="$(count_lines "$OUT_A" ":${BOT_NICK}![^ ]+ PRIVMSG $CHAN :.*pong")"
if [ "$after" -eq "$before" ]; then
  say "[PASS] quiet ON ignores non-op commands"
else
  say "[FAIL] quiet ON did not ignore"
  fail=$((fail+1))
fi

send_fd "$FD_A" "PRIVMSG $CHAN :!quiet off"
wait_for "$OUT_A" ":${BOT_NICK}![^ ]+ PRIVMSG $CHAN :.*quiet mode: OFF" "!quiet off" 6 || fail=$((fail+1))

say "[TEST] INVITE/KICK/OP (bot + requester must be op)"
# Set +i, make B part, ensure blocked, then invite via bot
send_fd "$FD_A" "MODE $CHAN +i"
sleep 0.3
send_fd "$FD_B" "PART $CHAN :leaving"
wait_for "$OUT_A" ":b!b@localhost PART $CHAN" "B parted" 6 || fail=$((fail+1))
send_fd "$FD_B" "JOIN $CHAN"
wait_for "$OUT_B" ":ircserv 473 b $CHAN" "B blocked by +i (473)" 6 || fail=$((fail+1))

send_fd "$FD_A" "PRIVMSG $CHAN :!invite b $CHAN"
wait_for "$OUT_A" ":${BOT_NICK}![^ ]+ PRIVMSG $CHAN :.*inviting b" "bot acknowledged invite" 6 || fail=$((fail+1))
wait_for "$OUT_B" ":${BOT_NICK}![^ ]+ INVITE b $CHAN" "B received INVITE" 8 || fail=$((fail+1))

send_fd "$FD_B" "JOIN $CHAN"
wait_for "$OUT_B" "JOIN $CHAN" "B joined after invite" 6 || fail=$((fail+1))

send_fd "$FD_A" "PRIVMSG $CHAN :!op b $CHAN"
wait_for "$OUT_A" ":${BOT_NICK}![^ ]+ PRIVMSG $CHAN :.*giving operator to b" "!op acknowledged" 8 || fail=$((fail+1))

send_fd "$FD_A" "NAMES $CHAN"
wait_for "$OUT_A" " 353 a = $CHAN :.*@b" "NAMES shows @b" 8 || fail=$((fail+1))

send_fd "$FD_A" "PRIVMSG $CHAN :!kick b $CHAN be nice though"
wait_for "$OUT_A" ":${BOT_NICK}![^ ]+ PRIVMSG $CHAN :.*kicking b" "bot acknowledged kick" 8 || fail=$((fail+1))
wait_for "$OUT_B" "KICK $CHAN b" "B received KICK" 8 || fail=$((fail+1))

say "[TEST] Unknown command"
send_fd "$FD_A" "PRIVMSG $CHAN :!doesnotexist"
wait_for "$OUT_A" ":${BOT_NICK}![^ ]+ PRIVMSG $CHAN :.*unknown command" "unknown command handled" 6 || fail=$((fail+1))

say "[TEST] Bot graceful QUIT (SIGINT) + disappears from NAMES"
kill -INT "$BOT_PID" 2>/dev/null || true
sleep 0.8
send_fd "$FD_A" "NAMES $CHAN"
sleep 0.2

end=$(( $(date +%s) + 6 ))
gone=0

while [ "$(date +%s)" -lt "$end" ]; do
  # Grab the most recent 353 for this channel
  last353="$(grep -a -E " 353 a = $CHAN :" "$OUT_A" | tail -n 1)"

  # If last 353 does NOT mention the bot, it's gone ✅
  if [ -n "$last353" ] && ! echo "$last353" | grep -a -q "$BOT_NICK"; then
    gone=1
    break
  fi

  send_fd "$FD_A" "NAMES $CHAN"
  sleep 0.4
done

if [ "$gone" -eq 1 ]; then
  say "[PASS] Bot no longer in NAMES"
else
  say "[FAIL] Bot still in NAMES"
  fail=$((fail+1))
fi

# bot log sanity
if grep -E -qi "(send failed|recv failed|errno)" "$BOT_LOG" 2>/dev/null; then
  say "[FAIL] bot.log contains send/recv/errno failures"
  tail -n 40 "$BOT_LOG" || true
  fail=$((fail+1))
else
  say "[PASS] bot.log clean of send/recv/errno"
fi

say "=== SUMMARY ==="
if [ "$fail" -eq 0 ]; then
  say "Passed: ALL"
  say "All bot functional tests passed."
else
  say "Failed: $fail"
  say "Some bot functional tests failed. TMPDIR=$TMPDIR"
fi

exit "$fail"

#!/usr/bin/env bash
set -u
set -o pipefail

HOST="${1:-127.0.0.1}"
PORT="${2:-6667}"
PASS="${3:-mypassword}"
CHAN="${4:-#t}"
BOTNICK="${5:-Trillian-Astra}"
BOT_BIN="${BOT_BIN:-./trillian_astra}"
TIMEOUT="${TIMEOUT:-8}"
KEEP_TMP="${KEEP_TMP:-0}"

TMPDIR="$(mktemp -d)"
FIFO_A="$TMPDIR/a.in"; OUT_A="$TMPDIR/a.out"
FIFO_B="$TMPDIR/b.in"; OUT_B="$TMPDIR/b.out"
FIFO_C="$TMPDIR/c.in"; OUT_C="$TMPDIR/c.out"
BOT_LOG="$TMPDIR/bot.log"

say(){ printf '%s\n' "$*"; }

# ----- detect nc quit flag (-q or -N) -----
NC_QUIT=()
if nc -h 2>&1 | grep -q -- " -q "; then
  NC_QUIT=(-q 1)
elif nc -h 2>&1 | grep -q -- " -N"; then
  NC_QUIT=(-N)
fi

cleanup(){
  set +e
  [[ -n "${BOT_PID:-}" ]] && kill "$BOT_PID" 2>/dev/null
  [[ -n "${PID_A:-}" ]] && kill "$PID_A" 2>/dev/null
  [[ -n "${PID_B:-}" ]] && kill "$PID_B" 2>/dev/null
  [[ -n "${PID_C:-}" ]] && kill "$PID_C" 2>/dev/null
  [[ -n "${TAIL_A:-}" ]] && kill "$TAIL_A" 2>/dev/null
  [[ -n "${TAIL_B:-}" ]] && kill "$TAIL_B" 2>/dev/null
  [[ -n "${TAIL_C:-}" ]] && kill "$TAIL_C" 2>/dev/null
  rm -rf "$TMPDIR"
}
trap cleanup EXIT

mkfifo "$FIFO_A" "$FIFO_B" "$FIFO_C"
: >"$OUT_A"; : >"$OUT_B"; : >"$OUT_C"; : >"$BOT_LOG"

stdbuf -oL tail -n +1 -F "$OUT_A" | stdbuf -oL sed 's/^/[A] /' & TAIL_A=$!
stdbuf -oL tail -n +1 -F "$OUT_B" | stdbuf -oL sed 's/^/[B] /' & TAIL_B=$!
stdbuf -oL tail -n +1 -F "$OUT_C" | stdbuf -oL sed 's/^/[C] /' & TAIL_C=$!

# persistent clients
nc -C "${NC_QUIT[@]}" "$HOST" "$PORT" <"$FIFO_A" >>"$OUT_A" 2>&1 & PID_A=$!
nc -C "${NC_QUIT[@]}" "$HOST" "$PORT" <"$FIFO_B" >>"$OUT_B" 2>&1 & PID_B=$!
nc -C "${NC_QUIT[@]}" "$HOST" "$PORT" <"$FIFO_C" >>"$OUT_C" 2>&1 & PID_C=$!

sendA(){ printf '%b' "$1" >"$FIFO_A"; }
sendB(){ printf '%b' "$1" >"$FIFO_B"; }
sendC(){ printf '%b' "$1" >"$FIFO_C"; }

wait_for(){
  # $1 file, $2 regex, $3 seconds
  local file="$1" re="$2" sec="$3"
  local i=0
  while [ "$i" -lt $((sec*10)) ]; do
    if grep -qE "$re" "$file" 2>/dev/null; then
      return 0
    fi
    sleep 0.1
    i=$((i+1))
  done
  return 1
}

expect(){
  # $1 name, $2 file, $3 regex
  local name="$1" file="$2" re="$3"
  if wait_for "$file" "$re" "$TIMEOUT"; then
    say "[PASS] $name"
    return 0
  else
    say "[FAIL] $name"
    say "       (pattern: $re)"
    return 1
  fi
}

PASSN=0; FAILN=0
pass(){ PASSN=$((PASSN+1)); }
fail(){ FAILN=$((FAILN+1)); }

say "[SCRIPT] TMPDIR=$TMPDIR"

# ---- A registers and creates channel ----
say "[TEST] Register A (op) and create $CHAN"
sendA "PASS $PASS\nNICK a\nUSER a 0 * :A\nJOIN $CHAN\n"
expect "A registered" "$OUT_A" ":ircserv 001 a" && pass || fail
expect "A joined $CHAN" "$OUT_A" "JOIN $CHAN" && pass || fail

# ---- Start bot ----
say "[TEST] Start bot: $BOT_BIN"
"$BOT_BIN" "$HOST" "$PORT" "$PASS" "$BOTNICK" >"$BOT_LOG" 2>&1 & BOT_PID=$!
expect "Bot joined $CHAN" "$OUT_A" ":${BOTNICK}![^ ]+ JOIN $CHAN" && pass || fail

# Give bot operator and ensure we can see it
say "[TEST] Give bot operator: MODE $CHAN +o $BOTNICK"
sendA "MODE $CHAN +o $BOTNICK\n"
# Some servers echo MODE to all; accept either echo or silent.
if wait_for "$OUT_A" "MODE $CHAN \+o $BOTNICK" 2; then
  say "[PASS] Saw MODE +o broadcast (optional)"; pass
else
  say "[PASS] MODE +o broadcast not required"; pass
fi

# Refresh bot caches
say "[TEST] Refresh bot op cache via !names"
sendA "PRIVMSG $CHAN :!names\n"
expect "!names acknowledged" "$OUT_A" ":${BOTNICK}![^ ]+ PRIVMSG $CHAN :.*requesting NAMES" && pass || fail
expect "!names results printed" "$OUT_A" ":${BOTNICK}![^ ]+ PRIVMSG $CHAN :.*names in" && pass || fail

# Verify NAMES shows bot as @op
say "[TEST] Operator visibility (NAMES contains @${BOTNICK})"
sendA "NAMES $CHAN\n"
if expect "NAMES includes @${BOTNICK}" "$OUT_A" " 353 a = $CHAN :.*@${BOTNICK}"; then pass; else fail; fi

# ---- Core command sanity ----
say "[TEST] !help / !help <cmd>"
sendA "PRIVMSG $CHAN :!help\n"
expect "!help shows command list" "$OUT_A" ":${BOTNICK}![^ ]+ PRIVMSG $CHAN :.*Commands:" && pass || fail
sendA "PRIVMSG $CHAN :!help roll\n"
expect "!help roll shows roll help" "$OUT_A" ":${BOTNICK}![^ ]+ PRIVMSG $CHAN :.*!roll" && pass || fail

say "[TEST] !theme + !colors"
sendA "PRIVMSG $CHAN :!theme\n"
expect "!theme shows themes" "$OUT_A" ":${BOTNICK}![^ ]+ PRIVMSG $CHAN :.*themes: neon, cozy, 42, girly" && pass || fail
sendA "PRIVMSG $CHAN :!theme girly\n"
expect "!theme girly sets theme" "$OUT_A" ":${BOTNICK}![^ ]+ PRIVMSG $CHAN :.*theme set to girly" && pass || fail
sendA "PRIVMSG $CHAN :!colors off\n"
expect "!colors off acknowledged" "$OUT_A" ":${BOTNICK}![^ ]+ PRIVMSG $CHAN :.*colors OFF" && pass || fail
sendA "PRIVMSG $CHAN :!colors on\n"
expect "!colors on acknowledged" "$OUT_A" ":${BOTNICK}![^ ]+ PRIVMSG $CHAN :.*colors ON" && pass || fail

say "[TEST] !about / !uptime / !time / !stats / !rules"
sendA "PRIVMSG $CHAN :!about\n"
expect "!about replied" "$OUT_A" ":${BOTNICK}![^ ]+ PRIVMSG $CHAN :.*themed IRC bot" && pass || fail
sendA "PRIVMSG $CHAN :!uptime\n"
expect "!uptime replied" "$OUT_A" ":${BOTNICK}![^ ]+ PRIVMSG $CHAN :.*uptime:" && pass || fail
sendA "PRIVMSG $CHAN :!time\n"
expect "!time replied" "$OUT_A" ":${BOTNICK}![^ ]+ PRIVMSG $CHAN :.*time:" && pass || fail
sendA "PRIVMSG $CHAN :!stats\n"
expect "!stats replied" "$OUT_A" ":${BOTNICK}![^ ]+ PRIVMSG $CHAN :.*stats:" && pass || fail
sendA "PRIVMSG $CHAN :!rules\n"
expect "!rules replied" "$OUT_A" ":${BOTNICK}![^ ]+ PRIVMSG $CHAN :.*Rules:" && pass || fail

say "[TEST] !motivation / !fortune"
sendA "PRIVMSG $CHAN :!motivation\n"
expect "!motivation produced a reply" "$OUT_A" ":${BOTNICK}![^ ]+ PRIVMSG $CHAN :" && pass || fail
sendA "PRIVMSG $CHAN :!fortune\n"
expect "!fortune includes Recommendation" "$OUT_A" ":${BOTNICK}![^ ]+ PRIVMSG $CHAN :.*Recommendation:" && pass || fail

say "[TEST] !ping / !roll / !8ball"
sendA "PRIVMSG $CHAN :!ping\n"
expect "!ping -> pong" "$OUT_A" ":${BOTNICK}![^ ]+ PRIVMSG $CHAN :.*pong" && pass || fail
sendA "PRIVMSG $CHAN :!roll\n"
expect "!roll -> rolled" "$OUT_A" ":${BOTNICK}![^ ]+ PRIVMSG $CHAN :.*rolled [0-9]+/100" && pass || fail
sendA "PRIVMSG $CHAN :!8ball will i pass\?\n"
expect "!8ball replied" "$OUT_A" ":${BOTNICK}![^ ]+ PRIVMSG $CHAN :.*🎱" && pass || fail

say "[TEST] !selftest (expects 2 lines: status + RTT follow-up)"
sendA "PRIVMSG $CHAN :!selftest\n"
expect "!selftest status" "$OUT_A" ":${BOTNICK}![^ ]+ PRIVMSG $CHAN :.*selftest: connected=" && pass || fail
expect "!selftest RTT follow-up" "$OUT_A" ":${BOTNICK}![^ ]+ PRIVMSG $CHAN :.*RTT" && pass || fail

# ---- Welcome toggles ----
say "[TEST] !welcome on/off + join-trigger"
sendA "PRIVMSG $CHAN :!welcome on\n"
expect "!welcome on" "$OUT_A" ":${BOTNICK}![^ ]+ PRIVMSG $CHAN :.*welcome messages: ON" && pass || fail

say "[TEST] Register B and join (welcome should trigger)"
sendB "PASS $PASS\nNICK b\nUSER b 0 * :B\nJOIN $CHAN\n"
expect "B registered" "$OUT_B" ":ircserv 001 b" && pass || fail
expect "B joined $CHAN" "$OUT_B" "JOIN $CHAN" && pass || fail
expect "welcome message on join (B)" "$OUT_A" ":${BOTNICK}![^ ]+ PRIVMSG $CHAN :.*welcome to" && pass || fail

sendA "PRIVMSG $CHAN :!welcome off\n"
expect "!welcome off" "$OUT_A" ":${BOTNICK}![^ ]+ PRIVMSG $CHAN :.*welcome messages: OFF" && pass || fail

say "[TEST] Register C and join (welcome should NOT trigger)"
sendC "PASS $PASS\nNICK c\nUSER c 0 * :C\nJOIN $CHAN\n"
expect "C registered" "$OUT_C" ":ircserv 001 c" && pass || fail
expect "C joined $CHAN" "$OUT_C" "JOIN $CHAN" && pass || fail
# ensure we do NOT see another welcome for c within 2 seconds
if wait_for "$OUT_A" ":${BOTNICK}![^ ]+ PRIVMSG $CHAN :.*10c: welcome to" 2; then
  say "[FAIL] welcome OFF suppresses welcome (unexpected welcome)"; fail
else
  say "[PASS] welcome OFF suppresses welcome"; pass
fi

# ---- Quiet mode ----
say "[TEST] !quiet on/off (ops-only)"
sendA "PRIVMSG $CHAN :!quiet on\n"
expect "!quiet on" "$OUT_A" ":${BOTNICK}![^ ]+ PRIVMSG $CHAN :.*quiet mode: ON" && pass || fail
sendB "PRIVMSG $CHAN :!roll\n"
# When quiet=ON, non-op B should be ignored (no bot roll reply for b)
if wait_for "$OUT_A" ":${BOTNICK}![^ ]+ PRIVMSG $CHAN :.*10b: rolled" 2; then
  say "[FAIL] quiet ON ignores non-op commands (saw reply)"; fail
else
  say "[PASS] quiet ON ignores non-op commands"; pass
fi
sendA "PRIVMSG $CHAN :!quiet off\n"
expect "!quiet off" "$OUT_A" ":${BOTNICK}![^ ]+ PRIVMSG $CHAN :.*quiet mode: OFF" && pass || fail

# ---- Invite/Kick/Op (ops-only) ----
say "[TEST] !invite / !kick / !op (ops-only; requester A must be op, bot must be op)"
# force invite-only
sendA "MODE $CHAN +i\n"
# make sure B not in channel
sendB "PART $CHAN :prep\n"
expect "B parted" "$OUT_A" ":b!b@localhost PART $CHAN" && pass || fail
# B can't rejoin due to +i
sendB "JOIN $CHAN\n"
expect "B blocked by +i (473)" "$OUT_B" ":ircserv 473 b $CHAN" && pass || fail
# bot invites B
sendA "PRIVMSG $CHAN :!invite b\n"
expect "bot acknowledged invite" "$OUT_A" ":${BOTNICK}![^ ]+ PRIVMSG $CHAN :.*inviting b" && pass || fail
expect "B received INVITE" "$OUT_B" ":${BOTNICK}![^ ]+ INVITE b $CHAN" && pass || fail
sendB "JOIN $CHAN\n"
expect "B joined after invite" "$OUT_B" ":b!b@localhost JOIN $CHAN" && pass || fail

# !op b (make b operator)
sendA "PRIVMSG $CHAN :!op b\n"
# accept either acknowledgement text OR MODE broadcast; we assert at least one
if wait_for "$OUT_A" ":${BOTNICK}![^ ]+ PRIVMSG $CHAN :.*giving operator to b" 2 || wait_for "$OUT_A" "MODE $CHAN \+o b" 2; then
  say "[PASS] !op acknowledged"; pass
else
  say "[FAIL] !op acknowledged"; fail
fi

# verify b is op via NAMES
sendA "NAMES $CHAN\n"
if expect "NAMES includes @b" "$OUT_A" " 353 a = $CHAN :.*@b"; then pass; else fail; fi

# kick b (ops-only)
sendA "PRIVMSG $CHAN :!kick b $CHAN testing\n"
expect "bot acknowledged kick" "$OUT_A" ":${BOTNICK}![^ ]+ PRIVMSG $CHAN :.*kicking b" && pass || fail
expect "B received KICK" "$OUT_B" "KICK $CHAN b" && pass || fail

# ---- Unknown command ----
say "[TEST] Unknown command"
sendA "PRIVMSG $CHAN :!nope\n"
expect "unknown command handled" "$OUT_A" ":${BOTNICK}![^ ]+ PRIVMSG $CHAN :.*unknown command" && pass || fail

# ---- Bot QUIT handoff (operator safety) ----
say "[TEST] Bot graceful QUIT hands off operator and disappears from NAMES"
# Ensure A is not op, bot is op (so handoff matters)
sendA "MODE $CHAN -o a\n"
# refresh names list from server side
sendA "NAMES $CHAN\n"
# if server still shows @a, we can't guarantee -o implemented; accept and skip handoff requirement
if grep -qE " 353 a = $CHAN :.*@a" "$OUT_A"; then
  say "[WARN] Server still shows @a after -o; skipping strict handoff test (server may not support -o)."
else
  # kill bot and expect it to QUIT + op a
  kill -INT "$BOT_PID" 2>/dev/null || true
  expect "saw bot QUIT" "$OUT_A" ":${BOTNICK}![^ ]+ QUIT" && pass || fail
  # expect op handoff (MODE +o a) OR NAMES shows @a after quit
  if wait_for "$OUT_A" "MODE $CHAN \+o a" 4; then
    say "[PASS] saw MODE +o a handoff"; pass
  else
    # request names and see @a and no bot
    sendA "NAMES $CHAN\n"
    if grep -qE " 353 a = $CHAN :.*@a" "$OUT_A"; then
      say "[PASS] @a present after bot quit"; pass
    else
      say "[FAIL] no operator handoff detected"; fail
    fi
  fi
  # ensure bot is gone from names
  sendA "NAMES $CHAN\n"
  if grep -qE " 353 a = $CHAN :.*${BOTNICK}" "$OUT_A"; then
    say "[FAIL] bot still in NAMES after quit"; fail
  else
    say "[PASS] bot not in NAMES after quit"; pass
  fi
fi

# ---- Bot log sanity: no scary errno messages ----
say "[TEST] Bot log sanity (no send/recv failed)"
if grep -qE "(send failed|recv failed|errno)" "$BOT_LOG"; then
  say "[FAIL] bot.log contains error strings (send/recv/errno)"; fail
else
  say "[PASS] bot.log clean of send/recv/errno"; pass
fi

say "=== SUMMARY ==="
say "Passed: $PASSN"
say "Failed: $FAILN"

if [ "$KEEP_TMP" = "1" ]; then
  say "[SCRIPT] keeping logs in $TMPDIR"
else
  rm -rf "$TMPDIR" || true
fi

[ "$FAILN" -eq 0 ]

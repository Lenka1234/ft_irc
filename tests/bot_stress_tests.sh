#!/usr/bin/env bash
set -u
set -o pipefail

HOST="${1:-127.0.0.1}"
PORT="${2:-6667}"
PASS="${3:-mypassword}"
CHAN="${4:-#t}"
BOTNICK="${5:-Trillian-Astra}"
BOT_BIN="${BOT_BIN:-./trillian_astra}"
TIMEOUT="${TIMEOUT:-6}"
KEEP_TMP="${KEEP_TMP:-0}"

TMPDIR="$(mktemp -d)"
FIFO_A="$TMPDIR/a.in"; OUT_A="$TMPDIR/a.out"
BOT_LOG="$TMPDIR/bot.log"

say(){ printf '%s\n' "$*"; }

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
  [[ -n "${TAIL_A:-}" ]] && kill "$TAIL_A" 2>/dev/null
  rm -rf "$TMPDIR"
}
trap cleanup EXIT

mkfifo "$FIFO_A"
: >"$OUT_A"; : >"$BOT_LOG"

stdbuf -oL tail -n +1 -F "$OUT_A" | stdbuf -oL sed 's/^/[A] /' & TAIL_A=$!

nc -C "${NC_QUIT[@]}" "$HOST" "$PORT" <"$FIFO_A" >>"$OUT_A" 2>&1 & PID_A=$!

sendA(){ printf '%b' "$1" >"$FIFO_A"; }

wait_for(){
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

PASSN=0; FAILN=0
pass(){ PASSN=$((PASSN+1)); }
fail(){ FAILN=$((FAILN+1)); }

say "[SCRIPT] TMPDIR=$TMPDIR"

say "[TEST] Register A + create $CHAN"
sendA "PASS $PASS\nNICK a\nUSER a 0 * :A\nJOIN $CHAN\n"
if wait_for "$OUT_A" ":ircserv 001 a" "$TIMEOUT"; then pass; else say "[FAIL] A registered"; fail; fi
if wait_for "$OUT_A" "JOIN $CHAN" "$TIMEOUT"; then pass; else say "[FAIL] A joined"; fail; fi

say "[TEST] Start bot"
"$BOT_BIN" "$HOST" "$PORT" "$PASS" "$BOTNICK" >"$BOT_LOG" 2>&1 & BOT_PID=$!
if wait_for "$OUT_A" ":${BOTNICK}![^ ]+ JOIN $CHAN" "$TIMEOUT"; then pass; else say "[FAIL] Bot joined"; fail; fi

say "[TEST] Give bot op + refresh op cache"
sendA "MODE $CHAN +o $BOTNICK\nPRIVMSG $CHAN :!names\n"
# NAMES reply from bot
if wait_for "$OUT_A" ":${BOTNICK}![^ ]+ PRIVMSG $CHAN :.*names in" "$TIMEOUT"; then pass; else say "[FAIL] bot names printed"; fail; fi

say "[TEST] Operator presence: NAMES includes @${BOTNICK}"
sendA "NAMES $CHAN\n"
if wait_for "$OUT_A" " 353 a = $CHAN :.*@${BOTNICK}" "$TIMEOUT"; then pass; else say "[FAIL] @bot in NAMES"; fail; fi

say "[TEST] Command-blizzard (every command, repeated)"
CMDS=(
  "!help" "!help roll" "!theme" "!theme neon" "!colors off" "!colors on"
  "!about" "!uptime" "!time" "!stats" "!rules"
  "!motivation" "!fortune" "!ping" "!roll" "!8ball stress?" "!selftest"
  "!welcome on" "!welcome off" "!quiet on" "!quiet off" "!names"
)

# fire a burst
START_REPLIES=$(grep -cE ":${BOTNICK}![^ ]+ PRIVMSG $CHAN" "$OUT_A" 2>/dev/null || true)

end=$((SECONDS + TIMEOUT))
while [ $SECONDS -lt $end ]; do
  i=0
  while [ $i -lt ${#CMDS[@]} ]; do
    sendA "PRIVMSG $CHAN :${CMDS[$i]}\n"
    i=$((i+1))
  done
  sleep 0.1
done

END_REPLIES=$(grep -cE ":${BOTNICK}![^ ]+ PRIVMSG $CHAN" "$OUT_A" 2>/dev/null || true)
DELTA=$((END_REPLIES - START_REPLIES))

if [ "$DELTA" -ge 60 ]; then
  say "[PASS] Bot kept replying under load (replies +$DELTA)"; pass
else
  say "[FAIL] Too few bot replies under load (replies +$DELTA). Check $TMPDIR"; fail
fi

say "[TEST] Bot QUIT under stress (SIGINT) leaves channel + hands off (best-effort)"
kill -INT "$BOT_PID" 2>/dev/null || true
if wait_for "$OUT_A" ":${BOTNICK}![^ ]+ QUIT" 4; then
  say "[PASS] Saw bot QUIT"; pass
else
  say "[FAIL] Missing bot QUIT"; fail
fi

sendA "NAMES $CHAN\n"
if grep -qE " 353 a = $CHAN :.*${BOTNICK}" "$OUT_A"; then
  say "[FAIL] Bot still in NAMES after QUIT"; fail
else
  say "[PASS] Bot not in NAMES after QUIT"; pass
fi

say "[TEST] Bot log sanity (no send/recv/errno strings)"
if grep -qE "(send failed|recv failed|errno)" "$BOT_LOG"; then
  say "[FAIL] bot.log contains error strings"; fail
else
  say "[PASS] bot.log clean"; pass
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

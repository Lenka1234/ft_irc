#!/usr/bin/env bash
# tests/bot_stress_tests.sh
# Stress test for Trillian-Astra (exercises all commands under load).
#
# Usage:
# KEEP_TMP=1 TIMEOUT=6 BOT_BIN=./trillian_astra bash ./tests/bot_stress_tests.sh 127.0.0.1 6667 mypassword '#t' Trillian-Astra

set -u
set -o pipefail

HOST="${1:-127.0.0.1}"
PORT="${2:-6667}"
PASS="${3:-mypassword}"
CHAN="${4:-#t}"
BOT_NICK="${5:-Trillian-Astra}"
BOT_BIN="${BOT_BIN:-./trillian_astra}"

TMPDIR="$(mktemp -d)"
FIFO_A="$TMPDIR/a.in"; FIFO_B="$TMPDIR/b.in"
OUT_A="$TMPDIR/a.out"; OUT_B="$TMPDIR/b.out"
BOT_LOG="$TMPDIR/bot.log"

echo "[SCRIPT] TMPDIR=$TMPDIR"

cleanup() {
  [[ -n "${BOT_PID:-}" ]] && kill "$BOT_PID" 2>/dev/null || true
  [[ -n "${PID_A:-}" ]] && kill "$PID_A" 2>/dev/null || true
  [[ -n "${PID_B:-}" ]] && kill "$PID_B" 2>/dev/null || true
  exec 3>&- 2>/dev/null || true
  exec 4>&- 2>/dev/null || true
  if [[ "${KEEP_TMP:-0}" == "1" ]]; then
    echo "[SCRIPT] keeping logs in $TMPDIR"
  else
    rm -rf "$TMPDIR"
  fi
}
trap cleanup EXIT

mkfifo "$FIFO_A" "$FIFO_B"
: > "$OUT_A"; : > "$OUT_B"; : > "$BOT_LOG"
exec 3<>"$FIFO_A"
exec 4<>"$FIFO_B"
sendA(){ printf "%b" "$1" >&3; }
sendB(){ printf "%b" "$1" >&4; }

nc -C "$HOST" "$PORT" <"$FIFO_A" >>"$OUT_A" 2>&1 & PID_A=$!
nc -C "$HOST" "$PORT" <"$FIFO_B" >>"$OUT_B" 2>&1 & PID_B=$!

sleep 0.5
sendA "PASS ${PASS}\nNICK a\nUSER a 0 * :A\nJOIN ${CHAN}\n"
sleep 0.8

echo "[TEST] Start bot"
"${BOT_BIN}" "$HOST" "$PORT" "$PASS" "$BOT_NICK" >"$BOT_LOG" 2>&1 & BOT_PID=$!
sleep 1.2

# Ensure bot is in CHAN if CHAN != #t (bot auto-joins #t but also auto-joins INVITE channels)
if [[ "$CHAN" != "#t" ]]; then
  echo "[TEST] Invite bot to ${CHAN}"
  sendA "MODE ${CHAN} +o a\n" 2>/dev/null || true
  sendA "INVITE ${BOT_NICK} ${CHAN}\n"
  sleep 1.0
fi

echo "[TEST] Give bot op + refresh op cache"
sendA "MODE ${CHAN} +o ${BOT_NICK}\n"
sleep 0.4
sendA "PRIVMSG ${CHAN} :!names ${CHAN}\n"
sleep 1.0

BOT_PRIVMSG_RE=":${BOT_NICK}![^ ]+ PRIVMSG ${CHAN} :"

count_replies() { grep -aE "${BOT_PRIVMSG_RE}" "$OUT_A" | wc -l | tr -d ' '; }

echo "[TEST] Command-blizzard (every command, repeated)"
before="$(count_replies)"

# Make B join so moderation commands have a target
sendB "PASS ${PASS}\nNICK b\nUSER b 0 * :B\nJOIN ${CHAN}\n"
sleep 1.0

# Turn welcome on/off quickly, colors on/off, themes, etc.
sendA "PRIVMSG ${CHAN} :!welcome on\n"
sendA "PRIVMSG ${CHAN} :!colors on\n"
sendA "PRIVMSG ${CHAN} :!theme neon\n"
sleep 0.5

i=0
while (( i < 60 )); do
  sendA "PRIVMSG ${CHAN} :!help\n"
  sendA "PRIVMSG ${CHAN} :!help roll\n"
  sendA "PRIVMSG ${CHAN} :!ping\n"
  sendA "PRIVMSG ${CHAN} :!roll\n"
  sendA "PRIVMSG ${CHAN} :!8ball storm?\n"
  sendA "PRIVMSG ${CHAN} :!about\n"
  sendA "PRIVMSG ${CHAN} :!uptime\n"
  sendA "PRIVMSG ${CHAN} :!time\n"
  sendA "PRIVMSG ${CHAN} :!stats\n"
  sendA "PRIVMSG ${CHAN} :!rules\n"
  sendA "PRIVMSG ${CHAN} :!motivation\n"
  sendA "PRIVMSG ${CHAN} :!fortune\n"
  sendA "PRIVMSG ${CHAN} :!names ${CHAN}\n"
  sendA "PRIVMSG ${CHAN} :!selftest\n"
  sendA "PRIVMSG ${CHAN} :!nope\n"

  # flip theme/colors occasionally
  if (( (i % 10) == 0 )); then
    sendA "PRIVMSG ${CHAN} :!theme cozy\n"
    sendA "PRIVMSG ${CHAN} :!colors off\n"
    sendA "PRIVMSG ${CHAN} :!colors on\n"
    sendA "PRIVMSG ${CHAN} :!theme 42\n"
  fi

  # quiet mode stress (should silence non-op B, but A still allowed)
  if (( (i % 15) == 0 )); then
    sendA "PRIVMSG ${CHAN} :!quiet on\n"
    sendB "PRIVMSG ${CHAN} :!ping\n"
    sendA "PRIVMSG ${CHAN} :!quiet off\n"
  fi

  # moderation loop: invite-only + invite + kick (requires bot op)
  if (( (i % 20) == 0 )); then
    sendA "MODE ${CHAN} +i\n"
    sendB "PART ${CHAN} :cycle\n"
    sleep 0.2
    sendA "PRIVMSG ${CHAN} :!invite b ${CHAN}\n"
    sleep 0.2
    sendB "JOIN ${CHAN}\n"
    sleep 0.2
    sendA "PRIVMSG ${CHAN} :!kick b ${CHAN} stress\n"
  fi

  i=$((i+1))
done

sleep 3.0
after="$(count_replies)"
delta=$((after-before))

if (( delta >= 50 )); then
  echo "[PASS] Bot kept replying under load (replies +$delta)"
else
  echo "[FAIL] Too few bot replies under load (replies +$delta). Check $TMPDIR"
  exit 1
fi

echo "=== SUMMARY ==="
echo "Bot stress test passed. Trillian-Astra survived."

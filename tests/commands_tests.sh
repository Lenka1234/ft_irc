#!/usr/bin/env bash
set -u
set -o pipefail

HOST="127.0.0.1"
PORT="6667"
PASS="mypassword"
CHAN="#t"

# Set KEEP_LOGS=1 to keep the temp dir after exit
KEEP_LOGS="${KEEP_LOGS:-0}"

TMPDIR="$(mktemp -d)"
FIFO_A="$TMPDIR/a.in"
FIFO_B="$TMPDIR/b.in"
FIFO_C="$TMPDIR/c.in"
OUT_A="$TMPDIR/a.out"
OUT_B="$TMPDIR/b.out"
OUT_C="$TMPDIR/c.out"

echo "[SCRIPT] TMPDIR=$TMPDIR"

cleanup() {
  # Close persistent FIFO writer FDs if open
  exec 3>&- 2>/dev/null || true
  exec 4>&- 2>/dev/null || true
  exec 5>&- 2>/dev/null || true

  [[ -n "${PID_A:-}" ]] && kill "$PID_A" 2>/dev/null || true
  [[ -n "${PID_B:-}" ]] && kill "$PID_B" 2>/dev/null || true
  [[ -n "${PID_C:-}" ]] && kill "$PID_C" 2>/dev/null || true
  [[ -n "${TAIL_A:-}" ]] && kill "$TAIL_A" 2>/dev/null || true
  [[ -n "${TAIL_B:-}" ]] && kill "$TAIL_B" 2>/dev/null || true
  [[ -n "${TAIL_C:-}" ]] && kill "$TAIL_C" 2>/dev/null || true

  if [ "$KEEP_LOGS" = "1" ]; then
    echo "[SCRIPT] Keeping logs in: $TMPDIR"
    echo "[SCRIPT] View with:"
    echo "  cat $OUT_A"
    echo "  cat $OUT_B"
    echo "  cat $OUT_C"
  else
    rm -rf "$TMPDIR"
  fi
}
trap cleanup EXIT

# clear old nc instances
pkill -f "nc -C ${HOST} ${PORT}" 2>/dev/null || true

mkfifo "$FIFO_A" "$FIFO_B" "$FIFO_C"

: > "$OUT_A"; : > "$OUT_B"; : > "$OUT_C"

# Tail outputs (line-buffered)
stdbuf -oL tail -n +1 -F "$OUT_A" | stdbuf -oL sed 's/^/[A] /' & TAIL_A=$!
stdbuf -oL tail -n +1 -F "$OUT_B" | stdbuf -oL sed 's/^/[B] /' & TAIL_B=$!
stdbuf -oL tail -n +1 -F "$OUT_C" | stdbuf -oL sed 's/^/[C] /' & TAIL_C=$!

# Start persistent nc clients
nc -C "$HOST" "$PORT" <"$FIFO_A" >>"$OUT_A" 2>&1 & PID_A=$!
nc -C "$HOST" "$PORT" <"$FIFO_B" >>"$OUT_B" 2>&1 & PID_B=$!
nc -C "$HOST" "$PORT" <"$FIFO_C" >>"$OUT_C" 2>&1 & PID_C=$!


# (opening for writing blocks until nc has opened read end; nc is already started above)
exec 3>"$FIFO_A"
exec 4>"$FIFO_B"
exec 5>"$FIFO_C"

sendA(){ printf "%b" "$1" >&3; }
sendB(){ printf "%b" "$1" >&4; }
sendC(){ printf "%b" "$1" >&5; }

sleep 0.4

# ---- Setup: register all ----
sendA "PASS $PASS\nNICK a\nUSER a 0 * :A\nJOIN $CHAN\n"
sleep 0.4
sendB "PASS $PASS\nNICK b\nUSER b 0 * :B\nJOIN $CHAN\n"
sleep 0.4
sendC "PASS $PASS\nNICK c\nUSER c 0 * :C\n"
sleep 0.4

echo "=== KICK tests ==="
sendB "KICK $CHAN a :try kick op\n"               # 482
sleep 0.4
sendC "KICK $CHAN b :not even there\n"            # 442
sleep 0.4
sendA "KICK $CHAN c :not in channel\n"            # 441
sleep 0.4
sendA "KICK $CHAN b :bye bye with spaces\n"       # broadcast + remove
sleep 0.4
sendB "PRIVMSG $CHAN :am i still here\n"          # 404
sleep 0.4

echo "=== INVITE +i consumption tests ==="
sendA "MODE $CHAN +i\n"
sleep 0.4
sendB "JOIN $CHAN\n"                              # 473
sleep 0.4
sendA "INVITE b $CHAN\n"                          # INVITE + 341
sleep 0.4
sendB "JOIN $CHAN\n"                              # succeeds
sleep 0.4
sendB "PART $CHAN :leaving\n"
sleep 0.4
sendB "JOIN $CHAN\n"                              # 473 again
sleep 0.4
sendA "INVITE b $CHAN\n"
sleep 0.4
sendB "JOIN $CHAN\n"                              # succeeds
sleep 0.4

echo "=== MODE corner case tests ==="
sendA "MODE $CHAN +it\n"
sleep 0.4
sendA "MODE $CHAN +kl secret 5\n"
sleep 0.4
sendA "MODE $CHAN +k\n"                           # 461
sleep 0.4
sendA "MODE $CHAN +o\n"                           # 461
sleep 0.4
sendA "MODE $CHAN -k\nMODE $CHAN -l\n"
sleep 0.4

echo "=== JOIN multi-channel + key list tests ==="
sendA "JOIN #a\nJOIN #b\nMODE #a +k keyA\nMODE #b +k keyB\n"
sleep 0.6
sendC "JOIN #a,#b keyA,keyB\n"
sleep 0.6
sendC "PART #a,#b :reset\n"
sleep 0.4
sendC "JOIN #a,#b wrongA,wrongB\n"                # expect 475s
sleep 0.6

echo "=== JOIN polish tests (whitespace + empty items + missing keys) ==="

# Empty item in channel list should just skip it (should JOIN #a and #b)
sendC "JOIN #a,,#b keyA,,keyB\n"
sleep 0.6

# Whitespace tolerance
sendC "PART #a,#b :prep\n"
sleep 0.4
sendC "JOIN   #a,#b   keyA,keyB\n"
sleep 0.6
sendC "PRIVMSG #a :hi\n"
sendC "PRIVMSG #b :hi\n"

# Missing second key (should fail #b if it has +k, succeed only if no +k)
sendC "PART #a,#b :reset3\n"
sleep 0.4
sendC "JOIN #a,#b keyA,\n"
sleep 0.6

echo "=== NOTICE tests (silent on bad targets) ==="
sendA "NOTICE b :hello via notice\n"
sleep 0.4
sendA "NOTICE $CHAN :channel notice\n"
sleep 0.4

# These should produce NO numeric errors, and probably no output at all:
sendA "NOTICE noSuchNick :should be silent\n"
sendA "NOTICE #noSuchChan :should be silent\n"
sleep 0.4

echo "=== QUIT tests ==="
# Have B quit; A should see :b!b@localhost QUIT :bye bye
sendB "QUIT :bye bye\n"
sleep 0.6

echo "=== Done ==="
sleep 5
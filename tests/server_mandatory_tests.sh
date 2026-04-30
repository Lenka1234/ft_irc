#!/usr/bin/env bash
# server_mandatory_tests.sh
# Robust to both policies:
#   A) autopromote when last op leaves
#   B) "op must hand off before leaving" (then PART is blocked until +o given)
# Also fixes QUIT test by ensuring C shares a channel with B.
#
# Usage:
#   KEEP_TMP=1 VERBOSE=1 bash ./tests/server_mandatory_tests.sh 127.0.0.1 6667 1234

set -u
set -o pipefail

HOST="${1:-127.0.0.1}"
PORT="${2:-6667}"
PASS="${3:-1234}"

TIMEOUT="${TIMEOUT:-6}"
VERBOSE="${VERBOSE:-0}"

TMPDIR="$(mktemp -d)"
CHAN="#t_mand_$((RANDOM%90000+10000))"
CHAN2="#a_$((RANDOM%90000+10000))"
CHAN3="#b_$((RANDOM%90000+10000))"

echo "[SCRIPT] TMPDIR=$TMPDIR"
echo "[SCRIPT] CHAN=$CHAN"

FIFO_A="$TMPDIR/a.in"; OUT_A="$TMPDIR/a.out"
FIFO_B="$TMPDIR/b.in"; OUT_B="$TMPDIR/b.out"
FIFO_C="$TMPDIR/c.in"; OUT_C="$TMPDIR/c.out"

cleanup() {
  [[ -n "${PID_A:-}" ]] && kill "$PID_A" 2>/dev/null || true
  [[ -n "${PID_B:-}" ]] && kill "$PID_B" 2>/dev/null || true
  [[ -n "${PID_C:-}" ]] && kill "$PID_C" 2>/dev/null || true
  exec 3>&- 4>&- 5>&- 2>/dev/null || true
  if [[ "${KEEP_TMP:-0}" == "1" ]]; then
    echo "[SCRIPT] keeping TMPDIR=$TMPDIR"
  else
    rm -rf "$TMPDIR"
  fi
}
trap cleanup EXIT

mkfifo "$FIFO_A" "$FIFO_B" "$FIFO_C"
: >"$OUT_A"; : >"$OUT_B"; : >"$OUT_C"

# Keep FIFOs open so nc stdin never hits EOF.
exec 3<>"$FIFO_A"
exec 4<>"$FIFO_B"
exec 5<>"$FIFO_C"

sendA(){ printf "%b" "$1" >&3; }
sendB(){ printf "%b" "$1" >&4; }
sendC(){ printf "%b" "$1" >&5; }

nc -C "$HOST" "$PORT" <"$FIFO_A" >>"$OUT_A" 2>&1 & PID_A=$!
nc -C "$HOST" "$PORT" <"$FIFO_B" >>"$OUT_B" 2>&1 & PID_B=$!
nc -C "$HOST" "$PORT" <"$FIFO_C" >>"$OUT_C" 2>&1 & PID_C=$!

mark() { wc -l <"$1" | tr -d ' '; }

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
      if [[ "$VERBOSE" == "1" ]]; then
        echo "---- tail $(basename "$file") ----"
        tail -n 120 "$file" || true
        echo "-------------------------"
      fi
      return 1
    fi
    sleep 0.10
  done
}

has_since() {
  local file="$1" since="$2" pat="$3"
  tail -n "+$((since+1))" "$file" | grep -aEq "$pat"
}

expect_absent_since() {
  local file="$1" since="$2" pat="$3" label="$4" timeout="${5:-2}"
  local start now
  start="$(date +%s)"
  while true; do
    if tail -n "+$((since+1))" "$file" | grep -aEq "$pat"; then
      echo "[FAIL] $label"
      echo "       (unexpected pattern: $pat)"
      if [[ "$VERBOSE" == "1" ]]; then
        echo "---- tail $(basename "$file") ----"
        tail -n 120 "$file" || true
        echo "-------------------------"
      fi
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

sleep 0.3

echo "[TEST] Register A and create $CHAN"
mA="$(mark "$OUT_A")"
sendA "PASS $PASS\nNICK a\nUSER a 0 * :A\nJOIN $CHAN\n"
check expect_since "$OUT_A" "$mA" ":ircserv 001 a" "A registered"
check expect_since "$OUT_A" "$mA" "JOIN $CHAN" "A joined $CHAN"
check expect_since "$OUT_A" "$mA" "353 a = $CHAN :.*@a" "A is operator in NAMES (has @a)" 8

echo "[TEST] Register B and join $CHAN"
mB="$(mark "$OUT_B")"
sendB "PASS $PASS\nNICK b\nUSER b 0 * :B\nJOIN $CHAN\n"
check expect_since "$OUT_B" "$mB" ":ircserv 001 b" "B registered"
check expect_since "$OUT_B" "$mB" "JOIN $CHAN" "B joined $CHAN"

echo "[TEST] Register C (no join yet)"
mC="$(mark "$OUT_C")"
sendC "PASS $PASS\nNICK c\nUSER c 0 * :C\n"
check expect_since "$OUT_C" "$mC" ":ircserv 001 c" "C registered"

echo "[TEST] KICK permission + errors"
mB="$(mark "$OUT_B")"
sendB "KICK $CHAN a :try kick\n"
check expect_since "$OUT_B" "$mB" ":ircserv 482 b $CHAN" "B cannot KICK (482)"

mC="$(mark "$OUT_C")"
sendC "KICK $CHAN b :not on chan\n"
check expect_since "$OUT_C" "$mC" ":ircserv 442 c $CHAN" "C not on channel (442)"

mA="$(mark "$OUT_A")"
sendA "KICK $CHAN c :not in channel\n"
check expect_since "$OUT_A" "$mA" ":ircserv 441 a c $CHAN" "A cannot kick non-member (441)"

echo "[TEST] INVITE +i consumption"
mA="$(mark "$OUT_A")"
sendA "MODE $CHAN +i\n"
check expect_since "$OUT_A" "$mA" "MODE $CHAN \\+i" "A set +i (broadcast)" 8

mB="$(mark "$OUT_B")"
sendB "PART $CHAN :leaving\n"
check expect_since "$OUT_B" "$mB" ":b!b@localhost PART $CHAN" "B parted"

mB="$(mark "$OUT_B")"
sendB "JOIN $CHAN\n"
check expect_since "$OUT_B" "$mB" ":ircserv 473 b $CHAN" "B blocked by +i (473)"

mA="$(mark "$OUT_A")"
mB="$(mark "$OUT_B")"
sendA "INVITE b $CHAN\n"
check expect_since "$OUT_A" "$mA" ":ircserv 341 a b $CHAN" "A got 341 inviting b" 10
check expect_since "$OUT_B" "$mB" " INVITE b $CHAN" "B received INVITE" 12

mB="$(mark "$OUT_B")"
sendB "JOIN $CHAN\n"
check expect_since "$OUT_B" "$mB" "JOIN $CHAN" "B joined after INVITE" 10

# Turn off +i so C can join the main channel for later QUIT visibility.
mA="$(mark "$OUT_A")"
sendA "MODE $CHAN -i\n"
# Some implementations broadcast -i; not required.
sleep 0.2

mC="$(mark "$OUT_C")"
sendC "JOIN $CHAN\n"
check expect_since "$OUT_C" "$mC" "JOIN $CHAN" "C joined $CHAN (for QUIT visibility)" 10

echo "[TEST] NOTICE silent on bad targets"
mA="$(mark "$OUT_A")"
sendA "NOTICE noSuchNick :hello\n"
check expect_absent_since "$OUT_A" "$mA" ":ircserv 401 a" "NOTICE to bad nick produced no 401" 2

echo "[TEST] JOIN multi-channel + keys"
mA="$(mark "$OUT_A")"
sendA "JOIN $CHAN2\nJOIN $CHAN3\nMODE $CHAN2 +k keyA\nMODE $CHAN3 +k keyB\n"
check expect_since "$OUT_A" "$mA" "JOIN $CHAN2" "A joined $CHAN2" 8
check expect_since "$OUT_A" "$mA" "JOIN $CHAN3" "A joined $CHAN3" 8

mC="$(mark "$OUT_C")"
sendC "JOIN $CHAN2,$CHAN3 keyA,keyB\n"
check expect_since "$OUT_C" "$mC" "JOIN $CHAN2" "C joined $CHAN2 with key" 8
check expect_since "$OUT_C" "$mC" "JOIN $CHAN3" "C joined $CHAN3 with key" 8

mC="$(mark "$OUT_C")"
sendC "PART $CHAN2,$CHAN3 :reset\nJOIN $CHAN2,$CHAN3 wrongA,wrongB\n"
check expect_since "$OUT_C" "$mC" ":ircserv 475 c $CHAN2" "C blocked by +k on $CHAN2 (475)" 8
check expect_since "$OUT_C" "$mC" ":ircserv 475 c $CHAN3" "C blocked by +k on $CHAN3 (475)" 8

echo "[TEST] PART op handoff / autopromote"
# Try to PART as A.
# If your policy requires handoff first, A will remain and we will +o b then PART again.

mB1="$(mark "$OUT_B")"
mA1="$(mark "$OUT_A")"
sendA "PART $CHAN :bye\n"

# Wait briefly then branch
sleep 0.6

if has_since "$OUT_B" "$mB1" " PART $CHAN"; then
  echo "[PASS] B saw A PART"
  # Now B should be op (autopromote / already op transferred)
  mB2="$(mark "$OUT_B")"
  sendB "NAMES $CHAN\n"
  check expect_since "$OUT_B" "$mB2" "353 b = $CHAN :.*@b" "B is operator after A leaves" 10
else
  echo "[INFO] A did not leave on first PART (likely requires explicit handoff)."
  # Give op to b, then PART again.
  mB2="$(mark "$OUT_B")"
  sendA "MODE $CHAN +o b\n"
  # broadcast MODE is optional; accept either MODE line OR @b in NAMES.
  sleep 0.5

  mB3="$(mark "$OUT_B")"
  sendB "NAMES $CHAN\n"
  check expect_since "$OUT_B" "$mB3" "353 b = $CHAN :.*@b" "B is operator after explicit +o" 10

  mB4="$(mark "$OUT_B")"
  sendA "PART $CHAN :bye\n"
  check expect_since "$OUT_B" "$mB4" " PART $CHAN" "B saw A PART after handoff" 10
fi

echo "[TEST] QUIT broadcast visibility (C shares $CHAN with B)"
# B quits; A may or may not still be in channel, but C must see it.
mCq="$(mark "$OUT_C")"
sendB "QUIT :bye bye\n"
check expect_since "$OUT_C" "$mCq" "QUIT :bye bye" "C saw B QUIT" 12

echo "=== SUMMARY ==="
echo "Failed: $failures"
if (( failures == 0 )); then
  echo "All server mandatory tests passed."
  exit 0
else
  echo "Some server tests failed. TMPDIR=$TMPDIR"
  exit 1
fi

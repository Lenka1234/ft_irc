#!/usr/bin/env bash
set -euo pipefail

PORT="${1:-6667}"
PASS="${2:-mypassword}"
HOST="${3:-127.0.0.1}"
# Use a channel that the bot will NOT auto-join by default.
CHAN_MAIN="${4:-#t_cmd_${$}}"

TMPDIR=$(mktemp -d)
echo "[SCRIPT] TMPDIR=$TMPDIR"

mkfifo "$TMPDIR/A.in" "$TMPDIR/B.in" "$TMPDIR/C.in"

# netcat flags
NC_ARGS=(-C)
if nc -h 2>&1 | grep -q -- " -q "; then
  NC_ARGS+=(-q 1)
elif nc -h 2>&1 | grep -q -- " -N"; then
  NC_ARGS+=(-N)
fi

nc "${NC_ARGS[@]}" "$HOST" "$PORT" <"$TMPDIR/A.in" >"$TMPDIR/A.out" 2>&1 & PID_A=$!
nc "${NC_ARGS[@]}" "$HOST" "$PORT" <"$TMPDIR/B.in" >"$TMPDIR/B.out" 2>&1 & PID_B=$!
nc "${NC_ARGS[@]}" "$HOST" "$PORT" <"$TMPDIR/C.in" >"$TMPDIR/C.out" 2>&1 & PID_C=$!

cleanup(){
  set +e
  kill "$PID_A" "$PID_B" "$PID_C" 2>/dev/null
  rm -rf "$TMPDIR"
}
trap cleanup EXIT

send(){
  local who="$1"; shift
  printf "%s\r\n" "$*" >"$TMPDIR/${who}.in"
}

expect(){
  local who="$1"; shift
  local re="$1"; shift
  local file="$TMPDIR/${who}.out"
  local t=0
  while [ $t -lt 60 ]; do
    if grep -qE "$re" "$file"; then
      return 0
    fi
    sleep 0.1
    t=$((t+1))
  done
  echo "[FAIL] expected in $who: $re"
  echo "---- tail $who ----"
  tail -n 40 "$file" || true
  echo "--------------"
  return 1
}

# ---------- bootstrap ----------
send A "PASS $PASS"
send A "NICK a"
send A "USER a 0 * :A"
expect A ":ircserv 001 a"

send A "JOIN $CHAN_MAIN"
expect A "JOIN $CHAN_MAIN"
expect A ":ircserv 353 a = $CHAN_MAIN"
expect A ":ircserv 366 a $CHAN_MAIN"

send B "PASS $PASS"
send B "NICK b"
send B "USER b 0 * :B"
expect B ":ircserv 001 b"

send B "JOIN $CHAN_MAIN"
expect B "JOIN $CHAN_MAIN"
expect B ":ircserv 353 b = $CHAN_MAIN"
expect B ":ircserv 366 b $CHAN_MAIN"
expect A ":b!b@localhost JOIN $CHAN_MAIN"

send C "PASS $PASS"
send C "NICK c"
send C "USER c 0 * :C"
expect C ":ircserv 001 c"

# ---------- KICK tests ----------
echo "=== KICK tests ==="
# non-op B kick
send B "KICK $CHAN_MAIN a :try kick op"
expect B ":ircserv 482 b $CHAN_MAIN"
# not-on-channel C kick
send C "KICK $CHAN_MAIN b :not even there"
expect C ":ircserv 442 c $CHAN_MAIN"
# kick target not in channel
send A "KICK $CHAN_MAIN c :not in channel"
expect A ":ircserv 441 a c $CHAN_MAIN"
# valid kick
send A "KICK $CHAN_MAIN b :bye bye with spaces"
expect A ":a!a@localhost KICK $CHAN_MAIN b"
expect B ":a!a@localhost KICK $CHAN_MAIN b"
# kicked user cannot talk
send B "PRIVMSG $CHAN_MAIN :am i still here"
expect B ":ircserv 404 b $CHAN_MAIN"

# ---------- INVITE +i consumption tests ----------
echo "=== INVITE +i consumption tests ==="
send A "MODE $CHAN_MAIN +i"
expect A ":a!a@localhost MODE $CHAN_MAIN \+i"
# B cannot rejoin
send B "JOIN $CHAN_MAIN"
expect B ":ircserv 473 b $CHAN_MAIN"
# invite B
send A "INVITE b $CHAN_MAIN"
expect A ":ircserv 341 a b $CHAN_MAIN"
expect B ":a!a@localhost INVITE b $CHAN_MAIN"
# B joins after invite
send B "JOIN $CHAN_MAIN"
expect B ":b!b@localhost JOIN $CHAN_MAIN"
expect A ":b!b@localhost JOIN $CHAN_MAIN"
# B parts
send B "PART $CHAN_MAIN :leaving"
expect B ":b!b@localhost PART $CHAN_MAIN"
expect A ":b!b@localhost PART $CHAN_MAIN"
# B cannot rejoin until re-invited
send B "JOIN $CHAN_MAIN"
expect B ":ircserv 473 b $CHAN_MAIN"
# invite again
send A "INVITE b $CHAN_MAIN"
expect A ":ircserv 341 a b $CHAN_MAIN"
expect B ":a!a@localhost INVITE b $CHAN_MAIN"
# join again
send B "JOIN $CHAN_MAIN"
expect B ":b!b@localhost JOIN $CHAN_MAIN"
expect A ":b!b@localhost JOIN $CHAN_MAIN"

# ---------- MODE corner case tests ----------
echo "=== MODE corner case tests ==="
# combined mode no params needed
send B "MODE $CHAN_MAIN +it"
expect A ":b!b@localhost MODE $CHAN_MAIN \+it"
# +kl with params
send A "MODE $CHAN_MAIN +kl secret 5"
expect B ":a!a@localhost MODE $CHAN_MAIN \+kl secret 5"
# not enough params
send A "MODE $CHAN_MAIN +k"
expect A ":ircserv 461 a MODE :Not enough parameters"
# +o missing param
send A "MODE $CHAN_MAIN +o"
expect A ":ircserv 461 a MODE :Not enough parameters"
# -k/-l no params
send B "MODE $CHAN_MAIN -k"
send B "MODE $CHAN_MAIN -l"
expect A ":b!b@localhost MODE $CHAN_MAIN -k"
expect A ":b!b@localhost MODE $CHAN_MAIN -l"

# ---------- JOIN multi-channel + key list tests ----------
echo "=== JOIN multi-channel + key list tests ==="
CHAN_A="#a_${$}"; CHAN_B="#b_${$}"
send A "JOIN $CHAN_A"
expect A ":ircserv 353 a = $CHAN_A"
expect A ":ircserv 366 a $CHAN_A"

send A "JOIN $CHAN_B"
expect A ":ircserv 353 a = $CHAN_B"
expect A ":ircserv 366 a $CHAN_B"

send A "MODE $CHAN_A +k keyA"
expect A ":a!a@localhost MODE $CHAN_A \+k keyA"

send A "MODE $CHAN_B +k keyB"
expect A ":a!a@localhost MODE $CHAN_B \+k keyB"

# C tries join with good keys
send C "JOIN $CHAN_A,$CHAN_B keyA,keyB"
expect C ":c!c@localhost JOIN $CHAN_A"
expect C ":c!c@localhost JOIN $CHAN_B"

# cleanup
send C "PART $CHAN_A,$CHAN_B :reset"
expect A ":c!c@localhost PART $CHAN_A"
expect A ":c!c@localhost PART $CHAN_B"

# join with wrong keys
send C "JOIN $CHAN_A,$CHAN_B wrongA,wrongB"
expect C ":ircserv 475 c $CHAN_A"
expect C ":ircserv 475 c $CHAN_B"

# ---------- JOIN polish tests ----------
echo "=== JOIN polish tests (whitespace + empty items + missing keys) ==="
# JOIN #a,,#b keyA,,keyB should join #a and #b
send C "JOIN $CHAN_A,,${CHAN_B} keyA,,keyB"
expect C ":c!c@localhost JOIN $CHAN_A"
expect C ":c!c@localhost JOIN $CHAN_B"
# PART cleanup
send C "PART $CHAN_A,$CHAN_B :prep"
expect A ":c!c@localhost PART $CHAN_A"
expect A ":c!c@localhost PART $CHAN_B"

# whitespace tolerant join
send C "JOIN   $CHAN_A,   $CHAN_B   keyA,   keyB"
expect C ":c!c@localhost JOIN $CHAN_A"
expect C ":c!c@localhost JOIN $CHAN_B"

# PRIVMSG requires membership
send C "PRIVMSG $CHAN_A :hi"
expect C ":ircserv 404 c $CHAN_A"

# cleanup
send C "PART $CHAN_A,$CHAN_B :reset3"

# missing key for second channel
send C "JOIN $CHAN_A,$CHAN_B keyA,"
expect C ":c!c@localhost JOIN $CHAN_A"
expect C ":ircserv 475 c $CHAN_B"

# ---------- NOTICE tests ----------
echo "=== NOTICE tests (silent on bad targets) ==="
send A "NOTICE b :hello via notice"
expect B ":a!a@localhost NOTICE b"
# channel notice
send A "NOTICE ${CHAN_MAIN} :channel notice"
expect B ":a!a@localhost NOTICE ${CHAN_MAIN}"
# bad targets should be silent (no numerics)
send A "NOTICE noSuchNick :should be silent"
send A "NOTICE #noSuchChan :should be silent"
# give it a moment and ensure no 401/403 for NOTICE
sleep 0.3
if grep -qE ":ircserv 401 a|:ircserv 403 a" "$TMPDIR/A.out"; then
  echo "[FAIL] NOTICE produced error numerics"; exit 1
fi

# ---------- Operator reassignment tests ----------
echo "=== OP reassignment tests (PART/QUIT) ==="
OPCHAN="#op_${$}"
# A creates OPCHAN, B joins (B not op)
send A "JOIN $OPCHAN"
send B "JOIN $OPCHAN"
expect B ":ircserv 353 b = $OPCHAN" 
# sanity: @a present, @b absent
send B "NAMES $OPCHAN"
expect B " 353 b = $OPCHAN :.*@a"
if grep -qE " 353 b = $OPCHAN :.*@b" "$TMPDIR/B.out"; then
  echo "[FAIL] B unexpectedly operator before reassignment"; exit 1
fi

# A QUIT, server should ensure someone is op (auto-promote) so B becomes @b
send A "QUIT :bye"
expect B ":a!a@localhost QUIT :bye"
# request NAMES and look for @b
send B "NAMES $OPCHAN"
expect B " 353 b = $OPCHAN :.*@b"

# PART reassignment (B op leaves -> C becomes op)
OPCHAN2="#op2_${$}"
send B "JOIN $OPCHAN2"
expect B " 353 b = $OPCHAN2 :.*@b"
send C "JOIN $OPCHAN2"
expect C " 353 c = $OPCHAN2" 
# B PART should trigger promotion of C if no ops remain
send B "PART $OPCHAN2 :bye"
expect C ":b!b@localhost PART $OPCHAN2"
# request NAMES and expect @c
send C "NAMES $OPCHAN2"
expect C " 353 c = $OPCHAN2 :.*@c"

# ---------- QUIT tests ----------
echo "=== QUIT tests ==="
# C quits and B should see it
send C "QUIT :bye bye"
expect B ":c!c@localhost QUIT :bye bye"

echo "=== Done ==="

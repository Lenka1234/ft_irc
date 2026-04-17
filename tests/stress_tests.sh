#!/usr/bin/env bash
set -u
set -o pipefail

HOST="${1:-127.0.0.1}"
PORT="${2:-6667}"
PASS="${3:-mypassword}"

PASSN=0
FAILN=0

say() { printf '%s\n' "$*"; }

# ----- detect nc quit flag (-q or -N) -----
NC_QUIT=()
if nc -h 2>&1 | grep -q -- " -q "; then
  # OpenBSD netcat: quit after EOF + delay
  NC_QUIT=(-q 1)
elif nc -h 2>&1 | grep -q -- " -N"; then
  # Some netcat builds: close socket on stdin EOF
  NC_QUIT=(-N)
fi

HAVE_TIMEOUT=0
command -v timeout >/dev/null 2>&1 && HAVE_TIMEOUT=1

run_nc() {
  # Reads stdin, prints server output. Ensures nc eventually exits.
  if [ "$HAVE_TIMEOUT" -eq 1 ]; then
    timeout 8s nc -C "${NC_QUIT[@]}" "$HOST" "$PORT" 2>/dev/null || true
  else
    nc -C "${NC_QUIT[@]}" "$HOST" "$PORT" 2>/dev/null || true
  fi
}

need() { echo "$1" | grep -qE "$2"; }
count_matches() { echo "$1" | grep -E "$2" | wc -l | tr -d ' '; }

report() {
  # $1 name, $2 ok(0/1), $3 note
  if [ "$2" -eq 0 ]; then
    PASSN=$((PASSN+1)); say "[PASS] $1 — $3"
  else
    FAILN=$((FAILN+1)); say "[FAIL] $1 — $3"
  fi
}

healthcheck() {
  local nick="hc$RANDOM"
  local out
  out="$(printf "PASS %s\nNICK %s\nUSER %s 0 * :%s\n" "$PASS" "$nick" "$nick" "$nick" | run_nc)"
  echo "$out" | grep -q " 001 $nick "
}

# fail fast if server down
if ! healthcheck; then
  say "[FATAL] Server not responding on $HOST:$PORT (or wrong password)."
  exit 1
fi

# -------- 1) rapid-fire 100+ commands --------
say "=== 1) Rapid-fire ==="
out1="$(python3 - <<PY | run_nc
print("PASS $PASS")
print("NICK spammer")
print("USER spammer 0 * :Spammer")
for i in range(200):
    print(f"PING token{i}")
PY
)"
pongs="$(count_matches "$out1" "^PONG :token[0-9]+")"
if [ "$pongs" -ge 180 ] && healthcheck; then
  report "Rapid-fire (200 PING burst)" 0 "Got $pongs PONGs (>=180) and server still alive"
else
  report "Rapid-fire (200 PING burst)" 1 "Got $pongs PONGs; check poll/write queue/framing"
fi

# -------- 2) malformed lines --------
say "=== 2) Malformed lines ==="
out2="$(printf "PASS %s\nNICK bad\nUSER bad 0 * :Bad\nJOIN #t\nMODE\nMODE #t +k\nMODE #t +o\nTOPIC\nINVITE\nINVITE x\nKICK\nPRIVMSG\nPRIVMSG #t\nNOTICE\nNOTICE noSuchNick :silent\n" "$PASS" | run_nc)"

ok2=0
need "$out2" " 461 bad MODE :Not enough parameters" || ok2=1
need "$out2" " 461 bad TOPIC :Not enough parameters" || ok2=1
need "$out2" " 461 bad INVITE :Not enough parameters" || ok2=1
need "$out2" " 461 bad KICK :Not enough parameters" || ok2=1
need "$out2" " 461 bad PRIVMSG :Not enough parameters" || ok2=1

# NOTICE should be silent: do not emit 401/403/404 for NOTICE bad targets
if echo "$out2" | grep -qE " 401 bad | 403 bad | 404 bad "; then ok2=1; fi
healthcheck || ok2=1

if [ "$ok2" -eq 0 ]; then
  report "Malformed args (MODE/TOPIC/INVITE/KICK/PRIVMSG)" 0 "Correct 461s; NOTICE stayed silent; server alive"
else
  report "Malformed args (MODE/TOPIC/INVITE/KICK/PRIVMSG)" 1 "Missing expected 461 or NOTICE produced errors"
fi

# -------- 3) random whitespace (valid forms) --------
say "=== 3) Whitespace tolerance ==="
out3="$(printf "PASS %s\nNICK white\nUSER white 0 * :White\nJOIN #t\nMODE    #t     +i\nTOPIC   #t   :spaced topic\nPRIVMSG    #t   :hello   spaced\n" "$PASS" | run_nc)"

ok3=0
need "$out3" " MODE #t \\+i" || ok3=1
need "$out3" " TOPIC #t :spaced topic" || ok3=1
healthcheck || ok3=1

if [ "$ok3" -eq 0 ]; then
  report "Whitespace (MODE/TOPIC valid spacing)" 0 "Saw MODE+TOPIC broadcasts and server alive"
else
  report "Whitespace (MODE/TOPIC valid spacing)" 1 "Missing expected broadcast lines or server unhealthy"
fi

# -------- 4) multiple commands in one TCP send --------
say "=== 4) Block send ==="
out4="$(printf "PASS %s\nNICK block\nUSER block 0 * :Block\nJOIN #t\nPING blocky\n" "$PASS" | run_nc)"

ok4=0
need "$out4" " 001 block " || ok4=1
need "$out4" " JOIN #t" || ok4=1
need "$out4" "^PONG :blocky" || ok4=1
healthcheck || ok4=1

if [ "$ok4" -eq 0 ]; then
  report "Block send (PASS+NICK+USER+JOIN+PING)" 0 "Registered, joined, PONG received"
else
  report "Block send (PASS+NICK+USER+JOIN+PING)" 1 "Missing 001/JOIN/PONG or server unhealthy"
fi

# -------- 5) long messages / MAX_INBUF sanity --------
say "=== 5) Long line + recovery ==="
out5="$(python3 - <<PY | run_nc
print("PASS $PASS")
print("NICK longy")
print("USER longy 0 * :Longy")
print("JOIN #t")
print("PRIVMSG #t :" + ("A"*70000))
print("PING afterlong")
PY
)"

ok5=0
need "$out5" "^PONG :afterlong" || ok5=1
healthcheck || ok5=1

if [ "$ok5" -eq 0 ]; then
  report "Long line (70k) + PING" 0 "Server responded after large input and stayed alive"
else
  report "Long line (70k) + PING" 1 "No PONG afterlong or server unhealthy (check MAX_INBUF handling)"
fi

say "=== SUMMARY ==="
say "Passed: $PASSN"
say "Failed: $FAILN"
if [ "$FAILN" -eq 0 ]; then
  say "All abuse tests passed. Your server is harder to bully than a cactus."
  exit 0
else
  say "Some abuse tests failed. Re-run with IRC_DEBUG enabled and inspect logs."
  exit 1
fi
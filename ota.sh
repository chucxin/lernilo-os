#!/bin/bash
# Wireless update for Lernilo OS: compiles the firmware and sends it to the device over WiFi.
# (Apps are installed with ./app.sh; they don't need a firmware update.)
#   ./ota.sh            compile + upload
#   ./ota.sh --no-build upload the last build
# The update key is shown on the device in Settings. The first run asks for it
# and keeps it in ~/.lernilo-ota-key. Device address: $LERNILO_URL (default http://lernilo.local).
set -euo pipefail
cd "$(dirname "$0")"

URL="${LERNILO_URL:-http://lernilo.local}"
KEYFILE="$HOME/.lernilo-ota-key"
BUILD="${LERNILO_BUILD:-$HOME/.cache/lernilo-build}"

if [ ! -s "$KEYFILE" ]; then
  read -r -p "Update key (Settings on the device): " KEY
  printf '%s' "$KEY" > "$KEYFILE"
  chmod 600 "$KEYFILE"
fi
KEY="$(cat "$KEYFILE")"

if [ "${1:-}" != "--no-build" ]; then
  echo "[1/3] Compiling (this takes a minute or two)..."
  SECONDS=0
  mkdir -p "$BUILD"
  LOG="$BUILD/compile.log"
  if ! arduino-cli compile -b m5stack:esp32:m5stack_papers3 --build-path "$BUILD" lernilo-os > "$LOG" 2>&1; then
    grep -E "error" "$LOG" | head -20
    echo "Compile failed. Full output: $LOG"
    exit 1
  fi
  grep -E "Sketch uses" "$LOG" | sed 's/^/      /' || true
  echo "      compiled in ${SECONDS}s"
fi
BIN="$BUILD/lernilo-os.ino.bin"
[ -f "$BIN" ] || { echo "No firmware at $BIN"; exit 1; }

echo "[2/3] Looking for the device at $URL ..."
curl -sS --max-time 10 -o /dev/null "$URL/api/settings" 2>/dev/null || {
  echo "Couldn't reach the device. Is it awake (touch the screen) and on WiFi?"; exit 1; }

# Looking up a .local name takes seconds per request, so do it once.
IP="$(curl -4 -s -o /dev/null --max-time 15 -w '%{remote_ip}' "$URL/api/settings" || true)"
[ -n "$IP" ] && URL="http://$IP"

echo "[3/3] Sending $(du -h "$BIN" | cut -f1 | tr -d ' ') of firmware (the device shows that it is updating)"
SECONDS=0
# The progress bar goes to stderr, so it shows while the reply is captured.
REPLY="$(curl -S --progress-bar --max-time 180 -w '\n%{http_code}' -F "firmware=@$BIN" "$URL/api/update?key=$KEY")" || {
  echo "The upload was interrupted. Wake the device and run: ./ota.sh --no-build"; exit 1; }
echo "      sent in ${SECONDS}s"
CODE="${REPLY##*$'\n'}"
BODY="${REPLY%$'\n'*}"
case "$CODE" in
  200) echo "Sent. The device is restarting with the new firmware..." ;;
  403) echo "Wrong key. Check Settings on the device, then run: rm $KEYFILE"; exit 1 ;;
  *)   echo "Update failed ($CODE): $BODY"; exit 1 ;;
esac

# After the restart: check the version, and send the big fonts if the device doesn't have them.
INFO=""
for _ in $(seq 1 25); do
  sleep 2
  INFO="$(curl -s --max-time 3 "$URL/api/settings" || true)"
  [ -n "$INFO" ] && break
done
[ -n "$INFO" ] || { echo "The device hasn't come back on WiFi yet. Look at its screen."; exit 1; }
echo "      now running: $(sed -n 's/^version=//p' <<< "$INFO")"
case "$(sed -n 's/^fonts=//p' <<< "$INFO")" in
  ok) ;;
  blank|old)
    echo "Sending the fonts (1.5 MB, only needed when they change)"
    curl -sS --max-time 180 -F "file=@assets/fonts.bin" "$URL/api/fonts?key=$KEY" || exit 1
    echo ;;
  *) echo "The fonts are missing and their flash area holds something else, so they were not sent."; exit 1 ;;
esac
echo "Done."

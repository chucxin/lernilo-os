#!/bin/bash
# Installs apps on the device over WiFi and shows what they print.
#   ./app.sh install <name>...   send apps/<name>/ to the device
#   ./app.sh run <name>          install, open it, and show its output (Ctrl-C to stop)
#   ./app.sh new <name>          make apps/<name>/ from a small example
#   ./app.sh list                apps on the device
#   ./app.sh log                 output and errors
#   ./app.sh shot [file.png]     save a picture of the screen
#   ./app.sh tap <x> <y> [x2 y2] tap, or swipe from x,y to x2,y2
#   ./app.sh remove <name>       remove an app and its data from the device
# Device address: $LERNILO_URL (default http://lernilo.local). The key is shown in Settings.
set -euo pipefail
FROM="$PWD"
cd "$(dirname "$0")"
URL="${LERNILO_URL:-http://lernilo.local}"
KEYFILE="$HOME/.lernilo-ota-key"
usage() { sed -n '3,11p' "$0" | sed 's/^# *//'; exit 1; }
CMD="${1:-}"; [ $# -gt 0 ] && shift || usage

if [ "$CMD" = new ]; then
  N="${1:-}"
  [[ "$N" =~ ^[a-z0-9-]{1,32}$ ]] || { echo "The name may only have a-z, 0-9 and -"; exit 1; }
  [ -e "apps/$N" ] && { echo "apps/$N already exists"; exit 1; }
  mkdir -p "apps/$N"
  printf 'name=%s\nversion=1.0\n' "$N" > "apps/$N/app.txt"
  cat > "apps/$N/main.lua" <<'LUA'
local app = {}
local count = store.get("count", 0)

function app.draw()
  ui.title("My app")
  gfx.text(count, gfx.W / 2, 400, { size = 6, align = "center", valign = "middle" })
  ui.button(60, 600, gfx.W - 120, 110, "Add one", { size = 2, filled = true }, function()
    count = count + 1
    store.set("count", count)
    ui.redraw()
  end)
end

return app
LUA
  echo "Made apps/$N. Try it: ./app.sh run $N"
  exit 0
fi

if [ ! -s "$KEYFILE" ]; then
  read -r -p "Key (Settings on the device): " KEY
  (umask 077; printf '%s' "$KEY" > "$KEYFILE")
fi
KEY="$(cat "$KEYFILE")"

# Looking up a .local name takes seconds per request, so do it once.
HOST="${URL#http://}"; HOST="${HOST%%/*}"
if [[ "$HOST" == *.local ]]; then
  IP="$(curl -4 -s -o /dev/null --max-time 15 -w '%{remote_ip}' "$URL/api/apps" || true)"
  [ -n "$IP" ] || { echo "Couldn't reach the device. Is it awake (touch the screen) and on WiFi?"; exit 1; }
  URL="http://$IP"
fi

call() {  # call <method> <path?args> [curl options]: prints the reply, fails on an error
  local m="$1" p="$2" out code; shift 2
  out="$(curl -sS --max-time 60 -X "$m" -w '\n%{http_code}' "$@" "$URL$p")" || { echo "The device didn't answer." >&2; return 1; }
  code="${out##*$'\n'}"
  printf '%s\n' "${out%$'\n'*}"
  [ "$code" = 200 ]
}

install() {
  local n="$1" f files=()
  [ -f "apps/$n/main.lua" ] || { echo "No apps/$n/main.lua"; exit 1; }
  while IFS= read -r f; do files+=("${f#./}"); done < <(cd "apps/$n" && find . -type f ! -path './data/*' ! -name '.*' | sort)
  for f in "${files[@]}"; do
    call POST "/api/apps/file?key=$KEY&app=$n&path=$f" -F "file=@apps/$n/$f" > /tmp/lernilo-app.$$ || { cat /tmp/lernilo-app.$$; rm -f /tmp/lernilo-app.$$; exit 1; }
  done
  rm -f /tmp/lernilo-app.$$
  printf '%s\n' "${files[@]}" | call POST "/api/apps/finish?key=$KEY&app=$n" -H 'Content-Type: text/plain' --data-binary @- > /dev/null
  echo "Installed $n (${#files[@]} files)"
}

case "$CMD" in
  install) [ $# -gt 0 ] || usage; for n in "$@"; do install "$n"; done ;;
  run)
    [ $# -eq 1 ] || usage
    install "$1"
    call GET "/api/log?key=$KEY&clear=1" > /dev/null
    call POST "/api/apps/open?key=$KEY&app=$1" -d '' || exit 1
    echo "Running. Output:"
    while sleep 2; do call GET "/api/log?key=$KEY&clear=1" | sed '/^$/d' || true; done ;;
  list) call GET /api/apps ;;
  log) call GET "/api/log?key=$KEY&status=1" ;;
  open) call POST "/api/apps/open?key=$KEY&app=$1" -d '' ;;
  tap) call POST "/api/touch?key=$KEY&x=$1&y=$2${3:+&x2=$3}${4:+&y2=$4}" -d '' > /dev/null ;;
  shot)
    OUT="${1:-screen.png}"; [[ "$OUT" == /* ]] || OUT="$FROM/$OUT"
    T="$(mktemp)"
    curl -sSf --max-time 30 -o "$T" "$URL/api/screen?key=$KEY"
    python3 - "$T" "$OUT" <<'PY'
import struct, sys, zlib
b = open(sys.argv[1], 'rb').read(); h = b.split(b'\n', 3); w, n = map(int, h[1].split()); d = h[3]
raw = b''.join(b'\0' + d[y * w:(y + 1) * w] for y in range(n))
chunk = lambda t, x: struct.pack('>I', len(x)) + t + x + struct.pack('>I', zlib.crc32(t + x))
open(sys.argv[2], 'wb').write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, n, 8, 0, 0, 0, 0)) + chunk(b'IDAT', zlib.compress(raw)) + chunk(b'IEND', b''))
PY
    rm -f "$T"; echo "Saved $OUT" ;;
  remove)
    [ $# -eq 1 ] || usage
    read -r -p "Remove $1 and everything it saved from the device? (y/n) " A
    [ "$A" = y ] && call POST "/api/apps/remove?key=$KEY&app=$1" -d '' ;;
  *) usage ;;
esac

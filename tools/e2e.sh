#!/usr/bin/env bash
# End-to-end test: host simulator <-> claude_bridge.py --mock over TCP, saves screenshots.
#   tools/e2e.sh [outdir]      (needs calc/host/cpchat_sim built; Pillow optional for PNGs)
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
OUT=${1:-$ROOT/screenshots}
PORT=${PORT:-7878}
mkdir -p "$OUT"
python3 "$ROOT/bridge/claude_bridge.py" --transport tcp --tcp-port "$PORT" --mock --mock-delay 0.02 > "$OUT/bridge.log" 2>&1 &
BRIDGE=$!
trap 'kill $BRIDGE 2>/dev/null || true' EXIT
sleep 0.5
"$ROOT/calc/host/cpchat_sim" "$ROOT/tools/e2e_script.txt" "$PORT" "$OUT"
grep -q 'you   > Hello Claude! What is 2+2?' "$OUT/bridge.log"
grep -q 'you   > x^2 + 3x = 10, solve it' "$OUT/bridge.log"
grep -q 'model changed to claude-sonnet-5-5' "$OUT/bridge.log"
if python3 -c 'import PIL' 2>/dev/null; then
  python3 - "$OUT" <<'PY'
import glob, os, sys
from PIL import Image
for p in sorted(glob.glob(os.path.join(sys.argv[1], "*.ppm"))):
    Image.open(p).save(p[:-4] + ".png"); os.remove(p)
PY
fi
echo "e2e ok, screenshots in $OUT"

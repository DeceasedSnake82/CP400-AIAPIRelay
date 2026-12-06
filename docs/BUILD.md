# Building

CI (`.github/workflows/build.yml`) builds everything on each push. Download `claude-chat-cp400` from the run's
artifacts. To build locally:

## Calculator app (.hh3)

The USB functions are only in Hollyhock-3 **master** (after release v2.2.2), so the SDK is built from source,
pinned to the commit in the workflow (`HH3_REF`).

```bash
git clone https://github.com/classpaddev/hollyhock-3 .deps/hollyhock-3
```

```bash
git -C .deps/hollyhock-3 checkout 08a6ccb3abbe2ba5d4b7554d5909d343958ac76f
```

```bash
docker run --rm -v "$PWD":/work -w /work ghcr.io/qbos07/cp-dockercross:v1.4.0 \
  sh -c 'make -j -C .deps/hollyhock-3/sdk && make -j -C calc SDK_DIR=/work/.deps/hollyhock-3/sdk'
```

The result is `calc/ClaudeChat.hh3`.

## Host tests and simulator (any Linux/macOS with g++)

```bash
make -C calc/host test
```

```bash
cd bridge && python3 -m unittest test_bridge
```

```bash
tools/e2e.sh screenshots
```

`calc/host/cpchat_sim script.txt [port] [outdir]` runs the real app code against `claude_bridge.py --transport tcp`
from a script (see the top of `calc/host/host_main.cpp` for the commands) and writes screenshots.

## Fonts

`calc/font_pack.h` is generated (compressed; the app unpacks it at start): `python3 tools/gen_font.py` (needs Pillow and the Inter + DejaVu fonts).
Add a glyph by appending it to `EXTRA` in `bridge/charmap.py`, then regenerate.

# Claude Chat for the Casio fx-CP400

A ChatGPT-style chat app for the **fx-CP400 / ClassPad II** (with [Hollyhock-3](https://github.com/classpaddev/hollyhock-3)).
You type on the calculator's touch screen. The question goes over the **USB cable** to your laptop, where a small
Python bridge asks Claude through the Anthropic API. The answer streams back and appears on the calculator
word by word.

```
 fx-CP400 (ClaudeChat.hh3)          USB cable           laptop (claude_bridge.py)        Anthropic API
 ┌──────────────────────┐   frames: question ───────►  ┌──────────────────────┐  stream  ┌───────────┐
 │ chat UI, keyboard,   │ ◄─────── answer text, acks   │ history, Markdown    │ ◄──────► │  Claude   │
 │ smooth streaming     │                              │ cleanup, flow control│          └───────────┘
 └──────────────────────┘                              └──────────────────────┘
```

![Simulator screenshots: empty chat, typing, streamed answer, follow-up, link diagnostics](docs/images/screens.png)

*Screenshots from the host simulator: the real calculator code with the bridge in `--mock` mode.*

## What's in here

| Path | What |
|---|---|
| `calc/` | Calculator app (C++17, Hollyhock-3 SDK): chat UI, touch keyboard, antialiased fonts, USB/serial link |
| `calc/host/` | Runs the same app code on a PC: unit tests + a simulator that talks to the bridge over TCP |
| `bridge/` | Laptop program: USB (pyusb) / serial / TCP transports, Claude streaming, tests |
| `docs/SETUP.md` | **Start here**: install on the calculator and laptop, run it |
| `docs/HARDWARE.md` | What is not yet verified on a real calculator, and the first-contact checklist |
| `docs/PROTOCOL.md` | The byte protocol on the cable |
| `docs/BUILD.md` | Building the `.hh3` yourself (CI already does it) |

## Quick start

**Windows:** unzip the `claude-chat-cp400` artifact into a folder and double-click `setup.bat` (see `windows/README.txt`).

1. Download the `claude-chat-cp400` artifact from the latest [build run](../../actions/workflows/build.yml).
   It contains `calculator/ClaudeChat.hh3` and the `laptop/` bridge.
2. Copy `ClaudeChat.hh3` to the calculator (USB storage mode). You need **Hollyhock-3 installed**, at a version
   on calculator OS 2.01.2000, 2.01.7002 or 2.01.7003. If the launcher is older than the USB support, the app
   finds the OS's USB functions itself.
3. On the laptop: `pip install -r requirements.txt`, sign in with `ant auth login` (or set `ANTHROPIC_API_KEY`),
   then run `python claude_bridge.py`.
4. Start **Claude Chat** from the Hollyhock launcher and plug in the cable. The status line under the title
   turns green and shows the model name.

The full guide, with USB driver notes for Windows, macOS and Linux, is in [docs/SETUP.md](docs/SETUP.md).

## Is USB communication actually possible?

Yes, in principle. As of November 2026 the Hollyhock-3 SDK exposes the OS's own USB comm functions
(`USB_Open/Read/Write`, the same calls the fx-CG50 uses). This app uses them in mode `0x20`. Nobody has
published what the PC sees on the other end of that link, so the bridge does not assume a USB ID. It searches
for any CASIO device (vendor `07cf`) with a bulk IN/OUT interface and skips the mass-storage one. The app has a
**Link diagnostics** screen, and the bridge has `--probe` and `--hexdump`, for the first test on real hardware.
[docs/HARDWARE.md](docs/HARDWARE.md) lists exactly what is still unverified.

If USB does not work on your calculator, there is a fallback: the app can also use the **3-pin link port** with a
USB-serial adapter (`Menu > Connection: Serial`, then `python claude_bridge.py --transport serial --port COM5`).

## Try it without a calculator

```bash
make -C calc/host SDK_DIR=/path/to/hollyhock-3/sdk      # only the SDK headers are needed
tools/e2e.sh screenshots                                 # simulator + mock bridge, writes screenshots/
```

## Models and cost

The default model is Claude Opus 5.5 (`claude-opus-5-5`) at low effort, for quick answers. To change it, open
*Menu → Model* on the calculator: it lists every model your API key can use (from the Models API) and the bridge
remembers the choice in `bridge/settings.json`. The bridge sends each model only the options it accepts
(effort, refusal fallbacks, web search version, output limit), and the conversation carries over as plain text.
`--model` on the command line overrides the saved choice. Use `--effort medium` for harder math and `--web` to let
Claude search the web. Every question you send is a paid API request on your Anthropic account.

## Licence notes

The calculator fonts are bitmaps rendered from Inter (SIL Open Font License 1.1) and DejaVu Sans. Hollyhock-3 is
GPL-3.0; this app links its SDK, so distribute the calculator binary under compatible terms.
Flashing Hollyhock is at your own risk; read its README first.

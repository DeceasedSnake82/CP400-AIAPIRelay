# Claude Chat for the Casio fx-CP400

A ChatGPT-style chat app for the **fx-CP400 / ClassPad II**, running on [Hollyhock-3](https://github.com/classpaddev/hollyhock-3).
You type on the calculator's touch screen. The question goes over the **USB cable** to your laptop, where a small
Python bridge asks Claude through the Anthropic API. The answer streams back and appears on the calculator
word by word. You can pick any Claude model your API key can use from the calculator's menu.

```
 fx-CP400 (ClaudeChat.hh3)          USB cable           laptop (claude_bridge.py)        Anthropic API
 ┌──────────────────────┐   frames: question ───────►  ┌──────────────────────┐  stream  ┌───────────┐
 │ chat UI, keyboard,   │ ◄─────── answer text, acks   │ history, model list, │ ◄──────► │  Claude   │
 │ model picker         │                              │ Markdown cleanup     │          └───────────┘
 └──────────────────────┘                              └──────────────────────┘
```

![Simulator screenshots: empty chat, streaming answer, model picker, after switching model, link diagnostics](docs/images/screens.png)

*Screenshots from the host simulator: the real calculator code with the bridge in `--mock` mode.*

## Requirements

- fx-CP400 / ClassPad II (or fx-CP400+E) with **Hollyhock-3** installed, OS **2.01.2000**, **2.01.7002** or
  **2.01.7003** (*System → Version* on the calculator)
- a laptop (Windows is the tested path; Linux and macOS work with Python 3.10+) and a data USB cable
- an Anthropic API account: `ant auth login` (browser sign-in) or an API key. Every question is a paid API request.

## Setup on Windows (quick version)

1. Download the package and unzip it into a folder:
   **[claude-chat-cp400.zip](https://nightly.link/DeceasedSnake82/CP400-AIAPIRelay/workflows/build/claude%2Fwizardly-davinci-8rc2hc/claude-chat-cp400.zip)**
2. Run **`setup.bat`** (Python, packages, the calculator app, Zadig, your API key).
3. Calculator in **USB Flash** mode → run **`copy_app_to_calculator.bat`** → eject and unplug.
4. Start **Claude Chat** on the calculator, plug in the cable (press **Clear** if it asks for a connection mode),
   run **`install_usb_driver.bat`** and install **WinUSB** for **CESG502 (07CF 6101)**. Only once.
5. From now on: run **`run_claude.bat`**, start Claude Chat, plug in, chat.

The full guide, including Linux/macOS and troubleshooting, is in **[docs/SETUP.md](docs/SETUP.md)**.

## Using it

- Type on the on-screen keyboard (or the calculator keys), **EXE** sends, **Clear** stops an answer.
- ☰ menu: **New chat**, **Model** (choose any available Claude model; remembered by the laptop), Connection
  USB/Serial, Reconnect, Link diagnostics, Keys & help, Exit.
- The status line under the title is green with the model name when the laptop bridge is connected.

Default model: Claude Opus 5.5 at low effort. The bridge sends each model only the options it supports, so older
models work too. Bridge options (`--effort`, `--web`, `--model`, `--mock`, ...) are listed in
[docs/SETUP.md](docs/SETUP.md#bridge-options).

## How the USB link works

Hollyhock-3 exposes the OS's own USB comm functions (`USB_Open/Read/Write`, mode `0x20`, the same calls the
fx-CG50 uses). While the app has the port open, the calculator enumerates as **CESG502, USB ID 07CF:6101**,
a vendor-specific device; on Windows it needs the WinUSB driver so the bridge (pyusb + libusb) can open it.
If your Hollyhock launcher is older than its USB support, the app finds the USB functions itself: it identifies
the OS from its ROM build string and uses the addresses Hollyhock-3 publishes for that OS, after checking each one.
Details, and what is still unverified on real hardware, are in [docs/HARDWARE.md](docs/HARDWARE.md).
A 3-pin serial cable is supported as a fallback.

## Repository layout

| Path | What |
|---|---|
| `calc/` | Calculator app (C++17, Hollyhock-3 SDK): chat UI, touch keyboard, compressed antialiased fonts, USB/serial link, OS detection |
| `calc/host/` | Runs the same app code on a PC: unit tests and a simulator that talks to the bridge over TCP |
| `bridge/` | Laptop program: USB/serial/TCP transports, Claude streaming, model list, tests |
| `windows/` | The `.bat` files of the Windows package |
| `docs/SETUP.md` | Install and use (start here) |
| `docs/HARDWARE.md` | Real-hardware findings and open questions |
| `docs/PROTOCOL.md` | The byte protocol on the cable |
| `docs/BUILD.md` | Building the `.hh3` and running the tests |

CI (`.github/workflows/build.yml`) runs the host tests, the simulator end-to-end test, builds the `.hh3` (and fails
if it exceeds the 64 KB app limit), and packages the Windows zip.

## Try it without a calculator

```bash
make -C calc/host test SDK_DIR=/path/to/hollyhock-3/sdk     # only the SDK headers are needed
```

```bash
tools/e2e.sh screenshots                                    # simulator + mock bridge, writes screenshots/
```

## Licence notes

The calculator fonts are bitmaps rendered from Inter (SIL Open Font License 1.1) and DejaVu Sans. Hollyhock-3 is
GPL-3.0; this app links its SDK, so distribute the calculator binary under compatible terms.
Flashing Hollyhock is at your own risk; read its README first.

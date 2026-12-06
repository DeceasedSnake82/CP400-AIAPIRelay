# Setup

## 1. Calculator

1. **Hollyhock-3 must be installed.** Follow the [Hollyhock-3 README](https://github.com/classpaddev/hollyhock-3)
   and check your calculator's compatibility (ABS_Date / serial number) first. Flashing is at your own risk.
   - The USB functions (`USB_Open`, `USB_Read`, `USB_Write`, ...) were added to Hollyhock-3 in Sept-Nov 2026. They
     have addresses for OS **02.01.2000** and **02.01.7002**. If your launcher is older, the app looks the
     functions up itself on OS 2.01.2000, 2.01.7002 and 2.01.7003 (see HARDWARE.md). On other OS versions it shows
     *"no USB support"* in red: use the serial cable (section 5), and send a photo of *Link diagnostics*.
2. Connect the calculator with USB, choose **USB Flash** on the calculator, and copy `ClaudeChat.hh3` to the root
   of the drive. Eject the drive on the PC before unplugging.
3. Start it: Hollyhock launcher → **Claude Chat**.

### Using the app

| | |
|---|---|
| on-screen keyboard | letters, `123` digits/punctuation, `#+=` brackets and math symbols (π √ ² ° θ ∞ ≤ ≥ ≠ ≈ ± ∫ Δ) |
| **EXE** or the orange arrow | send |
| **Clear** | stop the answer that is streaming; on other screens go back; press twice to exit |
| **Keyboard** key | hide/show the on-screen keyboard (more room to read) |
| ▲ ▼, or drag the chat | scroll; ◄ page up, ► jump to the newest |
| digits, + − × ÷ ( ) ^ x y z = , . | type directly with the hardware keys |
| ☰ (top left) | menu: New chat, Connection USB/Serial, Reconnect, Link diagnostics, Help, Exit |
| ⊞ (top right) | new chat |

The line under the title shows the link status: **red** means the port is not open (tap it to reconnect),
**amber** means the port is open but the bridge is not answering, **green** shows the model name.

## 2. Laptop

You need Python 3.10 or newer.

```bash
cd laptop        # or bridge/ in the repository
pip install -r requirements.txt
```

Sign in to the Anthropic API. The browser sign-in is easiest; an API key also works:

```bash
ant auth login
```

```bash
export ANTHROPIC_API_KEY=sk-ant-...      # Windows PowerShell: $env:ANTHROPIC_API_KEY="sk-ant-..."
```

### USB permissions and drivers

The bridge talks to the calculator directly through libusb (`pyusb` + `libusb-package`).

- **Linux**: allow your user to open CASIO devices, then replug the calculator:
  ```bash
  echo 'SUBSYSTEM=="usb", ATTRS{idVendor}=="07cf", MODE="0666"' | sudo tee /etc/udev/rules.d/50-casio.rules
  ```
  ```bash
  sudo udevadm control --reload-rules
  ```
- **macOS**: nothing extra.
- **Windows**: the calculator's comm interface needs the WinUSB driver. Start Claude Chat on the calculator
  and plug it in. Then open [Zadig](https://zadig.akeo.ie/), choose *Options → List All Devices*, pick the
  CASIO device (USB ID `07CF ...`, **not** the USB storage one), select **WinUSB**, and click *Install Driver*.
  You only do this once. If you have Casio's own ClassPad/FA-124 software installed, it may own the device;
  Zadig replaces that driver for this USB ID.

## 3. Run it

```bash
python claude_bridge.py
```

Then start Claude Chat on the calculator and plug in the cable (or plug in first; the bridge waits either way).
The bridge prints `link up: USB 07cf:xxxx ...` and then `calculator connected`. Each question and the
streamed answer are printed on the laptop too.

Useful options:

| option | |
|---|---|
| `--model claude-sonnet-5-5` | cheaper and faster model (default `claude-opus-5-5`) |
| `--effort medium` | think more before answering (default `low`) |
| `--web` | let Claude search the web |
| `--probe` | list the calculator's USB IDs and endpoints, then exit |
| `--hexdump` | log every byte on the cable |
| `--mock` | canned answers without the API (tests the link) |
| `--system-file prompt.txt` | your own system prompt |

## 4. If it does not connect

Work through [HARDWARE.md](HARDWARE.md). In short:

1. On the calculator: **Menu → Link diagnostics**. *Port: open* and *Open result: OK* mean the USB port is up.
2. On the laptop: `python claude_bridge.py --probe` while Claude Chat runs. A device with a bulk IN and a bulk
   OUT endpoint should be listed.
3. `python claude_bridge.py --mock --hexdump` shows whether bytes move in either direction.

## 5. Fallback: serial cable on the 3-pin port

The calculator also has a 3-pin 2.5 mm link port. With a USB-to-serial adapter wired to it (check the pinout and
voltage levels for your model first; see the ClassPad dev wiki's *hardware/serial* page):

1. On the calculator: **Menu → Connection: Serial** (the app then uses 115200 baud, 8N1).
2. On the laptop:
   ```bash
   python claude_bridge.py --transport serial --port COM5
   ```
   (on Linux something like `/dev/ttyUSB0`).

# Setup and use

You need:

- a Casio **fx-CP400 / ClassPad II** (or fx-CP400+E) with **Hollyhock-3** installed, on OS **2.01.2000**,
  **2.01.7002** or **2.01.7003** (calculator: *System → Version*),
- a laptop with internet access (Windows is the tested path; Linux and macOS work with Python),
- a **data** USB cable for the calculator (the one that came with it is fine),
- an Anthropic API account: browser sign-in with `ant auth login`, or an API key. Every question is a paid API
  request.

Installing Hollyhock-3 means flashing a patched OS: follow the [Hollyhock-3 README](https://github.com/classpaddev/hollyhock-3)
and check your calculator's compatibility (ABS_Date) first. Flashing is at your own risk.

## 1. Windows (step by step)

### 1.1 Download

Download the latest package and unzip it into a folder, for example `C:\ClaudeChat`:
<https://nightly.link/DeceasedSnake82/CP400-AIAPIRelay/workflows/build/claude%2Fwizardly-davinci-8rc2hc/claude-chat-cp400.zip>

(The same zip is the `claude-chat-cp400` artifact of the latest green [build run](../../../actions/workflows/build.yml).)
It contains:

| | |
|---|---|
| `setup.bat` | one-time setup: Python, packages, calculator app, Zadig, API key |
| `copy_app_to_calculator.bat` | copies `calculator\ClaudeChat.hh3` to the calculator |
| `install_usb_driver.bat` | one-time WinUSB driver (opens Zadig with instructions) |
| `run_claude.bat` | starts the bridge: run this whenever you want to chat |
| `run_claude_sonnet.bat` | same, always with Claude Sonnet 5.5 |
| `test_link.bat` | tests the cable with canned answers, no API calls, logs every byte |
| `usb_probe.bat` | shows what Windows and libusb see (writes `usb_probe.txt`) |

### 1.2 One-time setup

1. Double-click **`setup.bat`**. It installs Python 3.12 if needed (winget), creates `.venv`, installs the
   packages, downloads `ClaudeChat.hh3` and Zadig, and asks for your API key (stored with `setx
   ANTHROPIC_API_KEY`). If you prefer the browser sign-in, skip the key and run `ant auth login` instead.
2. Put the app on the calculator: plug in the cable, choose **1 USB Flash** on the calculator, run
   **`copy_app_to_calculator.bat`** (or copy `calculator\ClaudeChat.hh3` to the calculator's drive by hand).
   Eject the drive in Windows, then unplug.
3. Install the USB driver (once):
   1. Start **Claude Chat** on the calculator (Hollyhock launcher). It shows *Connecting*.
   2. Plug in the cable. If the calculator asks for a connection mode, press **Clear** (not USB Flash).
   3. Run **`install_usb_driver.bat`**. In Zadig pick **CESG502**, USB ID **07CF 6101** (tick *Options → List All
      Devices* if it is not listed; never pick 07CF 6102, that is USB Flash). Driver: **WinUSB**. Click
      *Install Driver* and wait for "successfully installed".

### 1.3 Every time

1. Run **`run_claude.bat`** on the laptop.
2. Start **Claude Chat** on the calculator and plug in the cable (press **Clear** if a connection-mode box
   appears). The bridge window shows `link up: USB 07cf:6101 ...` and `calculator connected`; the status line
   under "Claude" on the calculator turns green and shows the model.
3. Type and press **EXE**. The answer streams onto the calculator (and into the bridge window).

## 2. Linux and macOS

Python 3.10 or newer, from the repository:

```bash
cd bridge
```

```bash
pip install -r requirements.txt
```

```bash
ant auth login        # or: export ANTHROPIC_API_KEY=sk-ant-...
```

Linux only, allow your user to open CASIO devices, then replug the calculator:

```bash
echo 'SUBSYSTEM=="usb", ATTRS{idVendor}=="07cf", MODE="0666"' | sudo tee /etc/udev/rules.d/50-casio.rules
```

```bash
sudo udevadm control --reload-rules
```

Copy `ClaudeChat.hh3` (from the `ClaudeChat-hh3` CI artifact) to the calculator in USB Flash mode, then:

```bash
python claude_bridge.py
```

## 3. Using the app

| | |
|---|---|
| on-screen keyboard | letters, `123` digits and punctuation, `#+=` brackets and math symbols (π √ ² ° θ ∞ ≤ ≥ ≠ ≈ ± ∫ Δ) |
| **EXE** or the orange arrow | send |
| **Clear** | stop the answer that is streaming; on other screens go back; press twice in the chat to exit |
| **Keyboard** key | hide or show the on-screen keyboard (more room to read) |
| ▲ ▼ or drag the chat | scroll; ◄ page up, ► jump to the newest |
| digits, + − × ÷ ( ) ^ x y z = , . | type directly with the hardware keys |
| ☰ (top left) | menu: New chat, **Model**, Connection USB/Serial, Reconnect, Link diagnostics, Keys & help, Exit |
| ⊞ (top right) | new chat |

The line under the title shows the link: **red** = port not open (tap it to reconnect), **amber** = port open
but the bridge is not answering, **green** = connected, with the model name.

### Choosing the model

**Menu → Model** lists every model your API key can use (the bridge asks the Models API; if that fails it shows a
built-in list). The one in use has an orange dot. Tap one, or use ▲ ▼ and EXE; **More** shows the next page.
The new model answers from your next question on and the conversation continues. The laptop remembers the choice
in `bridge\settings.json`; `run_claude.bat --model <id>` (or `run_claude_sonnet.bat`) overrides it.
Prices differ a lot between models (Haiku is the cheapest, Fable the most expensive).

### Bridge options

Add them after `run_claude.bat` or `python claude_bridge.py`:

| option | |
|---|---|
| `--model claude-sonnet-5-5` | use this model, ignoring the one chosen on the calculator |
| `--effort medium` | think more before answering (default `low`; models without effort settings ignore it) |
| `--web` | let Claude search the web |
| `--mock` | canned answers without the API (tests the link) |
| `--probe` | list what Windows / libusb see, then exit |
| `--hexdump` | log every byte on the cable |
| `--system-file prompt.txt` | your own system prompt |
| `--transport serial --port COM5` | use the 3-pin link port instead of USB (section 5) |

## 4. If it does not connect

| what you see | what to do |
|---|---|
| calculator: *No USB for this OS* | *Menu → Link diagnostics* shows the OS. Only 2.01.2000 / 7002 / 7003 are supported without a newer launcher. Send a photo of that screen |
| calculator stays on *Connecting*, bridge says *no CASIO USB device ... has no driver* | install WinUSB for **07CF 6101** (section 1.2, step 3) |
| bridge says *Windows sees no CASIO device* | use a data cable, start the app first, then replug |
| bridge says *USB Flash (storage) mode* | eject, unplug, start Claude Chat, plug in again, press Clear if asked for a mode |
| bridge says *cannot claim USB interface* | Windows: driver is not WinUSB (rerun Zadig). Linux: the udev rule above |
| connected but answers fail | the error is shown in the chat; *API key missing or invalid* means run `ant auth login` or setup.bat again |

`usb_probe.bat` (or `python claude_bridge.py --probe`) and `test_link.bat` (`--mock --hexdump`) are the two
diagnostics to send when asking for help. [HARDWARE.md](HARDWARE.md) lists what is verified on real hardware.

## 5. Fallback: serial cable on the 3-pin port

The calculator also has a 3-pin 2.5 mm link port. With a USB-to-serial adapter wired to it (check the pinout and
voltage levels for your model first; see the ClassPad dev wiki's *hardware/serial* page):

1. On the calculator: **Menu → Connection: Serial** (115200 baud, 8N1).
2. On the laptop:
   ```bash
   python claude_bridge.py --transport serial --port COM5
   ```
   (on Linux something like `/dev/ttyUSB0`).

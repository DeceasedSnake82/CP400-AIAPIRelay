# Real-hardware status and first-contact checklist

Everything below the USB layer is tested on a PC: the app logic, rendering, keyboard, protocol and bridge. The
simulator runs the unchanged calculator code against the bridge in CI. The USB layer itself has not been tested
on a calculator yet, because nobody has published what the PC sees when an app opens the port. This page lists
what is assumed and how to check each point.

## Verified from sources

- The Hollyhock-3 SDK (master, PR #21, Nov 2026) exports `USB_Open(mode)`, `USB_Read`, `USB_Write`, `USB_PollRX`,
  `USB_PollTX`, `USB_Close`, `USB_ForceClose`, plus `ETMU_Sleep(ms)`. It has addresses for OS 02.01.2000 and
  02.01.7002. The header says they "work exactly the same as the calls on the cg50", and `USB_Open` takes
  mode `0x20`.
- Function addresses come from the launcher's symbol table at start-up. A symbol the launcher does not know keeps
  the SDK's placeholder value `0xDEAD....`. The app detects this. If the launcher is too old to provide the USB functions, `calc/osfix.cpp`
  identifies the OS from its build string at `0x814FFFE0` (the SDK's own "safe guard") plus the launcher-resolved
  `LCD_Refresh`/`GetInput` addresses, and fills in the USB addresses from Hollyhock-3's `addresses.json` for OS
  2.01.2000 or 2.01.7002. OS 2.01.7003 has no USB entry there, but every function Hollyhock lists near the USB
  code sits at the same address as in 7002, so 7002's addresses are used. Every address must pass a check (it
  must follow an `rts`/`jmp`, i.e. be a function start) or nothing is patched. *Menu → Link diagnostics* shows
  the OS and where the USB functions came from. On any other OS it shows *no USB support* instead of crashing.
- The launcher copies an app to `0x8CFF0000` and RAM ends at `0x8D000000`, so code, constants and variables
  must fit in 64 KB. (The first build was 135 KB: on the calculator everything past 64 KB read as zero, so no
  text or key labels appeared.) The fonts are now compressed and unpacked to the heap, the chat history is on
  the heap, and `make` fails if the image grows past 64 KB.
- In normal use the CP400 shows up as USB mass storage (`07cf:6102`). That mode is not used here.

## Observed on a real calculator (December 2026)

- Build 1 (135 KB image) showed shapes but no text or key labels: confirmed the 64 KB limit above.
- The installed launcher had no USB symbols ("This Hollyhock has no USB functions"). With `osfix.cpp` the app
  found the USB functions itself and called `USB_Open(0x20)`.
- While `USB_Open` runs, the calculator stays on *Connecting* and Windows plays its device-connected sound when the
  cable goes in. Windows lists the device as **CESG502**, USB ID **07CF 6101**, with **no driver**, so libusb
  cannot see it until WinUSB is installed (Zadig). The bridge now says this itself on Windows.
- Not yet reported: whether `USB_Open` returns once WinUSB is installed and the bridge opens the device, and
  whether bytes then pass through raw (rows 1 and 3 below).

## Assumed (please check)

| # | Assumption | How to check | If it's wrong |
|---|---|---|---|
| 1 | `USB_Open(0x20)` returns OK (maybe only after the cable is plugged in; Clear aborts) | Calculator: *Menu → Link diagnostics*, "Open result" | Try *Reconnect* with the cable already in, or start the app before plugging in |
| 2 | While the port is open the PC sees a CASIO device with a vendor-specific interface and one bulk IN + one bulk OUT endpoint. **Partly confirmed:** it is `07cf:6101` "CESG502"; the endpoints are not yet confirmed | `python claude_bridge.py --probe` | Send the `--probe` output. `--usb-pid` / `--usb-interface` select a specific device or interface |
| 3 | Bytes are passed through raw (no Protocol 7.00 wrapping by the OS) | `--mock --hexdump`: you should see `a5 5a 48 08 43 50 43 48 41 54 ...` (the app's HELLO) | The framing resyncs on `A5 5A` and drops bad CRCs, so a few extra bytes are harmless. A full Protocol 7 wrapper would need an adapter in `transports.py` |
| 4 | The OS's USB-mode dialog (USB Flash / Screen Receiver) does not take over while the app has the port open | Watch the calculator when plugging in | Plug in first, dismiss the dialog, then start the app, or the other way round |
| 5 | `USB_PollTX()` reports free space and `USB_Write` accepts up to that much | Diagnostics: "TX free", "Writes refused" | `lnk::write` already falls back to 32-byte writes when PollTX reports 0 |
| 6 | The receive buffer holds at least 512 bytes | Long answers arrive without gaps | Lower `--window` (e.g. 128) |
| 7 | `GetInput(..., 0, ...)` polling does not interfere with USB transfers | Typing while an answer streams | Report it |

## First-contact checklist

1. Install `ClaudeChat.hh3` and start it. It shows *Connecting* while `USB_Open` waits for the laptop (Clear
   cancels and shows the chat screen with a red status line). If it says *no USB support*, open
   *Link diagnostics* and send a photo (it shows the OS build).
2. Windows, once: install WinUSB for CESG502 / 07CF 6101 with Zadig (`install_usb_driver.bat`).
3. Start `python claude_bridge.py --mock --hexdump` (`test_link.bat`) on the laptop and plug in the cable. If the
   calculator stays on *Connecting*, unplug and replug once, or press Clear and then *Menu → Reconnect*.
4. Watch the laptop: you want `link up: USB 07cf:....` and then `calculator connected`.
5. Type `hi` and press EXE. A mock answer should stream onto the calculator.
6. Run without `--mock` for real answers.

Please open an issue or PR with the `--probe` output and the diagnostics screen, even when everything works.
That information would help the other CP400 projects too.

## Notes for developers

- Byte transport: `calc/link.cpp`, the only file that calls `USB_*` / `Serial_*`.
- Timing: there is no clock; the loop estimates time (`main.cpp`). Timeouts are long (5 s link-alive, 15 s
  lost-connection) and the bridge answers a ping every 1.5 s of app time, so a slow `LCD_Refresh` cannot cause a
  false disconnect.
- No floating point anywhere on the calculator (`make fpucheck`).

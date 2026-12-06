Claude Chat for the Casio fx-CP400 - Windows
=============================================

1. setup.bat                  one time: Python, packages, calculator app, Zadig, API key
2. copy_app_to_calculator.bat copy ClaudeChat.hh3 to the calculator (USB Flash mode)
3. install_usb_driver.bat     one time, while Claude Chat runs on the calculator:
                              WinUSB for "CESG502", USB ID 07CF 6101
4. run_claude.bat             start the bridge, then chat on the calculator
   run_claude_sonnet.bat      same, always with the cheaper Sonnet 5.5 model

Pick the model on the calculator: Menu > Model. The laptop remembers the choice.

Troubleshooting
   test_link.bat              tests the cable without API calls, logs every byte
   usb_probe.bat              shows the calculator's USB IDs (send usb_probe.txt when asking for help)
   docs\SETUP.md, docs\HARDWARE.md

If the bridge says "no CASIO USB device"
   USB Flash mode is only for copying files; the chat uses a different USB mode that
   the app switches on itself. Try this order:
   a. Unplug the cable. Start Claude Chat on the calculator.
   b. Plug the cable in. If the "Select Connection Mode" box appears, press Clear
      (or 5 Cancel), then tap the status line under "Claude" to reconnect.
   c. Menu (top left) > Link diagnostics: note "Open result".
   d. Run usb_probe.bat and look in Device Manager for a new device.
      If a new CASIO device appeared, run install_usb_driver.bat (WinUSB) and try again.
   Send usb_probe.txt and the diagnostics screen when asking for help.

The calculator needs Hollyhock-3 installed, on OS 2.01.2000, 2.01.7002 or 2.01.7003.

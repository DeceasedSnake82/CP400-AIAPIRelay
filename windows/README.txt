Claude Chat for the Casio fx-CP400 - Windows
=============================================

1. setup.bat                  one time: Python, packages, calculator app, Zadig, API key
2. copy_app_to_calculator.bat copy ClaudeChat.hh3 to the calculator (USB Flash mode)
3. install_usb_driver.bat     one time, while Claude Chat runs on the calculator
4. run_claude.bat             start the bridge, then chat on the calculator
   run_claude_sonnet.bat      same with the cheaper Sonnet 5.5 model

Troubleshooting
   test_link.bat              tests the cable without API calls, logs every byte
   usb_probe.bat              shows the calculator's USB IDs (send usb_probe.txt when asking for help)
   docs\SETUP.md, docs\HARDWARE.md

The calculator needs Hollyhock-3 installed (late-2026 version with USB support).

@echo off
title Claude Chat - USB probe
cd /d "%~dp0"
echo Lists every CASIO USB device the laptop can see (run while Claude Chat is open on the calculator).
echo.
".venv\Scripts\python.exe" "bridge\claude_bridge.py" --probe > usb_probe.txt 2>&1
type usb_probe.txt
echo.
echo (saved to usb_probe.txt)
pause

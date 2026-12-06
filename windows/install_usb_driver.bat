@echo off
title Claude Chat - USB driver (one time)
cd /d "%~dp0"
echo ============================================================
echo  One-time USB driver setup (WinUSB via Zadig)
echo.
echo  1. Unplug the cable. Start Claude Chat on the calculator.
echo     Plug in the cable. The calculator shows "Connecting" - leave it there.
echo     (If it asks for a connection mode, press Clear. NOT "USB Flash".)
echo  2. In Zadig pick the device whose USB ID starts with 07CF (probably
echo     07CF 6101; it may be called "Unknown Device", "CESG502" or "ClassPad").
echo     If it is not in the list:
echo     Options - List All Devices.  Never pick 07CF 6102 (that is USB Flash).
echo  3. Driver on the right: WinUSB. Click "Install Driver" / "Replace Driver"
echo     and wait for "successfully installed" (can take a minute).
echo  4. Close Zadig. Run run_claude.bat (or test_link.bat). The calculator
echo     should switch from "Connecting" to the chat screen.
echo.
echo  Not sure which device? Run usb_probe.bat first - it lists what Windows sees.
echo ============================================================
if not exist "tools\zadig.exe" (
  echo tools\zadig.exe is missing - opening the download page.
  start "" https://zadig.akeo.ie/
  pause
  exit /b 1
)
pause
start "" "tools\zadig.exe"

@echo off
title Claude Chat - USB driver (one time)
cd /d "%~dp0"
echo ============================================================
echo  One-time USB driver setup (WinUSB via Zadig)
echo.
echo  1. On the calculator start Claude Chat and plug in the cable.
echo     (Do NOT pick "USB Flash" if the calculator asks.)
echo  2. In Zadig: Options - List All Devices.
echo  3. Pick the CASIO device whose USB ID starts with 07CF
echo     and that is NOT the USB mass storage one.
echo  4. Driver on the right: WinUSB. Click "Install Driver" / "Replace Driver".
echo  5. Close Zadig and run run_claude.bat.
echo ============================================================
if not exist "tools\zadig.exe" (
  echo tools\zadig.exe is missing - opening the download page.
  start "" https://zadig.akeo.ie/
  pause
  exit /b 1
)
pause
start "" "tools\zadig.exe"

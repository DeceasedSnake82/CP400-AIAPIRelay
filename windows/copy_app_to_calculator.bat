@echo off
setlocal EnableExtensions
title Claude Chat - copy app to calculator
cd /d "%~dp0"
if not exist "calculator\ClaudeChat.hh3" (
  echo calculator\ClaudeChat.hh3 is missing - run setup.bat first.
  pause
  exit /b 1
)
echo Connect the calculator with USB and choose "USB Flash" on it.
echo Removable drives found:
powershell -NoProfile -Command "Get-Volume | Where-Object DriveType -eq 'Removable' | Where-Object DriveLetter | ForEach-Object { '  ' + $_.DriveLetter + ':  ' + $_.FileSystemLabel + '  (' + [math]::Round($_.Size/1MB) + ' MB)' }"
echo.
set /p "DRV=Drive letter of the calculator (e.g. E): "
if not defined DRV exit /b 1
set "DRV=%DRV::=%"
if not exist "%DRV%:\" (
  echo Drive %DRV%: not found.
  pause
  exit /b 1
)
copy /Y "calculator\ClaudeChat.hh3" "%DRV%:\" && echo Copied to %DRV%:\ClaudeChat.hh3
echo Now eject the calculator in Windows (safely remove) before unplugging.
pause

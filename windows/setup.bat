@echo off
setlocal EnableExtensions
title Claude Chat for fx-CP400 - setup
cd /d "%~dp0"
echo ============================================================
echo  Claude Chat for the Casio fx-CP400 - one-time setup
echo  Folder: %CD%
echo ============================================================
echo.

rem ---------- 1. Python ----------
set "PY="
where py >nul 2>&1 && (py -3 -c "import sys; assert sys.version_info>=(3,10)" >nul 2>&1 && set "PY=py -3")
if not defined PY (
  where python >nul 2>&1 && (python -c "import sys; assert sys.version_info>=(3,10)" >nul 2>&1 && set "PY=python")
)
if not defined PY (
  echo [1/5] Python 3.10+ not found - installing Python 3.12 with winget...
  winget install -e --id Python.Python.3.12 --scope user --accept-package-agreements --accept-source-agreements
  if exist "%LocalAppData%\Programs\Python\Python312\python.exe" set "PY="%LocalAppData%\Programs\Python\Python312\python.exe""
)
if not defined PY (
  echo.
  echo Could not install Python automatically.
  echo Install it from https://www.python.org/downloads/ ^(tick "Add python.exe to PATH"^),
  echo then run setup.bat again.
  start "" https://www.python.org/downloads/
  pause
  exit /b 1
)
echo [1/5] Python OK: %PY%

rem ---------- 2. virtual environment + packages ----------
if not exist ".venv\Scripts\python.exe" (
  echo [2/5] Creating the Python environment in .venv ...
  %PY% -m venv .venv || goto :fail
)
echo [2/5] Installing anthropic, pyusb, libusb-package, pyserial ...
".venv\Scripts\python.exe" -m pip install --upgrade pip >nul
".venv\Scripts\python.exe" -m pip install -r "bridge\requirements.txt" || goto :fail

rem ---------- 3. calculator app ----------
if not exist "calculator" mkdir "calculator"
if exist "calculator\ClaudeChat.hh3" (
  echo [3/5] calculator\ClaudeChat.hh3 already present.
) else (
  echo [3/5] Downloading the calculator app ClaudeChat.hh3 ...
  powershell -NoProfile -ExecutionPolicy Bypass -Command ^
    "$ErrorActionPreference='Stop'; $u='https://nightly.link/DeceasedSnake82/CP400-AIAPIRelay/workflows/build/claude%%2Fwizardly-davinci-8rc2hc/ClaudeChat-hh3.zip';" ^
    "Invoke-WebRequest -UseBasicParsing $u -OutFile 'calculator\hh3.zip'; Expand-Archive -Force 'calculator\hh3.zip' 'calculator'; Remove-Item 'calculator\hh3.zip'"
  if not exist "calculator\ClaudeChat.hh3" (
    echo     Automatic download failed. Opening the build page: sign in to GitHub, open the newest
    echo     green run, download "ClaudeChat-hh3" and put ClaudeChat.hh3 into the "calculator" folder.
    start "" "https://github.com/DeceasedSnake82/CP400-AIAPIRelay/actions/workflows/build.yml?query=branch%%3Aclaude%%2Fwizardly-davinci-8rc2hc"
  )
)

rem ---------- 4. USB driver tool ----------
if not exist "tools" mkdir "tools"
if not exist "tools\zadig.exe" (
  echo [4/5] Downloading Zadig ^(USB driver installer^) ...
  powershell -NoProfile -Command "try { Invoke-WebRequest -UseBasicParsing 'https://github.com/pbatard/libwdi/releases/download/v1.5.1/zadig-2.9.exe' -OutFile 'tools\zadig.exe' } catch { exit 1 }" || echo     Could not download Zadig - get it from https://zadig.akeo.ie/ and save it as tools\zadig.exe
) else (
  echo [4/5] Zadig already downloaded.
)

rem ---------- 5. API key ----------
echo.
if defined ANTHROPIC_API_KEY (
  echo [5/5] ANTHROPIC_API_KEY is already set.
) else (
  echo [5/5] Anthropic API key
  echo     Create one at https://console.anthropic.com/settings/keys
  echo     Paste it here and press Enter ^(it is saved for your Windows user only^),
  echo     or just press Enter to skip and set it later.
  set /p "KEY=    API key: "
  call :savekey
)

echo.
echo ============================================================
echo  Setup finished. Next steps:
echo   1. copy_app_to_calculator.bat   - put ClaudeChat.hh3 on the calculator
echo   2. On the calculator: Hollyhock launcher - Claude Chat, cable plugged in
echo   3. install_usb_driver.bat       - ONE time, while Claude Chat is open
echo   4. run_claude.bat               - start chatting
echo  Problems? test_link.bat and usb_probe.bat, then docs\HARDWARE.md
echo ============================================================
pause
exit /b 0

:savekey
if not defined KEY (
  echo     Skipped. Run setup.bat again or set ANTHROPIC_API_KEY yourself later.
  exit /b 0
)
setx ANTHROPIC_API_KEY "%KEY%" >nul && echo     Saved. ^(Takes effect in newly opened windows.^)
exit /b 0

:fail
echo.
echo Setup failed - see the messages above.
pause
exit /b 1

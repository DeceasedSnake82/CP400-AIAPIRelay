@echo off
title Claude Chat - link test (no API calls)
cd /d "%~dp0"
echo Link test: canned answers, every byte on the cable is logged.
echo Open Claude Chat on the calculator, plug in the cable, send "hi".
echo.
".venv\Scripts\python.exe" "bridge\claude_bridge.py" --mock --hexdump %*
pause

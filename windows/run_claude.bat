@echo off
title Claude Chat bridge
cd /d "%~dp0"
if not exist ".venv\Scripts\python.exe" (
  echo Run setup.bat first.
  pause
  exit /b 1
)
rem Default: Claude Opus 5.5 over USB. Extra options are passed through, e.g.
rem   run_claude.bat --model claude-sonnet-5-5      (cheaper)
rem   run_claude.bat --web                          (web search)
rem   run_claude.bat --effort medium                (thinks more)
echo Starting the bridge. Open Claude Chat on the calculator and plug in the cable.
echo Close this window (or Ctrl+C) to stop.
echo.
".venv\Scripts\python.exe" "bridge\claude_bridge.py" %*
pause

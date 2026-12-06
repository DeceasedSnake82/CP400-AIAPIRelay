@echo off
rem Same as run_claude.bat but with the cheaper, faster Claude Sonnet 5.5.
call "%~dp0run_claude.bat" --model claude-sonnet-5-5 %*

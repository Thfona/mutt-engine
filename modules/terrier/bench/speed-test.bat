@echo off
rem Measures the scenes that have a limit on the low-end machine. Takes about two minutes. See docs/specs/terrier.md.
cd /d "%~dp0"
echo Measuring for about two minutes. Do not minimize the window that opens.
"%~dp0mutt_bench.exe" --project project --low-end > result.txt 2>&1
type result.txt
pause

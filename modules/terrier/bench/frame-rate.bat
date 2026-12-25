@echo off
rem Checks vertical sync and the frame rate limit in a real window. Takes about a minute. See docs/specs/terrier.md.
cd /d "%~dp0"
echo Measuring for about a minute. Do not minimize the window that opens.
"%~dp0mutt_bench.exe" frame_rate --project project > frame-rate.txt 2>&1
type frame-rate.txt
pause

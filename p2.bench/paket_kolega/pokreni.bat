@echo off
rem PRS erozija na GPU: dvoklik pokrece cijeli test (pokreni.ps1).
chcp 65001 >nul
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0pokreni.ps1"
echo.
pause

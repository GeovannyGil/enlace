@echo off
setlocal EnableExtensions DisableDelayedExpansion
title Enlace - Network diagnostics
set "base=%USERPROFILE%\Downloads\Enlace-0.4.0"
if exist "%~dp0enlace.exe" if exist "%~dp0enlace.key" set "base=%~dp0."
if not exist "%base%\enlace.exe" goto missing
if not exist "%base%\enlace.key" goto missing
pushd "%base%" || goto missing
rem Replace this example address with the Mac's IPv4 address before running.
set "mac=192.0.2.1"
if "%mac%"=="192.0.2.1" (
    echo Edit this file and replace the example address with the Mac's IP.
    pause
    exit /b 1
)
set "report=Enlace-Results-%RANDOM%-%RANDOM%.txt"
if exist "%report%" goto error
echo Windows to Mac - %mac% - %DATE% %TIME% > "%report%"
if errorlevel 1 goto error
echo Diagnostics only. Leave echo running on the Mac for about two minutes.
echo Sending 100 pings...
"%SystemRoot%\System32\PING.EXE" -4 -n 100 -w 1000 %mac% >> "%report%" 2>&1
echo UDP - 3 rounds of 300 with a 30 ms timeout >> "%report%"
for /L %%I in (1,1,3) do (
    echo Enlace round %%I of 3...
    echo Round %%I >> "%report%"
    ".\enlace.exe" probe %mac% >> "%report%" 2>&1
)
"%SystemRoot%\System32\findstr.exe" /C:"RTT in microseconds" "%report%"
if errorlevel 1 echo No valid UDP measurements. Check echo on the Mac.
echo Results saved to "%CD%\%report%"
echo Share only the results file. Never share enlace.key.
popd
pause
exit /b 0

:missing
echo Place this file next to enlace.exe and enlace.key.
pause
exit /b 1

:error
echo Cannot create the report. Check folder permissions.
popd
pause
exit /b 1

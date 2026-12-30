@echo off
setlocal EnableExtensions DisableDelayedExpansion
title Enlace - Diagnostico de red
set "base=%USERPROFILE%\Downloads\Enlace-0.3.0"
if exist "%~dp0enlace.exe" if exist "%~dp0enlace.key" set "base=%~dp0."
if not exist "%base%\enlace.exe" goto missing
if not exist "%base%\enlace.key" goto missing
pushd "%base%" || goto missing
rem Cambia la IP de ejemplo por la del Mac antes de ejecutar.
set "mac=192.0.2.1"
if "%mac%"=="192.0.2.1" (
    echo Edita este archivo y cambia la IP de ejemplo por la del Mac.
    pause
    exit /b 1
)
set "report=Resultados-Enlace-%RANDOM%-%RANDOM%.txt"
if exist "%report%" goto error
echo Windows a Mac - %mac% - %DATE% %TIME% > "%report%"
if errorlevel 1 goto error
echo Solo diagnostico. No se captura el teclado ni el raton.
echo Deja abierto el eco del Mac durante unos dos minutos.
echo [1/4] Enviando 100 pings al Mac. Espera hasta que termine...
echo ICMP - 100 intentos, espera maxima de 1000 ms por respuesta >> "%report%"
"%SystemRoot%\System32\PING.EXE" -4 -n 100 -w 1000 %mac% >> "%report%" 2>&1
echo UDP - 3 rondas de 300, umbral de espera de Enlace de 30 ms >> "%report%"
for /L %%I in (1,1,3) do (
    echo Ronda de Enlace %%I de 3...
    echo Ronda %%I >> "%report%"
    ".\enlace.exe" probe %mac% >> "%report%" 2>&1
)
echo.
"%SystemRoot%\System32\findstr.exe" /C:"RTT en microsegundos" "%report%"
if errorlevel 1 echo No hubo mediciones UDP validas. Comprueba el eco del Mac.
echo Informe guardado en "%CD%\%report%"
echo Comparte solo el archivo de resultados. Nunca compartas enlace.key.
popd
pause
exit /b 0

:missing
echo Coloca este archivo junto a enlace.exe y enlace.key en Enlace-0.3.0.
pause
exit /b 1

:error
echo No se pudo crear el informe. Comprueba la carpeta y vuelve a intentarlo.
popd
pause
exit /b 1

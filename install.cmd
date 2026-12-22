@echo off
rem SPDX-License-Identifier: GPL-3.0-or-later
rem GoodNewsScreenSaver - Copyright (c) 2026 Markus Debus
rem
rem install.cmd - installs GoodNewsScreenSaver for all users:
rem   1. closes the Windows screen saver settings and a running GoodNewsScreenSaver, if
rem      they are open (asks first)
rem   2. copies GoodNewsScreenSaver.scr to %SystemRoot%\System32 - administrator rights are
rem      requested automatically, for the copy only
rem   3. selects it as the screen saver of the current user and opens the
rem      Windows screen saver settings (this window closes at once)

setlocal EnableExtensions
set "NAME=GoodNewsScreenSaver"
set "SRC=%~dp0%NAME%.scr"
if not exist "%SRC%" set "SRC=%~dp0bin\x64\%NAME%.scr"
rem A 32-bit command prompt must use "Sysnative" to reach the real System32 folder.
set "SYSDIR=%SystemRoot%\System32"
if exist "%SystemRoot%\Sysnative\cmd.exe" set "SYSDIR=%SystemRoot%\Sysnative"
set "TARGET=%SYSDIR%\%NAME%.scr"

if /i "%~1"=="/elevated" goto :elevated

echo %NAME% - installation
echo.
if /i "%PROCESSOR_ARCHITECTURE%"=="x86" if not defined PROCESSOR_ARCHITEW6432 (
    echo ERROR: %NAME% needs a 64-bit version of Windows.
    goto :failed
)
if not exist "%SRC%" (
    echo ERROR: %NAME%.scr was not found next to this script.
    goto :failed
)
call :closeopen
if errorlevel 1 goto :failed

fltmc >nul 2>&1
if not errorlevel 1 (
    call :copyfile
    goto :verify
)
echo Requesting administrator rights to copy the file to %SystemRoot%\System32 ...
set "SCRIPT=%~f0"
powershell.exe -NoProfile -ExecutionPolicy Bypass -Command "try { $p = Start-Process -FilePath $env:SCRIPT -ArgumentList '/elevated' -Verb RunAs -Wait -PassThru; exit $p.ExitCode } catch { exit 1223 }" >nul 2>&1

:verify
rem Check the result instead of relying on exit codes (size and time stamp).
set "SRCINFO=" & set "DSTINFO="
for %%A in ("%SRC%") do set "SRCINFO=%%~zA %%~tA"
if exist "%TARGET%" for %%A in ("%TARGET%") do set "DSTINFO=%%~zA %%~tA"
if not "%SRCINFO%"=="%DSTINFO%" (
    echo ERROR: %SystemRoot%\System32\%NAME%.scr is missing or differs from the file in this folder.
    echo        Was the request for administrator rights cancelled?
    goto :failed
)

echo Installed: %SystemRoot%\System32\%NAME%.scr
echo Opening the Windows screen saver settings ...
rem Same call as "Install" in the context menu (path without quotes, as Windows does).
rem "start" does not wait until the dialog is closed. /d: otherwise the dialog would keep
rem this folder in use (as its working directory), so that it could not be deleted.
start "" /d "%SystemRoot%" "%SYSDIR%\rundll32.exe" desk.cpl,InstallScreenSaver %SystemRoot%\System32\%NAME%.scr
exit /b 0

rem ---------------------------------------------------------------------------
rem Elevated part (started with administrator rights)
rem ---------------------------------------------------------------------------
:elevated
call :copyfile
exit /b %errorlevel%

:copyfile
rem A copy that is still running (e.g. for another user) cannot be overwritten, but renamed.
del /f /q "%TARGET%.*.old" >nul 2>&1
if exist "%TARGET%" del /f /q "%TARGET%" >nul 2>&1
if exist "%TARGET%" move /y "%TARGET%" "%TARGET%.%RANDOM%.old" >nul 2>&1
copy /y "%SRC%" "%TARGET%" >nul
exit /b %errorlevel%

rem ---------------------------------------------------------------------------
rem Closes the Windows screen saver settings and a running %NAME%
rem (also its preview or settings window), after asking. Otherwise the file is in
rem use, and the Windows dialog would show the old version and save old choices.
rem Returns 1 if they are still open.
rem ---------------------------------------------------------------------------
:closeopen
set "PSFIND=$n = $env:NAME + '.scr'; function GetOpen { Get-CimInstance Win32_Process -ErrorAction SilentlyContinue | Where-Object { $_.Name -eq $n -or ($_.Name -eq 'rundll32.exe' -and $_.CommandLine -match 'desk\.cpl.*(screensaver|,1\s*$)') } }"
powershell.exe -NoProfile -ExecutionPolicy Bypass -Command "%PSFIND%; $p = @(GetOpen); if ($p.Count -eq 0) { exit 0 }; 'Still open:'; $p | ForEach-Object { if ($_.Name -eq 'rundll32.exe') { '  - Windows screen saver settings' } else { '  - ' + $env:NAME } } | Select-Object -Unique; exit 10" 2>nul
if not "%errorlevel%"=="10" exit /b 0
choice /c YN /m "Close and continue"
if errorlevel 2 (
    echo Cancelled. Nothing was changed.
    exit /b 1
)
powershell.exe -NoProfile -ExecutionPolicy Bypass -Command "%PSFIND%; foreach ($i in 1..3) { $p = @(GetOpen | Sort-Object { $_.Name -eq 'rundll32.exe' }); if ($p.Count -eq 0) { exit 0 }; foreach ($x in $p) { $q = Get-Process -Id $x.ProcessId -ErrorAction SilentlyContinue; if ($q) { if ($q.CloseMainWindow()) { [void]$q.WaitForExit(2000) }; if (-not $q.HasExited) { Stop-Process -InputObject $q -Force -ErrorAction SilentlyContinue; [void]$q.WaitForExit(2000) } } }; Start-Sleep -Milliseconds 300 }; if (@(GetOpen).Count) { exit 10 }" >nul 2>&1
if "%errorlevel%"=="10" (
    echo ERROR: they could not be closed. Please close them and run this script again.
    exit /b 1
)
echo.
exit /b 0

:failed
echo.
pause
exit /b 1

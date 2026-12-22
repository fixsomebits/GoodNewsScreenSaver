@echo off
rem SPDX-License-Identifier: GPL-3.0-or-later
rem GoodNewsScreenSaver - Copyright (c) 2026 Markus Debus
rem
rem uninstall.cmd - removes GoodNewsScreenSaver (closes the Windows screen saver settings and
rem a running GoodNewsScreenSaver first, if they are open - asks before):
rem   1. deactivates it, if it is the active screen saver of the current user
rem   2. deletes the file in %SystemRoot%\System32 - administrator rights are
rem      requested automatically
rem   3. deletes the settings of the current user, if wanted

setlocal EnableExtensions
set "NAME=GoodNewsScreenSaver"
rem A 32-bit command prompt must use "Sysnative" to reach the real System32 folder.
set "SYSDIR=%SystemRoot%\System32"
if exist "%SystemRoot%\Sysnative\cmd.exe" set "SYSDIR=%SystemRoot%\Sysnative"
set "TARGET=%SYSDIR%\%NAME%.scr"

if /i "%~1"=="/elevated" goto :elevated

echo %NAME% - uninstallation
echo.
call :closeopen
if errorlevel 1 (
    echo.
    pause
    exit /b 1
)

rem --- 1. Deactivate ---
rem Windows often stores the path in the short 8.3 form, "dir /b" returns the long name.
set "CUR="
for /f "tokens=2,*" %%A in ('reg query "HKCU\Control Panel\Desktop" /v SCRNSAVE.EXE 2^>nul ^| find /i "SCRNSAVE.EXE"') do set "CUR=%%B"
set "OURS="
if defined CUR (
    for %%F in ("%CUR%") do if /i "%%~nxF"=="%NAME%.scr" set "OURS=1"
    for /f "delims=" %%L in ('dir /b "%CUR%" 2^>nul') do if /i "%%L"=="%NAME%.scr" set "OURS=1"
)
if defined OURS (
    reg delete "HKCU\Control Panel\Desktop" /v SCRNSAVE.EXE /f >nul 2>&1
    echo Screen saver deactivated.
)

rem --- 2. Delete the file ---
if not exist "%TARGET%" (
    echo Not installed: %SystemRoot%\System32\%NAME%.scr
    goto :settings
)
fltmc >nul 2>&1
if not errorlevel 1 (
    call :deletefile
    goto :check
)
echo Requesting administrator rights to delete the file from %SystemRoot%\System32 ...
set "SCRIPT=%~f0"
powershell.exe -NoProfile -ExecutionPolicy Bypass -Command "try { $p = Start-Process -FilePath $env:SCRIPT -ArgumentList '/elevated' -Verb RunAs -Wait -PassThru; exit $p.ExitCode } catch { exit 1223 }" >nul 2>&1

:check
if exist "%TARGET%" (
    echo ERROR: %SystemRoot%\System32\%NAME%.scr could not be deleted.
    echo        Was the request for administrator rights cancelled?
    echo.
    pause
    exit /b 1
)
echo Deleted: %SystemRoot%\System32\%NAME%.scr

:settings
rem --- 3. Settings of the current user (optional) ---
set "FOUND="
reg query "HKCU\Software\fixsomebits\%NAME%" >nul 2>&1
if not errorlevel 1 set "FOUND=1"
if exist "%LOCALAPPDATA%\GoodNewsScreenSaver\" set "FOUND=1"
if not defined FOUND goto :done
echo.
choice /c YN /m "Also delete your settings and the news cache"
if errorlevel 2 goto :done
reg delete "HKCU\Software\fixsomebits\%NAME%" /f >nul 2>&1
if exist "%LOCALAPPDATA%\GoodNewsScreenSaver\" rd /s /q "%LOCALAPPDATA%\GoodNewsScreenSaver" >nul 2>&1
echo Settings deleted.

:done
echo.
echo Done.
echo.
pause
exit /b 0

rem ---------------------------------------------------------------------------
rem Elevated part (started with administrator rights)
rem ---------------------------------------------------------------------------
:elevated
call :deletefile
if exist "%TARGET%" exit /b 1
exit /b 0

:deletefile
del /f /q "%TARGET%.*.old" >nul 2>&1
del /f /q "%TARGET%" >nul 2>&1
rem A copy that is still running (e.g. for another user) cannot be deleted, but renamed.
rem The .old file is removed next time.
if exist "%TARGET%" move /y "%TARGET%" "%TARGET%.%RANDOM%.old" >nul 2>&1
exit /b 0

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

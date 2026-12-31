@echo off
setlocal EnableExtensions DisableDelayedExpansion
title Kerosene Fork Updater (Tequila)
set "SRC=%~dp0"
if "%SRC:~-1%"=="\" set "SRC=%SRC:~0,-1%"
set "MEMO=%LOCALAPPDATA%\Kerosene\installer-tequila-folder.txt"
set "TARGET="

echo ========================================================================
echo   Kerosene Fork One-Click Updater for Tequila
echo   Kerosene 0.15.6 PC beta 16
echo ========================================================================
echo.
if exist "%SRC%\Kerosene.asi" if exist "%SRC%\Kerosene\vehicles.txt" if exist "%SRC%\vicehook\ViceHook.dll" if exist "%SRC%\vicehook\xinput1_4.dll" goto files_ok
echo [ERROR] Kerosene.asi and the Kerosene and vicehook folders were not found next to this script.
echo         EXTRACT the whole zip first, then double-click this file in the extracted folder.
goto failed
:files_ok

rem ---- 1. A running Tequila says where it is; then it has to be closed ----------------------------
for /f "delims=" %%P in ('powershell -NoProfile -NonInteractive -Command "(Get-Process -Name 'tequila*' -ErrorAction SilentlyContinue).Path" 2^>nul ^<nul') do call :check "%%~dpP."
:running
tasklist /nh /fi "imagename eq tequila.exe" 2>nul <nul | find /i "tequila.exe" >nul
if errorlevel 1 goto closed
echo [!] Tequila is running. Close the game completely, then press Enter here.
set "WAITED="
set /p "WAITED="
goto running
:closed

rem ---- 2. Find it: last time's folder, where launchers put it, then the usual places ---------------
if defined TARGET goto found
if not exist "%MEMO%" goto no_memo
set "M="
set /p M=<"%MEMO%"
if not defined M goto no_memo
set "M=%M:"=%"
if defined M call :check "%M%"
if defined TARGET goto found
:no_memo
call :check "%LOCALAPPDATA%\tequila"
if defined TARGET goto found
echo Looking for Tequila...
for %%R in ("%USERPROFILE%\Desktop" "%USERPROFILE%\Downloads" "%USERPROFILE%\Documents" "C:" "D:" "E:" "F:" "G:") do if exist "%%~R\" call :scan "%%~R"
if defined TARGET goto found

:ask
echo.
echo Couldn't find Tequila by itself. Drag tequila.exe (or its folder) onto this window and press Enter.
echo Just Enter: stop, nothing is changed.
set "INPUT="
set /p "INPUT=Tequila: "
if not defined INPUT goto stopped
set "INPUT=%INPUT:"=%"
if not defined INPUT goto stopped
call :check "%INPUT%"
if defined TARGET goto found
echo [ERROR] There is no tequila.exe there.
goto ask

:found
set "MODS=%TARGET%\mods"
echo Found Tequila:
echo   %TARGET%
echo.
set "CONFIRM="
set /p "CONFIRM=Press Enter to update here (or type C to choose a different folder): "
if /i not "%CONFIRM%"=="C" goto go
set "TARGET="
goto ask
:go

rem ---- 3. Keep a copy of what's there --------------------------------------------------------------
set "BACKUP=%TARGET%\Kerosene-backup\before-update"
if not exist "%MODS%\Kerosene.asi" goto no_backup
if not exist "%BACKUP%\" mkdir "%BACKUP%"
copy /y "%MODS%\Kerosene.asi" "%BACKUP%\Kerosene.asi" >nul
if errorlevel 1 goto backup_failed
if not exist "%MODS%\Kerosene\" goto backed_up
robocopy "%MODS%\Kerosene" "%BACKUP%\Kerosene" /E /R:1 /W:1 >nul
if errorlevel 8 goto backup_failed
:backed_up
echo [OK] The version you had is kept in:
echo      %BACKUP%
:no_backup

rem ---- 4. No settings here yet: offer the ones from larp-more-better ---------------------------------
if exist "%MODS%\Kerosene\settings.ini" goto have_settings
set "L="
if not exist "%LOCALAPPDATA%\Kerosene\installer-larp-folder.txt" goto have_settings
set /p L=<"%LOCALAPPDATA%\Kerosene\installer-larp-folder.txt"
if not defined L goto have_settings
set "L=%L:"=%"
if not defined L goto have_settings
if not exist "%L%\mods\Kerosene\settings.ini" goto have_settings
echo.
echo Kerosene has no settings in Tequila yet, but it has in:
echo   %L%
set "BRING="
set /p "BRING=Press Enter to bring your keybinds, settings and saved things over (or type N): "
if /i "%BRING%"=="N" goto have_settings
robocopy "%L%\mods\Kerosene" "%MODS%\Kerosene" /E /R:1 /W:1 >nul
if errorlevel 8 goto copy_failed
echo [OK] Brought over. The ones in larp-more-better stay as they are.
:have_settings

rem ---- 5. The new files (settings.ini and what you saved aren't in the zip, so they stay) ------------
if not exist "%MODS%\" mkdir "%MODS%"
rem ViceHook, which runs Kerosene, and beside tequila.exe its small loader, which starts it.
set "VH_KEEP=%BACKUP%"
call :vicehook "%SRC%\vicehook\ViceHook.dll" "%MODS%\ViceHook.dll" "ViceHook.dll in mods"
if errorlevel 1 goto copy_failed
call :vicehook "%SRC%\vicehook\xinput1_4.dll" "%TARGET%\xinput1_4.dll" "xinput1_4.dll beside tequila.exe"
if errorlevel 1 goto copy_failed
copy /y "%SRC%\Kerosene.asi" "%MODS%\Kerosene.asi" >nul
if errorlevel 1 goto copy_failed
robocopy "%SRC%\Kerosene" "%MODS%\Kerosene" /E /IS /R:1 /W:1 >nul
if errorlevel 8 goto copy_failed
if not exist "%LOCALAPPDATA%\Kerosene\" mkdir "%LOCALAPPDATA%\Kerosene"
>"%MEMO%" echo "%TARGET%"
echo.
echo [OK] Kerosene 0.15.6 PC beta 16 is in Tequila.

echo.
echo Start the game from Tequila and press F4 (or RB / R1 + D-pad Left).
echo Tequila keeps F5 to F10 for itself: a hotkey you had on one of those gets another key.
echo.
pause
exit /b 0

:backup_failed
echo [ERROR] Couldn't keep a copy of the version you have, so nothing was changed.
goto failed
:copy_failed
echo [ERROR] Some files could not be copied. Make sure the game is closed, then run this again.
:failed
echo.
pause
exit /b 1
:stopped
echo Nothing was changed.
pause
exit /b 1

rem ---- %1: tequila.exe, its folder, its mods folder, or the folder above a bin with it. Sets TARGET ----
:check
if defined TARGET exit /b 0
if "%~1"=="" exit /b 0
set "D=%~f1"
if /i "%~nx1"=="tequila.exe" set "D=%~dp1"
if "%D:~-1%"=="\" set "D=%D:~0,-1%"
if exist "%D%\tequila.exe" set "TARGET=%D%"
if defined TARGET exit /b 0
if exist "%D%\bin\tequila.exe" set "TARGET=%D%\bin"
if defined TARGET exit /b 0
if /i "%~nx1"=="mods" if exist "%D%\..\tequila.exe" for %%I in ("%D%\..") do set "TARGET=%%~fI"
exit /b 0
:scan
if defined TARGET exit /b 0
for /d %%A in ("%~1\*") do if not defined TARGET call :scan_in "%%~fA"
exit /b 0
:scan_in
call :check "%~1"
if defined TARGET exit /b 0
for /d %%B in ("%~1\*") do if not defined TARGET call :check "%%~fB"
exit /b 0

rem ---- ViceHook's file %1 (from the zip) to %2, called %3 on screen ----------------------------------------
rem What was there is kept. A newer one stays, and so does one that isn't ViceHook's own (another mod's, or VISE's
rem stand-in for it): nothing of theirs is ever replaced. errorlevel 1: it couldn't be copied.
:vicehook
set "VH_FROM=%~1"
set "VH_TO=%~2"
if not exist "%VH_TO%" goto vh_copy
fc /b "%VH_FROM%" "%VH_TO%" >nul 2>&1 && exit /b 0
powershell -NoProfile -NonInteractive -Command "try { $b=[IO.File]::ReadAllBytes($env:VH_TO); if ([Text.Encoding]::ASCII.GetString($b).Contains('vise_compat_vicehook_init') -or -not [Text.Encoding]::Unicode.GetString($b).Contains('ViceHook')) { exit 12 }; $v={ param($f) $m=[regex]::Match([string](Get-Item -LiteralPath $f).VersionInfo.ProductVersion,'\d+\.\d+\.\d+'); if ($m.Success) { [version]$m.Value } else { [version]'0.0.0' } }; if ((& $v $env:VH_TO) -gt (& $v $env:VH_FROM)) { exit 11 }; exit 10 } catch { exit 12 }" >nul 2>&1 <nul
if errorlevel 12 goto vh_theirs
if errorlevel 11 goto vh_newer
if not errorlevel 10 goto vh_theirs
if not exist "%VH_KEEP%\" mkdir "%VH_KEEP%"
copy /y "%VH_TO%" "%VH_KEEP%\%~nx2" >nul
if errorlevel 1 exit /b 1
:vh_copy
copy /y "%VH_FROM%" "%VH_TO%" >nul
if errorlevel 1 exit /b 1
echo [OK] %~3: ViceHook {VICEHOOK}
exit /b 0
:vh_newer
echo [OK] %~3: yours is newer than ViceHook {VICEHOOK}, so it stays
exit /b 0
:vh_theirs
echo [NOTE] %~3 isn't ViceHook's own (another mod's, such as VISE's?), so it stays as it is.
echo        Kerosene doesn't start? Then run the official Kerosene's install.bat, which can replace it.
exit /b 0

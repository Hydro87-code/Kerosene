@echo off
setlocal EnableExtensions EnableDelayedExpansion
title Kerosene Fork Updater (larp-more-better)

set "SRC=%~dp0"
if "%SRC:~-1%"=="\" set "SRC=%SRC:~0,-1%"

echo ========================================================================
echo   Kerosene Fork One-Click Updater for larp-more-better
echo   Kerosene 0.15.6 PC beta 13
echo ========================================================================
echo.

if not exist "%SRC%\Kerosene.asi" (
    echo [ERROR] Kerosene.asi was not found next to this script.
    echo         Make sure you EXTRACTED the whole zip before double-clicking!
    echo.
    pause
    exit /b 1
)

rem ---- 1. Make sure the game is closed ----------------------------------------------------------
:check_running
set "RUNNING="
for %%P in (larp.exe larp-znver5.exe) do (
    tasklist /FI "IMAGENAME eq %%P" 2>nul | findstr /I "%%P" >nul && set "RUNNING=%%P"
)
if defined RUNNING (
    echo [!] GTA VI ^(!RUNNING!^) is currently running.
    echo     Please close the game completely, then press any key to continue...
    pause >nul
    goto check_running
)

rem ---- 2. Auto-detect larp-more-better folder ---------------------------------------------------
set "TARGET="

rem 2a. Check Kerosene's own saved larp folder record first
set "SAVED_REC=%LOCALAPPDATA%\Kerosene\installer-larp-folder.txt"
if exist "%SAVED_REC%" (
    for /f "usebackq delims=" %%L in ("%SAVED_REC%") do (
        set "CAND=%%~L"
        call :check_lmb "!CAND!"
        if defined TARGET goto found_target
    )
)

rem 2b. Scan common install locations (Desktop, Downloads, Documents, drive roots)
for %%R in ("%USERPROFILE%\Desktop" "%USERPROFILE%\Downloads" "%USERPROFILE%\Documents" "C:\" "D:\" "E:\" "F:\" "G:\") do (
    if exist "%%~R" (
        for /d %%D in ("%%~R\*") do (
            call :check_lmb "%%~fD"
            if defined TARGET goto found_target
            for /d %%S in ("%%~fD\*") do (
                call :check_lmb "%%~fS"
                if defined TARGET goto found_target
            )
        )
    )
)

rem ---- 3. Ask user if not auto-detected ---------------------------------------------------------
:ask_path
echo Could not automatically find your larp-more-better folder.
echo.
echo Drag and drop your larp-more-better folder (or larp.exe / mods folder)
echo onto this window and press Enter:
echo.
set "INPUT="
set /p "INPUT=Folder path: "
if not defined INPUT goto ask_path
set "INPUT=%INPUT:"=%"
if "%INPUT:~-1%"=="\" set "INPUT=%INPUT:~0,-1%"

rem Handle if user dropped larp.exe, bin\, or mods\
if /i "%INPUT:~-4%"==".exe" for %%I in ("%INPUT%") do set "INPUT=%%~dpI"
if "%INPUT:~-1%"=="\" set "INPUT=%INPUT:~0,-1%"
for %%I in ("%INPUT%") do set "LEAF=%%~nxI"
if /i "%LEAF%"=="bin" for %%I in ("%INPUT%\..") do set "INPUT=%%~fI"
if /i "%LEAF%"=="mods" for %%I in ("%INPUT%\..") do set "INPUT=%%~fI"

if not exist "%INPUT%" (
    echo [ERROR] Folder not found: %INPUT%
    echo.
    goto ask_path
)
set "TARGET=%INPUT%"

:found_target
set "MODS=%TARGET%\mods"
echo Found larp-more-better folder:
echo   %TARGET%
echo.
echo Target mods folder:
echo   %MODS%
echo.
set "CONFIRM="
set /p "CONFIRM=Press Enter to update here (or type C to choose a different folder): "
if /i "%CONFIRM%"=="C" (
    set "TARGET="
    echo.
    goto ask_path
)

if not exist "%MODS%" mkdir "%MODS%"

rem ---- 4. Back up existing Kerosene.asi ---------------------------------------------------------
if exist "%MODS%\Kerosene.asi" (
    set "BACKUP=%TARGET%\Kerosene-backup"
    if not exist "!BACKUP!" mkdir "!BACKUP!"
    copy /Y "%MODS%\Kerosene.asi" "!BACKUP!\Kerosene.asi.prev" >nul
    echo [OK] Backed up your previous Kerosene.asi to:
    echo      !BACKUP!\Kerosene.asi.prev
)

rem ---- 5. Install updated Kerosene.asi and Kerosene\ data files ---------------------------------
echo.
echo Copying Kerosene.asi...
copy /Y "%SRC%\Kerosene.asi" "%MODS%\Kerosene.asi" >nul
if errorlevel 1 (
    echo [ERROR] Could not copy Kerosene.asi. Make sure the game is closed and not read-only.
    pause
    exit /b 1
)

if exist "%SRC%\Kerosene" (
    echo Updating Kerosene data files ^(keeps your settings.ini, saved vehicles, outfits, themes^)...
    if not exist "%MODS%\Kerosene" mkdir "%MODS%\Kerosene"
    xcopy "%SRC%\Kerosene\*" "%MODS%\Kerosene\" /E /Y /I /Q >nul
    if errorlevel 1 (
        echo [WARN] Some data files could not be copied. Try copying the Kerosene folder manually.
    )
)

rem Remember folder for future one-click updates
if not exist "%LOCALAPPDATA%\Kerosene" mkdir "%LOCALAPPDATA%\Kerosene"
> "%SAVED_REC%" echo "%TARGET%"

echo.
if not exist "%MODS%\ViceHook.dll" (
    echo [NOTE] ViceHook.dll was not found in %MODS%.
    echo        If you haven't installed Kerosene 0.15.6-alpha before, also copy
    echo        ViceHook.dll ^(0.38.1^) from ACDevkit/Kerosene v0.15.6-alpha into %MODS%.
    echo.
)

echo ========================================================================
echo   UPDATE COMPLETE!
echo ========================================================================
echo.
echo Start GTA VI through larp-more-better and press F4 ^(or RB + D-pad Left^):
echo   - Vehicle ^> Variants ^& Presets  ^(also in Vehicle Modifications^)
echo   - Mod Shop ^> Replace a Garage Vehicle
echo   - Player ^> Heal ^& Restore Vitals, and Noclip on the controller
echo.
pause
exit /b 0

:check_lmb
set "D=%~1"
if "%D%"=="" exit /b 0
if "%D:~-1%"=="\" set "D=%D:~0,-1%"
if not exist "%D%\bin\larp*.exe" exit /b 0
rem Prefer explicit larp-more-better markers or existing Kerosene install
findstr /b /i /l /c:"larp-more-better" /c:"LarpMoreBetter" /c:"# larp-more-better" /c:"# LarpMoreBetter" "%D%\BUILD.txt" "%D%\bin\BUILD.txt" "%D%\README.md" >nul 2>&1 && (
    set "TARGET=%D%"
    exit /b 0
)
if exist "%D%\mods\Kerosene.asi" (
    set "TARGET=%D%"
    exit /b 0
)
exit /b 0

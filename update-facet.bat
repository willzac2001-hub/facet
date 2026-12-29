@echo off
setlocal EnableExtensions
title Update Facet
rem Gets the newest Facet from GitHub and puts it in place. Saves, settings and projects are kept.
rem Put this in your Facet folder and double-click it. Anywhere else, it installs Facet into a new "Facet" folder beside it.
set "REPO=https://github.com/willzac2001-hub/facet/releases/latest/download"
set "HERE=%~dp0"
set "TO=%HERE%Facet"
if exist "%HERE%facet\facet.exe" set "TO=%HERE%facet"
if exist "%HERE%facet.exe" set "TO=%HERE:~0,-1%"
if exist "%TO%\.git" set "TO=%HERE%Facet-app"
set "TMPF=%TEMP%\facet-update-%RANDOM%%RANDOM%"
set "CURL=%SystemRoot%\System32\curl.exe"
set "TAR=%SystemRoot%\System32\tar.exe"
set "OLD="
if exist "%TO%\VERSION" set /p OLD=<"%TO%\VERSION"

echo.
echo   Facet folder: "%TO%"
if defined OLD echo   You have:     %OLD%
if not exist "%CURL%" goto oldwindows
if not exist "%TAR%" goto oldwindows
mkdir "%TMPF%" 2>nul

:closed
tasklist /fi "imagename eq facet.exe" 2>nul | find /i "facet.exe" >nul
if errorlevel 1 goto download
if defined FACET_QUIET goto download
echo.
echo   Facet is open. Close it, then press a key here.
pause >nul
goto closed

:download
echo.
echo   Downloading the newest build...
"%CURL%" -fL --retry 3 --connect-timeout 20 --progress-bar -o "%TMPF%\facet.zip" "%REPO%/facet-windows.zip"
if errorlevel 1 goto nonet
"%TAR%" -xf "%TMPF%\facet.zip" -C "%TMPF%"
if errorlevel 1 goto broken
if not exist "%TMPF%\facet\facet.exe" goto broken
set "NEW="
set /p NEW=<"%TMPF%\facet\VERSION"

rem Keep the build being replaced, so "Switch back" in Facet still works
if not defined OLD goto install
if "%OLD%"=="%NEW%" goto install
if exist "%TO%\backup" rmdir /s /q "%TO%\backup"
robocopy "%TO%" "%TO%\backup\files" facet.exe VERSION README.md CHANGELOG.md CMakeLists.txt /njh /njs /nfl /ndl /np >nul
for %%D in (src demos shaders tools third_party) do if exist "%TO%\%%D" robocopy "%TO%\%%D" "%TO%\backup\files\%%D" /e /njh /njs /nfl /ndl /np >nul
<nul set /p "=%OLD%" >"%TO%\backup\version.txt"

:install
echo   Installing %NEW%...
robocopy "%TMPF%\facet" "%TO%" /e /xd "%TMPF%\facet\projects" /xf update-facet.bat /r:5 /w:1 /njh /njs /nfl /ndl /np >nul
if errorlevel 8 goto cantwrite
rem Projects you have are never replaced, only missing samples are added
robocopy "%TMPF%\facet\projects" "%TO%\projects" /e /xc /xn /xo /njh /njs /nfl /ndl /np >nul
if not exist "%TO%\update-facet.bat" copy /y "%TMPF%\facet\update-facet.bat" "%TO%\" >nul 2>nul
rmdir /s /q "%TMPF%" 2>nul
echo.
echo   Done. Facet is now %NEW%.
if defined FACET_QUIET exit /b 0
echo   Starting it...
start "" /d "%TO%" "%TO%\facet.exe" %*
timeout /t 4 >nul
exit /b 0

:nonet
echo.
echo   Could not download from GitHub. Check your internet, or a firewall or antivirus may be blocking it.
goto stop
:broken
echo.
echo   The download was damaged. Nothing was changed. Run this again.
goto stop
:cantwrite
echo.
echo   Could not write to the Facet folder. Close Facet, and move the folder somewhere like Documents
echo   or Desktop if it is in Program Files. Then run this again.
goto stop
:oldwindows
echo.
echo   This needs Windows 10 or 11. You can also download facet-windows.zip from
echo   https://github.com/willzac2001-hub/facet/releases/latest
:stop
rmdir /s /q "%TMPF%" 2>nul
echo.
if not defined FACET_QUIET pause
exit /b 1

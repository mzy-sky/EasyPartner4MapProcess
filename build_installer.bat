@echo off
rem ============================================================
rem  Build the installer package (NSIS)
rem  Requires: tools\nsis_conda\NSIS\Bin\makensis.exe
rem  Output:   dist\EP4MP_Setup_v1.0.0.exe (release build, license enforced)
rem ============================================================
setlocal
rem Release build first: license verification enforced in the packaged exe
call "%~dp0build.bat" release
if errorlevel 1 (
    echo [ERROR] Release build failed
    exit /b 1
)
rem Locate makensis: NSIS_MAKENSIS env var > bundled tools\nsis_conda > PATH
set "MAKENSIS="
if defined NSIS_MAKENSIS set "MAKENSIS=%NSIS_MAKENSIS%"
if not defined MAKENSIS if exist "%~dp0tools\nsis_conda\NSIS\Bin\makensis.exe" set "MAKENSIS=%~dp0tools\nsis_conda\NSIS\Bin\makensis.exe"
if not defined MAKENSIS (
    for /f "delims=" %%M in ('where makensis.exe 2^>nul') do if not defined MAKENSIS set "MAKENSIS=%%M"
)
if not defined MAKENSIS (
    echo [ERROR] makensis.exe not found - install NSIS 3 and add it to PATH,
    echo         or set NSIS_MAKENSIS to the full path of makensis.exe
    exit /b 1
)
if not exist bin\EP4MP.exe (
    echo [ERROR] bin\EP4MP.exe not found, run build.bat first
    exit /b 1
)
if not exist asset\icon.ico (
    echo [ERROR] asset\icon.ico not found, run tools\make_icon.ps1 first
    exit /b 1
)
if not exist dist mkdir dist
"%MAKENSIS%" "%~dp0installer\installer.nsi"
if errorlevel 1 (
    echo [ERROR] Installer build failed
    exit /b 1
)
echo [DONE] Installer generated in dist\
endlocal
exit /b 0

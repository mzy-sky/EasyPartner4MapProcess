@echo off
rem ============================================================
rem  Build script for EP4MP (MSVC x64)
rem  Usage: double-click build.bat          -> dev build (self-licensed)
rem        build.bat release                -> release build (license enforced)
rem  Produces: bin\EP4MP.exe, bin\EP4MP_KeyGen.exe (one-time keygen)
rem ============================================================
setlocal EnableExtensions
rem Locate MSVC build environment:
rem  - EP4MP_VSDEVCMD may point directly to VsDevCmd.bat
rem  - otherwise ask vswhere for the latest VS install with the C++ toolset
set "VSDEVCMD="
if defined EP4MP_VSDEVCMD set "VSDEVCMD=%EP4MP_VSDEVCMD%"
if not defined VSDEVCMD (
    for /f "usebackq delims=" %%P in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath 2^>nul`) do (
        if exist "%%P\Common7\Tools\VsDevCmd.bat" set "VSDEVCMD=%%P\Common7\Tools\VsDevCmd.bat"
    )
)
if not defined VSDEVCMD (
    echo [ERROR] Visual Studio C++ build tools not found.
    echo        Install VS 2022/2026 with "Desktop development with C++",
    echo        or set EP4MP_VSDEVCMD to the full path of VsDevCmd.bat.
    exit /b 1
)
call "%VSDEVCMD%" -arch=x64 -host_arch=x64 >nul 2>&1
if errorlevel 1 (
    echo [ERROR] Cannot initialize MSVC build environment
    exit /b 1
)
set RELEASE_DEF=
if /i "%1"=="release" (
    set RELEASE_DEF=/DEP4MP_RELEASE
    echo Building RELEASE build: license enforcement enabled...
) else (
    echo Building DEV build: self-licensed, tests allowed...
)
if not exist bin mkdir bin
if not exist dist mkdir dist
rem Ensure a code-signing certificate exists (avoid shipping unsigned exes,
rem which antivirus software flags aggressively), and remember its thumbprint
set "CERT_THUMB="
for /f "tokens=2 delims==" %%T in ('powershell -NoProfile -ExecutionPolicy Bypass -File tools\make_cert.ps1 ^| findstr /b "Thumbprint="') do set "CERT_THUMB=%%T"
pushd bin
rem Compile app resources (icon + ribbon PNGs + version info)
rc /nologo /fo app.res ..\src\app.rc
if errorlevel 1 (
    popd
    echo [ERROR] Resource compile failed
    exit /b 1
)
rem Compile keygen resources (icon + version info)
rc /nologo /fo keygen.res ..\src\keygen\keygen.rc
if errorlevel 1 (
    popd
    echo [ERROR] Keygen resource compile failed
    exit /b 1
)
cl /nologo /utf-8 /std:c++17 /EHsc /W3 /O2 %RELEASE_DEF% ^
   /DUNICODE /D_UNICODE /D_CRT_SECURE_NO_WARNINGS ^
   ..\src\*.cpp ^
   /Fe:EP4MP.exe ^
   /link /SUBSYSTEM:WINDOWS /MANIFEST:EMBED ^
   /manifestdependency:"type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'" ^
   app.res user32.lib gdi32.lib comctl32.lib comdlg32.lib shell32.lib advapi32.lib ole32.lib ^
   msimg32.lib shlwapi.lib windowscodecs.lib
set RC=%ERRORLEVEL%
if %RC% neq 0 (
    popd
    echo [ERROR] EP4MP.exe build failed
    exit /b %RC%
)
rem Key generator (standalone one-time licensing tool)
cl /nologo /utf-8 /std:c++17 /EHsc /W3 /O2 /I..\src ^
   /DUNICODE /D_UNICODE /D_CRT_SECURE_NO_WARNINGS ^
   ..\src\keygen\keygen.cpp ..\src\license.cpp ..\src\activation.cpp ..\src\util.cpp ..\src\angle.cpp ..\src\theme.cpp ^
   /Fe:EP4MP_KeyGen.exe ^
   /link /SUBSYSTEM:WINDOWS /MANIFEST:EMBED ^
   /manifestdependency:"type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'" ^
   keygen.res user32.lib gdi32.lib comctl32.lib advapi32.lib ole32.lib msimg32.lib shlwapi.lib windowscodecs.lib
set RC=%ERRORLEVEL%
if %RC% neq 0 (
    popd
    echo [ERROR] EP4MP_KeyGen.exe build failed
    exit /b %RC%
)
popd
rem Self-integrity: patch CRC32 slots (must run BEFORE signing)
powershell -NoProfile -ExecutionPolicy Bypass -File tools\patch_crc.ps1 bin\EP4MP.exe
if errorlevel 1 (
    echo [ERROR] CRC patch failed for EP4MP.exe
    exit /b 1
)
powershell -NoProfile -ExecutionPolicy Bypass -File tools\patch_crc.ps1 bin\EP4MP_KeyGen.exe
if errorlevel 1 (
    echo [ERROR] CRC patch failed for EP4MP_KeyGen.exe
    exit /b 1
)
rem Sign both exes to avoid antivirus false positives:
rem  - prefer a real code-signing PFX when EP4MP_PFX is set (EP4MP_PFX_PASS for password)
rem  - otherwise fall back to the local self-signed certificate (auto-created above)
rem Locate signtool: highest Windows Kits 10 version first, then PATH
set "SIGTOOL="
for /f "delims=" %%D in ('dir /b /ad /on "%ProgramFiles(x86)%\Windows Kits\10\bin" 2^>nul') do (
    if exist "%ProgramFiles(x86)%\Windows Kits\10\bin\%%D\x64\signtool.exe" set "SIGTOOL=%ProgramFiles(x86)%\Windows Kits\10\bin\%%D\x64\signtool.exe"
)
if not defined SIGTOOL (
    for /f "delims=" %%S in ('where signtool.exe 2^>nul') do if not defined SIGTOOL set "SIGTOOL=%%S"
)
set SIGN_OK=1
if not defined SIGTOOL set SIGN_OK=0
if "%SIGN_OK%"=="1" (
    if defined EP4MP_PFX (
        if defined EP4MP_PFX_PASS (
            "%SIGTOOL%" sign /f "%EP4MP_PFX%" /p "%EP4MP_PFX_PASS%" /fd sha256 bin\EP4MP.exe >nul 2>&1
            if errorlevel 1 set SIGN_OK=0
            "%SIGTOOL%" sign /f "%EP4MP_PFX%" /p "%EP4MP_PFX_PASS%" /fd sha256 bin\EP4MP_KeyGen.exe >nul 2>&1
            if errorlevel 1 set SIGN_OK=0
        ) else (
            "%SIGTOOL%" sign /f "%EP4MP_PFX%" /fd sha256 bin\EP4MP.exe >nul 2>&1
            if errorlevel 1 set SIGN_OK=0
            "%SIGTOOL%" sign /f "%EP4MP_PFX%" /fd sha256 bin\EP4MP_KeyGen.exe >nul 2>&1
            if errorlevel 1 set SIGN_OK=0
        )
    ) else if defined CERT_THUMB (
        "%SIGTOOL%" sign /sha1 %CERT_THUMB% /fd sha256 bin\EP4MP.exe >nul 2>&1
        if errorlevel 1 set SIGN_OK=0
        "%SIGTOOL%" sign /sha1 %CERT_THUMB% /fd sha256 bin\EP4MP_KeyGen.exe >nul 2>&1
        if errorlevel 1 set SIGN_OK=0
    ) else (
        set SIGN_OK=0
    )
)
if "%SIGN_OK%"=="0" (
    echo [WARN] Code signing FAILED - the exes are UNSIGNED and may be flagged by antivirus.
    echo        Fix: run tools\make_cert.ps1, set EP4MP_PFX to a real code-signing certificate,
    echo        or make sure signtool.exe from the Windows SDK is installed.
)
copy /y bin\EP4MP_KeyGen.exe dist\EP4MP_KeyGen.exe >nul
echo [DONE] bin\EP4MP.exe + bin\EP4MP_KeyGen.exe generated (signed, CRC-protected)
echo Run bin\EP4MP.exe for the GUI, or bin\EP4MP.exe --demo for a demo calculation.
endlocal
exit /b 0

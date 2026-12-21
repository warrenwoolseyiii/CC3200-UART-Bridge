@echo off
setlocal
cd /d "%~dp0.."

set "VS="
"C:\Program Files (x86)\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -property installationPath > "%TEMP%\vswhere_out.txt" 2>nul
for /f "usebackq delims=" %%i in ("%TEMP%\vswhere_out.txt") do set "VS=%%i"
del "%TEMP%\vswhere_out.txt" 2>nul

if defined VS goto :vsfound
echo ERROR: Visual Studio Build Tools not found via vswhere.
exit /b 1
:vsfound

set "VCVARS=%VS%\VC\Auxiliary\Build\vcvars64.bat"
if exist "%VCVARS%" goto :vcfound
echo ERROR: vcvars64.bat not found at %VCVARS%
exit /b 1
:vcfound

call "%VCVARS%" >nul

if not exist build\host mkdir build\host

cl /nologo /W4 /WX /I. /Fo:build\host\ /Fe:build\host\test_ringbuf.exe ringbuf.c test\test_ringbuf.c
if errorlevel 1 goto :compilefail

cl /nologo /W4 /WX /I. /Fo:build\host\ /Fe:build\host\test_escape.exe escape.c test\test_escape.c
if errorlevel 1 goto :compilefail

cl /nologo /W4 /WX /I. /Fo:build\host\ /Fe:build\host\test_config_codec.exe config_codec.c test\test_config_codec.c
if errorlevel 1 goto :compilefail

cl /nologo /W4 /WX /I. /Fo:build\host\ /Fe:build\host\test_command.exe command.c stats.c test\test_command.c
if errorlevel 1 goto :compilefail

cl /nologo /W4 /WX /I. /Fo:build\host\ /Fe:build\host\test_bridge.exe bridge.c escape.c command.c stats.c test\test_bridge.c
if errorlevel 1 goto :compilefail

build\host\test_ringbuf.exe
if errorlevel 1 goto :runfail

build\host\test_escape.exe
if errorlevel 1 goto :runfail

build\host\test_config_codec.exe
if errorlevel 1 goto :runfail

build\host\test_command.exe
if errorlevel 1 goto :runfail

build\host\test_bridge.exe
if errorlevel 1 goto :runfail

exit /b 0
:compilefail
echo ERROR: MSVC compilation failed.
exit /b 1
:runfail
echo ERROR: test failed.
exit /b 1

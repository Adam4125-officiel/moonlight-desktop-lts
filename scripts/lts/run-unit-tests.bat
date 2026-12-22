@echo off
setlocal enableDelayedExpansion

rem Builds and runs our unit tests: every tests\lts\<name>\<name>.pro. A new suite needs no change here if its project
rem has CONFIG += testcase. Run it after setup-deps.ps1, with the bin folder of an x64 Qt in PATH.

set ROOT=%~dp0..\..
call "%ROOT%\scripts\find-vswhere.bat"
if !ERRORLEVEL! NEQ 0 goto Error
for /f "usebackq delims=" %%i in (`%VSWHERE% -latest -property installationPath`) do (
    call "%%i\VC\Auxiliary\Build\vcvarsall.bat" AMD64
)
if !ERRORLEVEL! NEQ 0 goto Error

rem The OpenSSL that we ship comes before any other copy
set PATH=%ROOT%\libs\windows\lib\x64;%PATH%
set QT_QPA_PLATFORM=offscreen
rem Without a console, Qt would send the results to the debugger
set QT_FORCE_STDERR_LOGGING=1

set COUNT=0
for /d %%d in ("%ROOT%\tests\lts\*") do (
    echo Testing %%~nxd
    set BUILD_FOLDER=%ROOT%\build\tests\%%~nxd
    if exist "!BUILD_FOLDER!" rmdir /s /q "!BUILD_FOLDER!"
    mkdir "!BUILD_FOLDER!"
    pushd "!BUILD_FOLDER!"
    if !ERRORLEVEL! NEQ 0 goto Error
    qmake.exe "%%~fd\%%~nxd.pro" CONFIG-=debug_and_release CONFIG+=release
    if !ERRORLEVEL! NEQ 0 goto Error
    nmake.exe /nologo
    if !ERRORLEVEL! NEQ 0 goto Error
    nmake.exe /nologo check
    if !ERRORLEVEL! NEQ 0 goto Error
    popd
    set /a COUNT+=1
)
if %COUNT% EQU 0 goto Error

echo %COUNT% test projects passed
exit /b 0

:Error
echo Unit tests failed
exit /b 1

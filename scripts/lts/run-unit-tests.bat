@echo off
setlocal enableDelayedExpansion

rem Builds and runs our unit tests: every tests\lts\<folder>\*.pro, except a project that another one includes with
rem .file. A new suite needs no change here if its project has CONFIG += testcase and prints QtTest's results. Every
rem suite runs, even after a failure. Run it after setup-deps.ps1, with the bin folder of an x64 Qt in PATH.

for %%i in ("%~dp0..\..") do set "ROOT=%%~fi"
call "%ROOT%\scripts\find-vswhere.bat"
if !ERRORLEVEL! NEQ 0 goto SetupFailed
for /f "usebackq delims=" %%i in (`%VSWHERE% -latest -property installationPath`) do (
    call "%%i\VC\Auxiliary\Build\vcvarsall.bat" AMD64
)
if !ERRORLEVEL! NEQ 0 goto SetupFailed

rem Headers and libraries that we ship, for suites whose project does not name them
set "LIBS_DIR=%ROOT%\libs\windows"
set "INCLUDE=%INCLUDE%;%LIBS_DIR%\include;%LIBS_DIR%\include\x64;%LIBS_DIR%\include\x64\SDL2"
set "INCLUDE=%INCLUDE%;%ROOT%\moonlight-common-c\moonlight-common-c\src"
set "LIB=%LIB%;%LIBS_DIR%\lib\x64"
rem Compile the files of a suite in parallel
set "CL=/MP %CL%"

rem The DLLs that we ship come before any other copy
set "PATH=%LIBS_DIR%\lib\x64;%PATH%"
rem Some tests need the openssl tool. Git has one. At the end of PATH, so that nothing of Git's hides a build tool.
where openssl.exe >nul 2>&1
if !ERRORLEVEL! NEQ 0 set "PATH=!PATH!;%ProgramFiles%\Git\usr\bin"

set QT_QPA_PLATFORM=offscreen
rem Without a console, Qt would send the results to the debugger
set QT_FORCE_STDERR_LOGGING=1
rem One stuck test function, then a whole stuck suite
set QTEST_FUNCTION_TIMEOUT=60000
if not defined LTS_SUITE_TIMEOUT_MS set LTS_SUITE_TIMEOUT_MS=120000

set "TESTS_DIR=%ROOT%\build\tests"
if exist "%TESTS_DIR%" rmdir /s /q "%TESTS_DIR%"
mkdir "%TESTS_DIR%"
if !ERRORLEVEL! NEQ 0 goto SetupFailed
set "SUMMARY=%TESTS_DIR%\summary.txt"
type nul > "%SUMMARY%"

set COUNT=0
set FAILED=0
for /d %%d in ("%ROOT%\tests\lts\*") do (
    for %%p in ("%%~fd\*.pro") do call :RunSuite "%%~fp" "%%~nxd" "%%~np"
)

echo.
echo ===== Unit test results =====
type "%SUMMARY%"
echo.
if %COUNT% EQU 0 (
    echo No test suite found
    exit /b 1
)
if %FAILED% NEQ 0 (
    echo %FAILED% of %COUNT% test suites failed
    exit /b 1
)
echo %COUNT% test suites passed
exit /b 0

:SetupFailed
echo Unit tests failed: no build environment
exit /b 1

rem %1: project file, %2: its folder name, %3: its name without .pro
:RunSuite
rem A part of another project, like updatertests.pro of updater.pro
findstr /r /c:"\.file *= *%~nx1" "%~dp1*.pro" >nul
if %ERRORLEVEL% EQU 0 exit /b 0

set "SUITE=%~2"
if /i not "%~2"=="%~3" set "SUITE=%~2/%~3"
set /a COUNT+=1
echo.
echo ===== %SUITE% =====

set "BUILD_FOLDER=%TESTS_DIR%\%~2\%~3"
mkdir "%BUILD_FOLDER%"
pushd "%BUILD_FOLDER%"
if %ERRORLEVEL% NEQ 0 (
    set "RESULT=FAILED (build folder)"
    goto Report
)
set "RESULT=FAILED (qmake)"
qmake.exe "%~1" CONFIG-=debug_and_release CONFIG+=release
if %ERRORLEVEL% NEQ 0 goto Leave
set "RESULT=FAILED (build)"
nmake.exe /nologo
if %ERRORLEVEL% NEQ 0 goto Leave

rem taskkill /T also ends the test that nmake started
powershell.exe -NoProfile -Command "$p = Start-Process cmd.exe -ArgumentList '/d /c nmake.exe /nologo check > check.log 2>&1' -NoNewWindow -PassThru; $null = $p.Handle; if (-not $p.WaitForExit($env:LTS_SUITE_TIMEOUT_MS)) { taskkill.exe /T /F /PID $p.Id | Out-Null; exit 124 }; exit $p.ExitCode"
set CHECK_RESULT=%ERRORLEVEL%
type check.log
set "RESULT=PASSED"
rem A project without CONFIG += testcase would pass without running anything
findstr /b /c:"Totals:" check.log >nul
if %ERRORLEVEL% NEQ 0 set "RESULT=FAILED (no test results)"
if %CHECK_RESULT% NEQ 0 set "RESULT=FAILED (tests or crash)"
if %CHECK_RESULT% EQU 124 set "RESULT=FAILED (timeout)"

:Leave
popd
:Report
if not "%RESULT%"=="PASSED" set /a FAILED+=1
echo %SUITE%: %RESULT%
>> "%SUMMARY%" echo %SUITE%: %RESULT%
if exist "%BUILD_FOLDER%\check.log" findstr /b /c:"Totals:" /c:"SKIP " /c:"FAIL" /c:"QFATAL" "%BUILD_FOLDER%\check.log" >> "%SUMMARY%"
exit /b 0

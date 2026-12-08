@echo off
rem Builds the test host (tests\hello_test.cpp) and runs it against the mod built in out\.
rem Run build.bat first. The test works on copies of the built files:
rem   out\test\        the kit's own checks, then the mod through INI changes and reloads
rem   out\test\delay\  the mod once more, started with Delay=2 (a setting marked restart)
rem Exits non-zero when anything fails.

setlocal EnableExtensions
for %%I in ("%~dp0..") do set "ROOT=%%~fI"
set "OUT=%ROOT%\out"
set "TEST=%OUT%\test"
call "%ROOT%\tools\stem.bat" "%ROOT%" || goto :fail

if not exist "%OUT%\%STEM%.asi" goto :not_built
if not exist "%OUT%\%STEM%.ini" goto :not_built
call "%ROOT%\tools\vsenv.bat" || goto :fail

if exist "%TEST%" rd /s /q "%TEST%"
mkdir "%TEST%\obj" || goto :fail
mkdir "%TEST%\delay" || goto :fail
for %%D in ("%TEST%" "%TEST%\delay") do (
    copy /y "%OUT%\%STEM%.asi" "%%~D\" >nul || goto :fail
    copy /y "%OUT%\%STEM%.ini" "%%~D\" >nul || goto :fail
)

cl /nologo /std:c++17 /utf-8 /permissive- /W4 /O1 /MT /DUNICODE /D_UNICODE /I"%ROOT%\src" ^
   "%ROOT%\tests\hello_test.cpp" /Fo"%TEST%\obj\\" /Fe"%TEST%\hello_test.exe" ^
   /link /MACHINE:X86 /SUBSYSTEM:CONSOLE /INCREMENTAL:NO kernel32.lib user32.lib
if errorlevel 1 goto :fail

echo.
echo === Testing %STEM%.asi
"%TEST%\hello_test.exe" "%TEST%" %STEM%
if errorlevel 1 (
    set "FAILED=%TEST%"
    goto :tests_failed
)
echo.
echo === Testing %STEM%.asi, started with Delay=2
"%TEST%\hello_test.exe" "%TEST%\delay" %STEM% delay
if errorlevel 1 (
    set "FAILED=%TEST%\delay"
    goto :tests_failed
)
exit /b 0

:tests_failed
if not exist "%FAILED%\.log\%STEM%.log" goto :fail
echo.
echo --- %STEM%.log
type "%FAILED%\.log\%STEM%.log"
goto :fail

:not_built
echo error: out\%STEM%.asi or .ini not found: run build.bat first. 1>&2
goto :fail

:fail
exit /b 1

@echo off
rem Builds the mod and everything a release needs. <stem> is the mod's name: the name of the INI
rem beside this file that has a ;@mod line (SCCHello.ini, so SCCHello).
rem
rem   out\<stem>.asi, .ini, .lang    what goes into the game's src\system\scripts\ folder
rem   out\release\<stem>.zip         those three files at the zip root (the release asset)
rem   out\release\mods.json          the mod list SCC Mod Manager reads from a release
rem
rem Needs Visual Studio 2022 (or its Build Tools) with the C++ x86/x64 tools, and Python 3.
rem The BLAKE3 hash in mods.json needs "python -m pip install blake3"; without it the hash is left
rem out locally (the GitHub workflows always install it).
rem Exits non-zero on the first failure.

setlocal EnableExtensions

rem ---- Change this for your own mod --------------------------------------------------------------
set "REPO=sccmods/scc-hello"
rem ------------------------------------------------------------------------------------------------

rem On GitHub the repository running the build is the one releasing it (forks and copies included).
if defined GITHUB_REPOSITORY set "REPO=%GITHUB_REPOSITORY%"

set "ROOT=%~dp0"
set "ROOT=%ROOT:~0,-1%"
set "OUT=%ROOT%\out"
set "OBJ=%OUT%\obj"
set "REL=%OUT%\release"
pushd "%ROOT%" || exit /b 1

call "%ROOT%\tools\stem.bat" "%ROOT%" || goto :fail
call "%ROOT%\tools\vsenv.bat" || goto :fail
where python.exe >nul 2>nul || goto :no_python

set "VERSION="
if exist "%ROOT%\VERSION" for /f "usebackq tokens=1" %%V in ("%ROOT%\VERSION") do if not defined VERSION set "VERSION=%%V"
if not defined VERSION (
    echo error: VERSION is missing or empty. 1>&2
    goto :fail
)
echo === %STEM% %VERSION% for %REPO%

rem ---- Clean -------------------------------------------------------------------------------------
if exist "%OBJ%" rd /s /q "%OBJ%"
if exist "%REL%" rd /s /q "%REL%"
for %%E in (asi ini lang) do if exist "%OUT%\%STEM%.%%E" del /q "%OUT%\%STEM%.%%E"
mkdir "%OBJ%" || goto :fail
mkdir "%REL%" || goto :fail
> "%OBJ%\version.h" echo #define MOD_VERSION L"%VERSION%"

rem ---- Compile -----------------------------------------------------------------------------------
rem 32-bit DLL named .asi. Small and self-contained: /O1 + whole-program optimisation, unused code
rem dropped, no RTTI / C++ exceptions / stack cookies, and the C runtime linked in statically (/MT),
rem so the only DLLs it needs are KERNEL32 and USER32. /Brepro: the same source gives the same bytes.
cl /nologo /std:c++17 /utf-8 /permissive- /W4 /O1 /Oi /GL /Gy /Gw /GS- /GR- /EHs-c- /MT ^
   /Zc:threadSafeInit- /Brepro /DNDEBUG /DUNICODE /D_UNICODE /I"%OBJ%" ^
   /LD src\*.cpp /Fo"%OBJ%\\" /Fe"%OUT%\%STEM%.asi" ^
   /link /DLL /MACHINE:X86 /LTCG /OPT:REF /OPT:ICF /INCREMENTAL:NO /MANIFEST:NO /DEBUG:NONE /Brepro ^
   /IMPLIB:"%OBJ%\%STEM%.lib" kernel32.lib user32.lib
if errorlevel 1 goto :fail
if not exist "%OUT%\%STEM%.asi" goto :fail

rem ---- Check the result --------------------------------------------------------------------------
dumpbin /nologo /dependents "%OUT%\%STEM%.asi" > "%OBJ%\dependents.txt" || goto :fail
for /f "tokens=1" %%D in ('findstr /i /r /c:"\.dll$" "%OBJ%\dependents.txt"') do (
    if /i not "%%D"=="KERNEL32.dll" if /i not "%%D"=="USER32.dll" (
        echo error: %STEM%.asi needs %%D; only KERNEL32.dll and USER32.dll are allowed. 1>&2
        goto :fail
    )
)
dumpbin /nologo /exports "%OUT%\%STEM%.asi" > "%OBJ%\exports.txt" || goto :fail
findstr /r /c:" ConvictionReload$" "%OBJ%\exports.txt" >nul || goto :no_reload

rem ---- Package -----------------------------------------------------------------------------------
copy /y "%ROOT%\%STEM%.ini" "%OUT%\" >nul || goto :fail
copy /y "%ROOT%\%STEM%.lang" "%OUT%\" >nul || goto :fail
powershell -NoLogo -NoProfile -NonInteractive -ExecutionPolicy Bypass -Command ^
  "$ErrorActionPreference = 'Stop'; Compress-Archive -Force -DestinationPath '%REL%\%STEM%.zip' -Path '%OUT%\%STEM%.asi', '%OUT%\%STEM%.ini', '%OUT%\%STEM%.lang'"
if errorlevel 1 goto :fail
python -I "%ROOT%\tools\manifest.py" "%OUT%" "%REL%\mods.json" "%REPO%"
if errorlevel 1 goto :fail

echo.
for %%F in ("%OUT%\%STEM%.asi") do echo %STEM%.asi: %%~zF bytes
echo Built out\%STEM%.asi, out\release\%STEM%.zip and out\release\mods.json
popd
exit /b 0

:no_python
echo error: python.exe not found on PATH ^(Python 3 is needed for mods.json^). 1>&2
goto :fail

:no_reload
echo error: %STEM%.asi does not export ConvictionReload. 1>&2
goto :fail

:fail
popd
exit /b 1

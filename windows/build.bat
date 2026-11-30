@echo off
REM Rebuilds dist\LAHotkey.exe (Windows x64, about 150 KB).
REM Needs a C compiler: either MinGW-w64 gcc (e.g. w64devkit or MSYS2) or Visual Studio (cl).
cd /d "%~dp0"
if not exist dist mkdir dist
if not exist build mkdir build

where gcc >nul 2>nul
if %errorlevel%==0 (
  echo Building with MinGW-w64 gcc...
  windres -O coff res\app.rc -o build\app.res || goto :fail
  gcc -std=c11 -Os -municode -DUNICODE -D_UNICODE -D_WIN32_WINNT=0x0A00 -DWINVER=0x0A00 -ffunction-sections -fdata-sections -fno-asynchronous-unwind-tables -fno-ident src\main.c src\store.c src\core.c src\known.c src\hook.c build\app.res -o dist\LAHotkey.exe -municode -mwindows -s -Wl,--gc-sections -static-libgcc -lcomctl32 -lcrypt32 -lshell32 -luser32 -lgdi32 -ladvapi32 || goto :fail
  goto :done
)

where cl >nul 2>nul
if %errorlevel%==0 (
  echo Building with Visual Studio cl...
  rc /nologo /fo build\app.res res\app.rc || goto :fail
  cl /nologo /O1 /GS- /DUNICODE /D_UNICODE /D_WIN32_WINNT=0x0A00 /Fobuild\ src\main.c src\store.c src\core.c src\known.c src\hook.c build\app.res /Fe:dist\LAHotkey.exe /link /SUBSYSTEM:WINDOWS /OPT:REF /OPT:ICF comctl32.lib crypt32.lib shell32.lib user32.lib gdi32.lib advapi32.lib || goto :fail
  goto :done
)

echo No C compiler found.
echo Install w64devkit (https://github.com/skeeto/w64devkit), unzip it, run w64devkit.exe, then run this file again.
echo Or open "x64 Native Tools Command Prompt for VS" and run this file from there.
pause
exit /b 1

:done
echo.
echo Built dist\LAHotkey.exe
dir dist\LAHotkey.exe | find "LAHotkey"
pause
exit /b 0

:fail
echo Build failed.
pause
exit /b 1

@echo off
rem Build the C++ version of Golden Chase (Win32 + GDI, no external libs).
cd /d "%~dp0"
windres app.rc -O coff -o app.res
if %errorlevel% neq 0 (
  echo RESOURCE BUILD FAILED
  exit /b 1
)
g++ -O2 -std=c++17 -municode -mwindows -static -static-libgcc -static-libstdc++ ^
    -finput-charset=UTF-8 -fwide-exec-charset=UTF-16LE ^
    main.cpp app.res -o ..\GoldenChase.exe ^
    -lwinmm -lmsimg32 -lgdi32 -luser32
if %errorlevel% neq 0 (
  echo BUILD FAILED
  exit /b 1
)
echo OK: ..\GoldenChase.exe

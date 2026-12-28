@echo off
rem Build Roost.exe with MinGW-w64 (x86_64) on Windows.
rem Requires x86_64-w64-mingw32-gcc and x86_64-w64-mingw32-windres on PATH.
x86_64-w64-mingw32-windres roost.rc -o roost_res.o
if errorlevel 1 exit /b 1
x86_64-w64-mingw32-gcc -O2 -Wall -Wextra -municode -mwindows -static-libgcc -s roost.c roost_res.o -o "Roost.exe" -luser32 -lkernel32

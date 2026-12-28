#!/bin/sh
# Kräver mingw-w64 (Ubuntu: apt install g++-mingw-w64-x86-64)
set -e
cd "$(dirname "$0")"
x86_64-w64-mingw32-windres app.rc -O coff -o app.res
x86_64-w64-mingw32-g++ -std=c++17 -O2 -s -Wall -Wextra -Wno-misleading-indentation -Wno-missing-field-initializers -municode -mwindows -static main.cpp app.res -o Nattvav.exe -lgdiplus -lshell32
rm app.res

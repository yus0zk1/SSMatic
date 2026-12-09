@echo off
rem Builds ssmatic.exe with MinGW-w64 GCC (gcc and windres must be on PATH).
setlocal
cd /d "%~dp0"
if not exist build mkdir build

windres res\ssmatic.rc -O coff -o build\ssmatic_res.o || exit /b 1

gcc -std=c99 -Os -s -Wall -Wextra -Wno-unused-parameter ^
    -nostdlib -ffreestanding -fno-stack-check -fno-stack-protector -mno-stack-arg-probe ^
    -fno-tree-loop-distribute-patterns -fno-asynchronous-unwind-tables ^
    -ffunction-sections -fdata-sections -Wl,--gc-sections ^
    -mwindows -e entry -Wl,--nxcompat,--tsaware ^
    src\ssmatic.c build\ssmatic_res.o -o build\ssmatic.exe ^
    -lkernel32 -luser32 -lgdi32 -lshell32 -ladvapi32 || exit /b 1

for %%F in (build\ssmatic.exe) do echo Built %%~fF (%%~zF bytes)

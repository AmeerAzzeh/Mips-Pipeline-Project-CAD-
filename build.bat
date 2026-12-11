@echo off
REM ==========================================================================
REM  build.bat - compiles the C++ simulation engine and test suite (Windows)
REM  Compiler search order: g++ (MinGW), clang++, then "zig c++" from the
REM  pip package "ziglang" (installed automatically if nothing else exists).
REM ==========================================================================
setlocal
cd /d "%~dp0"
set SRC=cpp_engine\src\Instruction.cpp cpp_engine\src\RegisterFile.cpp cpp_engine\src\Memory.cpp cpp_engine\src\HazardDetection.cpp cpp_engine\src\ForwardingUnit.cpp cpp_engine\src\Scheduler.cpp cpp_engine\src\PipelineCPU.cpp cpp_engine\src\Engine.cpp
set FLAGS=-std=c++17 -O2 -Wall -Wextra -Icpp_engine\include
if not exist cpp_engine\build mkdir cpp_engine\build

where python >nul 2>nul || (echo [ERROR] Python 3 was not found in PATH. Install it from https://www.python.org/ & pause & exit /b 1)

set CXX=
where g++ >nul 2>nul && set CXX=g++
if not defined CXX ( where clang++ >nul 2>nul && set CXX=clang++ )
if not defined CXX (
  python -m ziglang version >nul 2>nul || (
    echo [INFO] No C++ compiler found - installing the portable zig C++ toolchain via pip...
    python -m pip install --quiet ziglang || (echo [ERROR] could not install ziglang & pause & exit /b 1)
  )
  set "CXX=python -m ziglang c++"
)
echo [1/4] Compiler: %CXX%
echo       (the first zig build compiles its C++ runtime once and can take several minutes)

echo [2/4] Building engine  -^> cpp_engine\build\mips_engine.exe
%CXX% %FLAGS% %SRC% cpp_engine\src\main.cpp -o cpp_engine\build\mips_engine.exe || (echo [ERROR] engine build failed & pause & exit /b 1)

echo [3/4] Building tests   -^> cpp_engine\build\mips_tests.exe
%CXX% %FLAGS% -Itests %SRC% tests\test_main.cpp tests\test_instructions.cpp tests\test_hazards.cpp tests\test_forwarding.cpp tests\test_memory.cpp tests\test_scheduler.cpp tests\test_control.cpp -o cpp_engine\build\mips_tests.exe || (echo [ERROR] test build failed & pause & exit /b 1)

echo [4/4] Installing Python dependencies
python -m pip install --quiet -r requirements.txt || (echo [ERROR] pip install failed & pause & exit /b 1)

echo.
echo Build complete. Run tests with:  cpp_engine\build\mips_tests.exe  and  python tests\test_api.py
echo Start the app with:             run.bat
pause
endlocal

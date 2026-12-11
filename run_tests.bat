@echo off
REM run_tests.bat - runs the C++ unit tests and the Python API tests
setlocal
cd /d "%~dp0"
if not exist cpp_engine\build\mips_tests.exe call build.bat || exit /b 1
cpp_engine\build\mips_tests.exe || exit /b 1
python tests\test_api.py || exit /b 1
echo All tests passed.
endlocal

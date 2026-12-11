@echo off
REM run.bat - starts the MIPS Pipeline Simulator at http://127.0.0.1:5000
setlocal
cd /d "%~dp0"
if not exist cpp_engine\build\mips_engine.exe (
  echo Engine not built yet - running build.bat first...
  call build.bat || exit /b 1
)
python -c "import flask" 2>nul || python -m pip install --quiet -r requirements.txt
echo Opening http://127.0.0.1:5000 ...  (press Ctrl+C to stop the server)
start "" http://127.0.0.1:5000
python backend\app.py
echo.
echo The server stopped. If you see an error above, send it.
pause
endlocal

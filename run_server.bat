@echo off
setlocal
cd /d "%~dp0"
if not exist ".venv\Scripts\python.exe" (
  echo Create .venv and install requirements/server.txt first. See docs/SERVER.md.
  pause
  exit /b 1
)
set PYTHONUTF8=1
".venv\Scripts\python.exe" -m uvicorn server.app:create_app --factory --host 127.0.0.1 --port 8000 --workers 1

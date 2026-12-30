@echo off
cd /d "%~dp0"
if not exist "bin\BottleLabStudio.exe" (
  echo Bottle Lab Studio is missing. Build this project's cpp/CMakeLists.txt first.
  pause
  exit /b 1
)
start "Bottle Lab Studio" "%~dp0bin\BottleLabStudio.exe" --project-root "%~dp0." %*

@echo off
setlocal

echo ========================================
echo   ToolPilot Build Script
echo ========================================

where cmake >nul 2>nul
if errorlevel 1 (
    echo [ERROR] CMake not found in PATH.
    echo Please install CMake and add it to PATH.
    pause
    exit /b 1
)

if not exist build (
    mkdir build
)

cmake -S . -B build
if errorlevel 1 (
    echo [ERROR] CMake configure failed.
    pause
    exit /b 1
)

cmake --build build --config Release
if errorlevel 1 (
    echo [ERROR] Build failed.
    pause
    exit /b 1
)

echo.
echo [OK] Build finished.
echo Executable: build\Release\server.exe  (or build\server.exe)
echo.
pause
endlocal
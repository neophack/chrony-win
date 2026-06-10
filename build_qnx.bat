@echo off
setlocal enabledelayedexpansion

:: ============================================================
:: chrony - Build QNX aarch64 binary inside Docker
::
:: Reference: build_mcu_service.bat (cam_streamer)
::
:: Usage:
::   build_qnx.bat          -- build
::   build_qnx.bat clean    -- clean build output
::   build_qnx.bat rebuild  -- clean and rebuild
:: ============================================================

:: --- Configuration ---
set DOCKER_CONTAINER=8155build_server
set CHRONY_ROOT_DIR_DOCKER=/home/walker/shared/cam_streamer/tools/chrony-win

:: ============================================================
set MODE=%1
if "%MODE%"=="" set MODE=build
if /i "%MODE%"=="clean" goto do_clean
if /i "%MODE%"=="build" goto do_build
if /i "%MODE%"=="rebuild" goto do_rebuild
echo Usage: %~nx0 [build^|rebuild^|clean]
exit /b 1

:: ============================================================
:do_clean
echo [CLEAN] Cleaning chrony QNX build...
docker exec %DOCKER_CONTAINER% bash -c "cd %CHRONY_ROOT_DIR_DOCKER% && rm -rf build-qnx chronyd chronyc chronyw sys2phc" 2>nul
echo Done.
exit /b 0

:: ============================================================
:do_rebuild
call "%~f0" clean
call "%~f0" build
exit /b %errorlevel%

:: ============================================================
:do_build
echo.
echo ========================================
echo  STEP 1/2: Check Docker
echo ========================================
docker inspect %DOCKER_CONTAINER% --format "{{.State.Status}}" 2>nul | findstr "running" >nul
if errorlevel 1 (
    echo Starting container...
    docker start %DOCKER_CONTAINER%
    if errorlevel 1 (
        echo [ERROR] Cannot start '%DOCKER_CONTAINER%'. Is Docker running?
        exit /b 1
    )
    timeout /t 3 /nobreak >nul
)
echo [OK] Container running.

echo.
echo ========================================
echo  STEP 2/2: Build chrony inside Docker
echo ========================================
docker exec %DOCKER_CONTAINER% bash -c "cd %CHRONY_ROOT_DIR_DOCKER% && bash ./do_build_qnx.sh build"
if errorlevel 1 (
    echo [ERROR] Build failed!
    exit /b 1
)

:: Verify binary copied to project root
if exist "%~dp0chronyd" (
    echo [OK] Build successful. Binary: %~dp0chronyd
) else (
    echo [WARNING] chronyd binary not found after build.
)

if exist "%~dp0chronyc" (
    echo [OK] Build successful. Binary: %~dp0chronyc
)

if exist "%~dp0sys2phc" (
    echo [OK] Build successful. Binary: %~dp0sys2phc
)

endlocal
exit /b 0

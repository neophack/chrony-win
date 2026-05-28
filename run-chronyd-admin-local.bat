@echo off
setlocal EnableExtensions

set "ROOT_DIR=%~dp0"
if "%ROOT_DIR:~-1%"=="\" set "ROOT_DIR=%ROOT_DIR:~0,-1%"
set "BUILD_DIR=%ROOT_DIR%\build-win"
set "CHRONYD_EXE=%BUILD_DIR%\chronyd.exe"
set "LOCAL_CONF=%ROOT_DIR%\chrony-localhost.conf"

if /I "%~1"=="--help" goto :usage
if /I "%~1"=="-h" goto :usage

if /I "%~1"=="__elevated__" goto :run_elevated

fltmc >nul 2>&1
if errorlevel 1 (
  echo [INFO] Requesting administrator privileges...
  powershell -NoProfile -ExecutionPolicy Bypass -Command "Start-Process -FilePath '%ComSpec%' -ArgumentList '/k ""%~f0"" __elevated__ %2 %3 %4 %5 %6 %7 %8 %9' -WorkingDirectory '%BUILD_DIR%' -Verb RunAs"
  if errorlevel 1 (
    echo [ERROR] Failed to start elevated chronyd window.
    echo [ERROR] The UAC prompt may have been cancelled.
    exit /b 1
  )
  exit /b 0
)

:run_elevated
call :run %2 %3 %4 %5 %6 %7 %8 %9
exit /b %errorlevel%

:run
if not exist "%CHRONYD_EXE%" (
  echo [ERROR] "%CHRONYD_EXE%" was not found.
  echo [ERROR] Build chronyd first with: build.bat build Release chronyd
  exit /b 1
)

if not exist "%LOCAL_CONF%" (
  echo [ERROR] "%LOCAL_CONF%" was not found.
  exit /b 1
)

set "USE_LOCAL_CONF=1"
for %%A in (%*) do (
  if /I "%%~A"=="-f" set "USE_LOCAL_CONF=0"
)

pushd "%BUILD_DIR%"
echo [INFO] Starting chronyd as administrator...
if "%USE_LOCAL_CONF%"=="1" (
  echo [INFO] Using local config "%LOCAL_CONF%".
  "%CHRONYD_EXE%" -f "%LOCAL_CONF%" %*
) else (
  "%CHRONYD_EXE%" %*
)
set "EXIT_CODE=%errorlevel%"
if not "%EXIT_CODE%"=="0" echo [ERROR] chronyd exited with code %EXIT_CODE%.
popd
exit /b %EXIT_CODE%

:usage
echo Usage: run-chronyd-admin-local.bat [chronyd arguments]
echo.
echo Default behavior:
echo   Uses "%LOCAL_CONF%" unless you pass -f FILE yourself.
echo.
echo Example:
echo   run-chronyd-admin-local.bat -n
echo   run-chronyd-admin-local.bat -n -f chrony.conf
exit /b 0
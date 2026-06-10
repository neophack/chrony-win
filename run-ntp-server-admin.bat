@echo off
setlocal EnableExtensions

set "ROOT_DIR=%~dp0"
if "%ROOT_DIR:~-1%"=="\" set "ROOT_DIR=%ROOT_DIR:~0,-1%"
set "BUILD_DIR=%ROOT_DIR%\build-win"
set "CHRONYD_EXE=%BUILD_DIR%\chronyd.exe"
set "SERVER_CONF=%ROOT_DIR%\chrony-ntp-server.conf"
set "CHRONY_DIR=C:\chrony"
set "RULE_NAME=chronyd NTP Server UDP 123"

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

if not exist "%SERVER_CONF%" (
  echo [ERROR] "%SERVER_CONF%" was not found.
  exit /b 1
)

if not exist "%CHRONY_DIR%" mkdir "%CHRONY_DIR%"

netsh advfirewall firewall show rule name="%RULE_NAME%" >nul 2>&1
if errorlevel 1 (
  echo [INFO] Adding Windows Firewall rule for UDP 123...
  netsh advfirewall firewall add rule name="%RULE_NAME%" dir=in action=allow protocol=UDP localport=123 >nul
)

pushd "%BUILD_DIR%"
echo [INFO] Starting chronyd NTP server with "%SERVER_CONF%"...
"%CHRONYD_EXE%" -d -f "%SERVER_CONF%" %*
set "EXIT_CODE=%errorlevel%"
if not "%EXIT_CODE%"=="0" echo [ERROR] chronyd exited with code %EXIT_CODE%.
popd
exit /b %EXIT_CODE%

:usage
echo Usage: run-ntp-server-admin.bat [extra chronyd arguments]
echo.
echo Default behavior:
echo   Starts chronyd with "%SERVER_CONF%" and opens UDP 123 in Windows Firewall.
echo.
echo Example:
echo   run-ntp-server-admin.bat
echo   run-ntp-server-admin.bat -x
exit /b 0
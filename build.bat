@echo off
setlocal EnableExtensions

set "ROOT_DIR=%~dp0"
if "%ROOT_DIR:~-1%"=="\" set "ROOT_DIR=%ROOT_DIR:~0,-1%"

set "ACTION=%~1"
if "%ACTION%"=="" set "ACTION=build"

set "CONFIG=%~2"
if "%CONFIG%"=="" set "CONFIG=Release"

set "TARGET=%~3"

set "BUILD_DIR=%ROOT_DIR%\build-win"
set "GENERATOR="
set "GENERATOR_ARG="
set "COMPILER_ARG="

if /I "%ACTION%"=="help" goto :usage
if /I "%ACTION%"=="-h" goto :usage
if /I "%ACTION%"=="--help" goto :usage

where /q cmake
if errorlevel 1 (
  echo [ERROR] cmake was not found in PATH.
  exit /b 1
)

if defined CMAKE_GENERATOR (
  set "GENERATOR=%CMAKE_GENERATOR%"
) else (
  where /q ninja
  if not errorlevel 1 (
    set "GENERATOR=Ninja"
  ) else (
    where /q mingw32-make
    if not errorlevel 1 (
      set "GENERATOR=MinGW Makefiles"
    )
  )
)

if defined GENERATOR set "GENERATOR_ARG=-G %GENERATOR%"

where /q gcc
if not errorlevel 1 set "COMPILER_ARG=-DCMAKE_C_COMPILER=gcc"

if /I "%ACTION%"=="clean" goto :clean
if /I "%ACTION%"=="rebuild" goto :rebuild
if /I "%ACTION%"=="configure" goto :configure
if /I "%ACTION%"=="build" goto :build

echo [ERROR] Unknown action: %ACTION%
goto :usage

:configure
if not exist "%BUILD_DIR%" mkdir "%BUILD_DIR%"
echo [INFO] Configuring in "%BUILD_DIR%"...
cmake -S "%ROOT_DIR%" -B "%BUILD_DIR%" %GENERATOR_ARG% %COMPILER_ARG% -DCMAKE_BUILD_TYPE=%CONFIG%
if errorlevel 1 exit /b %errorlevel%
exit /b 0

:build
call "%~f0" configure %CONFIG%
if errorlevel 1 exit /b %errorlevel%

echo [INFO] Building in "%BUILD_DIR%"...
if defined TARGET (
  call :build_target %TARGET%
) else (
  call :build_target chronyd
  if errorlevel 1 exit /b %errorlevel%
  call :build_target chronyc
  if errorlevel 1 exit /b %errorlevel%
  call :build_target chronyw
)
if errorlevel 1 exit /b %errorlevel%

echo [INFO] Build finished.
exit /b 0

:build_target
echo [INFO] Building target %~1...
cmake --build "%BUILD_DIR%" --config %CONFIG% --target %~1 --parallel
exit /b %errorlevel%

:rebuild
call "%~f0" clean
if errorlevel 1 exit /b %errorlevel%
call "%~f0" build %CONFIG% %TARGET%
exit /b %errorlevel%

:clean
if exist "%BUILD_DIR%" (
  echo [INFO] Removing "%BUILD_DIR%"...
  rmdir /s /q "%BUILD_DIR%"
)
exit /b 0

:usage
echo Usage: build.bat [configure^|build^|rebuild^|clean] [Debug^|Release] [target]
echo.
echo Examples:
echo   build.bat
echo   build.bat build Debug chronyd
echo   build.bat configure Release
exit /b 1
@echo off
rem Loads local-paths.cfg (repo root, gitignored) into the environment and sets up the x86 compiler.
rem Callers use: call "%~dp0..\local-paths.cmd" || exit /b 1
set "LOCAL_PATHS=%~dp0..\..\local-paths.cfg"
if not exist "%LOCAL_PATHS%" (
  echo local-paths.cfg not found. Copy local-paths.example.cfg to local-paths.cfg and fill it in.
  exit /b 1
)
for /f "usebackq eol=# tokens=1,* delims==" %%a in ("%LOCAL_PATHS%") do set "%%a=%%b"
call "%VCVARSALL%" x86 >nul || exit /b 1
set "PATH=%DevEnvDir%CommonExtensions\Microsoft\CMake\CMake\bin;%DevEnvDir%CommonExtensions\Microsoft\CMake\Ninja;%PATH%"
exit /b 0

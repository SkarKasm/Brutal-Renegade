@echo off
call "<VISUAL_STUDIO>\VC\Auxiliary\Build\vcvarsall.bat" x86 >nul || exit /b 1
set "PATH=<VISUAL_STUDIO>\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin;<VISUAL_STUDIO>\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja;%PATH%"
cmake -S "%~dp0..\.." -B "<RENEGADE_DIR>\RenegadeVR Tools\build-renegade" -G Ninja -DCMAKE_BUILD_TYPE=Release -DBR_BUILD_VOXEL_GORE_TOOLS=ON || exit /b 1
cmake --build "<RENEGADE_DIR>\RenegadeVR Tools\build-renegade" --target Renegade voxel_adapter_check voxel_engine_parity voxel_native_bridge_check --parallel 4 || exit /b 1


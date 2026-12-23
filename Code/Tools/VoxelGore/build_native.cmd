@echo off
call "%~dp0..\local-paths.cmd" || exit /b 1
cmake -S "%~dp0..\.." -B "%VOXEL_BUILD_DIR%" -G Ninja -DCMAKE_BUILD_TYPE=Release -DBR_BUILD_VOXEL_GORE_TOOLS=ON || exit /b 1
cmake --build "%VOXEL_BUILD_DIR%" --target Renegade voxel_adapter_check voxel_engine_parity voxel_native_bridge_check --parallel 4 || exit /b 1


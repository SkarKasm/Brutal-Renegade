@echo off
call "%~dp0..\local-paths.cmd" || exit /b 1
cmake -S "%~dp0..\.." -B "%VOXEL_BUILD_DIR%" -G Ninja -DCMAKE_BUILD_TYPE=Release -DBR_BUILD_VOXEL_GORE_TOOLS=ON || exit /b 1
cmake --build "%VOXEL_BUILD_DIR%" --target voxel_engine_parity --parallel 4 || exit /b 1
"%VOXEL_BUILD_DIR%\bin\voxel_engine_parity.exe" "%~dp0output\input\body.w3d" "%~dp0output\input\hierarchy.w3d" "%~dp0output\engine_parity.txt" || exit /b 1

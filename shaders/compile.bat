@echo off
REM Set paths
set BGFX_PATH=C:\dev\VoxelEngine\third_party\bgfx.cmake\bgfx
set SHADERC=C:\dev\VoxelEngine\third_party\bgfx.cmake\cmake-build\cmake\bgfx\Debug\shaderc.exe
set INPUT_DIR=C:\dev\VoxelEngine\shaders\src
set OUTPUT_DIR=C:\dev\VoxelEngine\shaders\compiled\dx11
set PROFILE=s_5_0

REM Create output directory
if not exist %OUTPUT_DIR% mkdir %OUTPUT_DIR%

REM Compile vertex shaders
echo Compiling vertex shaders...
%SHADERC% -f %INPUT_DIR%\vs_chunk.sc -o %OUTPUT_DIR%\vs_chunk.bin ^
    --type vertex --platform windows --profile %PROFILE% --verbose ^
    -i %BGFX_PATH%\src --varyingdef %INPUT_DIR%\varying.def.sc

%SHADERC% -f %INPUT_DIR%\vs_debug.sc -o %OUTPUT_DIR%\vs_debug.bin ^
    --type vertex --platform windows --profile %PROFILE% --verbose ^
    -i %BGFX_PATH%\src --varyingdef %INPUT_DIR%\varying.def.sc

%SHADERC% -f %INPUT_DIR%\vs_grid.sc -o %OUTPUT_DIR%\vs_grid.bin ^
    --type vertex --platform windows --profile %PROFILE% --verbose ^
    -i %BGFX_PATH%\src --varyingdef %INPUT_DIR%\varying.def.sc

REM Compile fragment shaders
echo Compiling fragment shaders...
%SHADERC% -f %INPUT_DIR%\fs_chunk.sc -o %OUTPUT_DIR%\fs_chunk.bin ^
    --type fragment --platform windows --profile %PROFILE% --verbose ^
    -i %BGFX_PATH%\src --varyingdef %INPUT_DIR%\varying.def.sc

%SHADERC% -f %INPUT_DIR%\fs_debug.sc -o %OUTPUT_DIR%\fs_debug.bin ^
    --type fragment --platform windows --profile %PROFILE% --verbose ^
    -i %BGFX_PATH%\src --varyingdef %INPUT_DIR%\varying.def.sc

%SHADERC% -f %INPUT_DIR%\fs_grid.sc -o %OUTPUT_DIR%\fs_grid.bin ^
    --type fragment --platform windows --profile %PROFILE% --verbose ^
    -i %BGFX_PATH%\src --varyingdef %INPUT_DIR%\varying.def.sc

%SHADERC% -f %INPUT_DIR%\fs_voxel_outline.sc -o %OUTPUT_DIR%\fs_voxel_outline.bin ^
    --type fragment --platform windows --profile %PROFILE% --verbose ^
    -i %BGFX_PATH%\src --varyingdef %INPUT_DIR%\varying.def.sc

echo Shader compilation complete!
pause
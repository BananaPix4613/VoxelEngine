@echo off
REM Set paths
set BGFX_PATH=C:\dev\VoxelEngine\third_party\bgfx.cmake\bgfx
set SHADERC=C:\dev\VoxelEngine\third_party\bgfx.cmake\cmake-build\cmake\bgfx\Debug\shaderc.exe
set INPUT_DIR=C:\dev\VoxelEngine\shaders\src
set BASE_OUTPUT_DIR=C:\dev\VoxelEngine\shaders\compiled

echo ========================================
echo BGFX Voxel Shader Compilation Script
echo ========================================

REM Check if shaderc exists
if not exist %SHADERC% (
    echo ERROR: shaderc.exe not found at %SHADERC%
    echo Please check your BGFX build and update the path.
    pause
    exit /b 1
)

REM Create base output directory
if not exist %BASE_OUTPUT_DIR% mkdir %BASE_OUTPUT_DIR%

REM List of shaders to compile
set VERTEX_SHADERS=vs_voxel vs_shadow vs_debug
set FRAGMENT_SHADERS=fs_voxel fs_shadow fs_debug
set COMPUTE_SHADERS=cs_hiz_downsample cs_occlusion_test

echo.
echo Compiling shaders for all renderer backends...
echo.

REM ========================================
REM DirectX 11 (Windows)
REM ========================================
echo [1/5] Compiling for DirectX 11...
set OUTPUT_DIR=%BASE_OUTPUT_DIR%\dx11
if not exist %OUTPUT_DIR% mkdir %OUTPUT_DIR%

REM Compile vertex shaders for DX11
for %%s in (%VERTEX_SHADERS%) do (
    echo   Compiling %%s.sc for DirectX 11...
    %SHADERC% -f %INPUT_DIR%\%%s.sc -o %OUTPUT_DIR%\%%s.bin ^
        --type vertex --platform windows --profile s_4_0 ^
        -i %BGFX_PATH%\src --varyingdef %INPUT_DIR%\varying.def.sc
    if errorlevel 1 echo     WARNING: Failed to compile %%s.sc for DirectX 11
)

REM Compile fragment shaders for DX11
for %%s in (%FRAGMENT_SHADERS%) do (
    echo   Compiling %%s.sc for DirectX 11...
    %SHADERC% -f %INPUT_DIR%\%%s.sc -o %OUTPUT_DIR%\%%s.bin ^
        --type fragment --platform windows --profile s_4_0 ^
        -i %BGFX_PATH%\src --varyingdef %INPUT_DIR%\varying.def.sc
    if errorlevel 1 echo     WARNING: Failed to compile %%s.sc for DirectX 11
)

REM Compile compute shaders for DX11
for %%s in (%COMPUTE_SHADERS%) do (
    echo   Compiling %%s.sc for DirectX 11...
    %SHADERC% -f %INPUT_DIR%\%%s.sc -o %OUTPUT_DIR%\%%s.bin ^
        --type compute --platform windows --profile s_5_0 ^
        -i %BGFX_PATH%\src
    if errorlevel 1 echo     WARNING: Failed to compile %%s.sc for DirectX 11
)

REM ========================================
REM DirectX 12 (Windows)
REM ========================================
echo [2/5] Compiling for DirectX 12...
set OUTPUT_DIR=%BASE_OUTPUT_DIR%\dx12
if not exist %OUTPUT_DIR% mkdir %OUTPUT_DIR%

REM Compile vertex shaders for DX12
for %%s in (%VERTEX_SHADERS%) do (
    echo   Compiling %%s.sc for DirectX 12...
    %SHADERC% -f %INPUT_DIR%\%%s.sc -o %OUTPUT_DIR%\%%s.bin ^
        --type vertex --platform windows --profile s_5_0 ^
        -i %BGFX_PATH%\src --varyingdef %INPUT_DIR%\varying.def.sc
    if errorlevel 1 echo     WARNING: Failed to compile %%s.sc for DirectX 12
)

REM Compile fragment shaders for DX12
for %%s in (%FRAGMENT_SHADERS%) do (
    echo   Compiling %%s.sc for DirectX 12...
    %SHADERC% -f %INPUT_DIR%\%%s.sc -o %OUTPUT_DIR%\%%s.bin ^
        --type fragment --platform windows --profile s_5_0 ^
        -i %BGFX_PATH%\src --varyingdef %INPUT_DIR%\varying.def.sc
    if errorlevel 1 echo     WARNING: Failed to compile %%s.sc for DirectX 12
)

REM Compile compute shaders for DX12
for %%s in (%COMPUTE_SHADERS%) do (
    echo   Compiling %%s.sc for DirectX 12...
    %SHADERC% -f %INPUT_DIR%\%%s.sc -o %OUTPUT_DIR%\%%s.bin ^
        --type compute --platform windows --profile s_5_0 ^
        -i %BGFX_PATH%\src
    if errorlevel 1 echo     WARNING: Failed to compile %%s.sc for DirectX 12
)

REM ========================================
REM OpenGL (GLSL)
REM ========================================
echo [3/5] Compiling for OpenGL (GLSL)...
set OUTPUT_DIR=%BASE_OUTPUT_DIR%\glsl
if not exist %OUTPUT_DIR% mkdir %OUTPUT_DIR%

REM Compile vertex shaders for OpenGL
for %%s in (%VERTEX_SHADERS%) do (
    echo   Compiling %%s.sc for OpenGL...
    %SHADERC% -f %INPUT_DIR%\%%s.sc -o %OUTPUT_DIR%\%%s.bin ^
        --type vertex --platform linux --profile 130 ^
        -i %BGFX_PATH%\src --varyingdef %INPUT_DIR%\varying.def.sc
    if errorlevel 1 echo     WARNING: Failed to compile %%s.sc for OpenGL
)

REM Compile fragment shaders for OpenGL
for %%s in (%FRAGMENT_SHADERS%) do (
    echo   Compiling %%s.sc for OpenGL...
    %SHADERC% -f %INPUT_DIR%\%%s.sc -o %OUTPUT_DIR%\%%s.bin ^
        --type fragment --platform linux --profile 130 ^
        -i %BGFX_PATH%\src --varyingdef %INPUT_DIR%\varying.def.sc
    if errorlevel 1 echo     WARNING: Failed to compile %%s.sc for OpenGL
)

REM Compile compute shaders for OpenGL
for %%s in (%COMPUTE_SHADERS%) do (
    echo   Compiling %%s.sc for OpenGL...
    %SHADERC% -f %INPUT_DIR%\%%s.sc -o %OUTPUT_DIR%\%%s.bin ^
        --type compute --platform windows --profile 430 ^
        -i %BGFX_PATH%\src
    if errorlevel 1 echo     WARNING: Failed to compile %%s.sc for OpenGL
)

REM ========================================
REM Vulkan (SPIR-V)
REM ========================================
echo [4/5] Compiling for Vulkan (SPIR-V)...
set OUTPUT_DIR=%BASE_OUTPUT_DIR%\spirv
if not exist %OUTPUT_DIR% mkdir %OUTPUT_DIR%

REM Compile vertex shaders for Vulkan
for %%s in (%VERTEX_SHADERS%) do (
    echo   Compiling %%s.sc for Vulkan...
    %SHADERC% -f %INPUT_DIR%\%%s.sc -o %OUTPUT_DIR%\%%s.bin ^
        --type vertex --platform linux --profile spirv ^
        -i %BGFX_PATH%\src --varyingdef %INPUT_DIR%\varying.def.sc
    if errorlevel 1 echo     WARNING: Failed to compile %%s.sc for Vulkan
)

REM Compile fragment shaders for Vulkan
for %%s in (%FRAGMENT_SHADERS%) do (
    echo   Compiling %%s.sc for Vulkan...
    %SHADERC% -f %INPUT_DIR%\%%s.sc -o %OUTPUT_DIR%\%%s.bin ^
        --type fragment --platform linux --profile spirv ^
        -i %BGFX_PATH%\src --varyingdef %INPUT_DIR%\varying.def.sc
    if errorlevel 1 echo     WARNING: Failed to compile %%s.sc for Vulkan
)

REM Compile compute shaders for Vulkan
for %%s in (%COMPUTE_SHADERS%) do (
    echo   Compiling %%s.sc for Vulkan...
    %SHADERC% -f %INPUT_DIR%\%%s.sc -o %OUTPUT_DIR%\%%s.bin ^
        --type compute --platform windows --profile spirv ^
        -i %BGFX_PATH%\src
    if errorlevel 1 echo     WARNING: Failed to compile %%s.sc for Vulkan
)

REM ========================================
REM Metal (macOS)
REM ========================================
echo [5/5] Compiling for Metal (macOS)...
set OUTPUT_DIR=%BASE_OUTPUT_DIR%\metal
if not exist %OUTPUT_DIR% mkdir %OUTPUT_DIR%

REM Compile vertex shaders for Metal
for %%s in (%VERTEX_SHADERS%) do (
    echo   Compiling %%s.sc for Metal...
    %SHADERC% -f %INPUT_DIR%\%%s.sc -o %OUTPUT_DIR%\%%s.bin ^
        --type vertex --platform osx --profile metal ^
        -i %BGFX_PATH%\src --varyingdef %INPUT_DIR%\varying.def.sc
    if errorlevel 1 echo     WARNING: Failed to compile %%s.sc for Metal
)

REM Compile fragment shaders for Metal
for %%s in (%FRAGMENT_SHADERS%) do (
    echo   Compiling %%s.sc for Metal...
    %SHADERC% -f %INPUT_DIR%\%%s.sc -o %OUTPUT_DIR%\%%s.bin ^
        --type fragment --platform osx --profile metal ^
        -i %BGFX_PATH%\src --varyingdef %INPUT_DIR%\varying.def.sc
    if errorlevel 1 echo     WARNING: Failed to compile %%s.sc for Metal
)

REM Compile compute shaders for Metal
for %%s in (%COMPUTE_SHADERS%) do (
    echo   Compiling %%s.sc for Metal...
    %SHADERC% -f %INPUT_DIR%\%%s.sc -o %OUTPUT_DIR%\%%s.bin ^
        --type compute --platform windows --profile metal ^
        -i %BGFX_PATH%\src
    if errorlevel 1 echo     WARNING: Failed to compile %%s.sc for Metal
)

echo.
echo ========================================
echo Shader compilation complete!
echo ========================================
echo.
echo Compiled shader outputs:
echo   DirectX 11:  %BASE_OUTPUT_DIR%\dx11\
echo   DirectX 12:  %BASE_OUTPUT_DIR%\dx12\
echo   OpenGL:      %BASE_OUTPUT_DIR%\glsl\
echo   Vulkan:      %BASE_OUTPUT_DIR%\spirv\
echo   Metal:       %BASE_OUTPUT_DIR%\metal\
echo.
echo Total shaders compiled: %VERTEX_SHADERS% + %FRAGMENT_SHADERS% + %COMPUTE_SHADERS% x 5 renderers
echo.

REM Optional: List compiled files
echo Verifying compiled files exist:
for %%r in (dx11 dx12 glsl spirv metal) do (
    echo   %%r directory:
    if exist %BASE_OUTPUT_DIR%\%%r\ (
        dir /b %BASE_OUTPUT_DIR%\%%r\*.bin 2>nul | findstr .bin >nul
        if errorlevel 1 (
            echo     No .bin files found
        ) else (
            for /f %%f in ('dir /b %BASE_OUTPUT_DIR%\%%r\*.bin 2^>nul') do echo     %%f
        )
    ) else (
        echo     Directory not found
    )
)

echo.
pause
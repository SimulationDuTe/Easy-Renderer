@echo off
rem ===========================================================================
rem  EasyRenderer 基准程序一键构建
rem  产物：bench.exe（生产配置，含 #pragma omp simd）
rem        bench_nosimd.exe（对照配置，删掉那一行向量化指令）
rem        sizeof_test.exe（打印两阶段交换区结构体尺寸）
rem  依赖：Visual Studio 2022（MSVC）
rem        已构建过主工程，即存在 build\vendored\SDL\Release\SDL3-static.lib
rem ===========================================================================
setlocal
set "HERE=%~dp0"
set "ROOT=%HERE%..\.."

rem ---- 1. 定位 vcvars64.bat ----
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
set "VCVARS="
if exist "%VSWHERE%" for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VCVARS=%%i\VC\Auxiliary\Build\vcvars64.bat"
if not defined VCVARS if exist "F:\VS2022\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=F:\VS2022\VC\Auxiliary\Build\vcvars64.bat"
if not defined VCVARS goto :novc
echo [1/4] MSVC 环境: %VCVARS%
call "%VCVARS%" >nul 2>&1

rem ---- 2. 检查预编译的 SDL3 静态库 ----
set "SDLLIB=%ROOT%\build\vendored\SDL\Release\SDL3-static.lib"
if not exist "%SDLLIB%" goto :nosdl
set LIBS=SDL3-static.lib kernel32.lib user32.lib gdi32.lib winmm.lib imm32.lib ole32.lib oleaut32.lib version.lib uuid.lib advapi32.lib setupapi.lib shell32.lib dinput8.lib dxguid.lib hid.lib cfgmgr32.lib

rem ---- 3. 准备 SIMD 对照头文件 ----
echo [2/4] 准备 SIMD 对照头文件 ...
python "%HERE%prepare_nosimd.py"
if errorlevel 1 goto :fail

pushd "%HERE%"
if not exist obj_simd mkdir obj_simd
if not exist obj_nosimd mkdir obj_nosimd

rem 路径不含空格，这里不加引号，避免 cmd 的嵌套引号问题
set INC_COMMON=/I ..\..\include /I ..\..\vendored\stb_image /I ..\..\vendored\SDL\include
set SRCS=bench.cpp ..\..\src\OBJLoader.cpp ..\..\src\stb_image.cpp

echo [3/4] 编译 bench.exe（生产配置 /openmp:experimental）...
cl /nologo /std:c++17 /EHsc /O2 /MD /DNDEBUG /openmp:experimental /utf-8 %INC_COMMON% %SRCS% /Fo:obj_simd\ /Fe:bench.exe /link /LIBPATH:"%ROOT%\build\vendored\SDL\Release" %LIBS%
if errorlevel 1 goto :fail

echo [4/4] 编译 bench_nosimd.exe（对照配置）...
cl /nologo /std:c++17 /EHsc /O2 /MD /DNDEBUG /openmp:experimental /utf-8 /I .nosimd\include %INC_COMMON% %SRCS% /Fo:obj_nosimd\ /Fe:bench_nosimd.exe /link /LIBPATH:"%ROOT%\build\vendored\SDL\Release" %LIBS%
if errorlevel 1 goto :fail

cl /nologo /std:c++17 /EHsc /O2 /MD /DNDEBUG /utf-8 sizeof_test.cpp /Fo:obj_simd\ /Fe:sizeof_test.exe
if errorlevel 1 goto :fail

echo.
echo === 构建完成 ===
dir /b bench.exe bench_nosimd.exe sizeof_test.exe
popd
endlocal
exit /b 0

:novc
echo [ERROR] 找不到 vcvars64.bat，请编辑本文件手动设置 VCVARS 变量。
endlocal
exit /b 1

:nosdl
echo [ERROR] 缺少 %SDLLIB%
echo         请先在仓库根目录执行:
echo             cmake -S . -B build
echo             cmake --build build --config Release
endlocal
exit /b 1

:fail
echo.
echo [ERROR] 编译失败，请检查上面的错误信息。
popd
endlocal
exit /b 1

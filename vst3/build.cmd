@echo off
rem Configures and builds with the Visual Studio 2022 Build Tools (their own CMake and Ninja).
rem   build.cmd [target] [Release|Debug] [extra cmake configure arguments...]
setlocal
set "VSROOT=C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools"
if not exist "%VSROOT%" set "VSROOT=C:\Program Files\Microsoft Visual Studio\2022\Community"
call "%VSROOT%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
set "PATH=%VSROOT%\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin;%VSROOT%\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja;%PATH%"

set "TARGET=%~1"
if "%TARGET%"=="" set "TARGET=all"
set "CONFIG=%~2"
if "%CONFIG%"=="" set "CONFIG=Release"
set "HERE=%~dp0"
set "BUILD=%HERE%build\%CONFIG%"

cmake -S "%HERE%." -B "%BUILD%" -G Ninja -DCMAKE_BUILD_TYPE=%CONFIG% -DCMAKE_C_COMPILER=cl -DCMAKE_CXX_COMPILER=cl %3 %4 %5 %6 || exit /b 1
cmake --build "%BUILD%" --target %TARGET% || exit /b 1

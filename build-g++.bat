@echo off
setlocal

set "MSYS_BIN=C:\msys64\ucrt64\bin"
if not exist "%MSYS_BIN%\g++.exe" (
    echo g++.exe not found in "%MSYS_BIN%" 1>&2
    exit /b 1
)

set "PATH=%MSYS_BIN%;%PATH%"

where cmake >nul 2>&1
if errorlevel 1 (
    set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
    if exist "%VSWHERE%" (
        for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -property installationPath`) do (
            if exist "%%i\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" (
                set "PATH=%%i\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin;%PATH%"
            )
            if exist "%%i\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe" (
                set "PATH=%%i\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja;%PATH%"
            )
        )
    )
)

cmake -S . -B build-mingw -G Ninja -DCMAKE_BUILD_TYPE=Release -DENABLE_TESTING=ON -DCMAKE_C_COMPILER=gcc -DCMAKE_CXX_COMPILER=g++
if errorlevel 1 exit /b %errorlevel%

cmake --build build-mingw
if errorlevel 1 exit /b %errorlevel%

exit /b 0

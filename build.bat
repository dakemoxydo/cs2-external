@echo off
setlocal
pushd "%~dp0" || exit /b 1

set "PHASE=Locate CMake and CTest"
set "CMAKE_EXE="
for /f "delims=" %%I in ('where cmake.exe 2^>nul') do if not defined CMAKE_EXE set "CMAKE_EXE=%%I"
if not defined CMAKE_EXE set "CMAKE_EXE=%ProgramFiles%\CMake\bin\cmake.exe"
if not exist "%CMAKE_EXE%" goto :failed
for %%I in ("%CMAKE_EXE%") do set "CTEST_EXE=%%~dpIctest.exe"
if not exist "%CTEST_EXE%" goto :failed

set "SOURCE_DIR=%CD:\=/%"
set "RELEASE_DIR=%CD%\build\Release"
set "RELEASE_MODELS=%RELEASE_DIR%\assets\player_preview"
set "GENERATOR=Visual Studio 17 2022"
set "FRESH="
if exist "build\CMakeCache.txt" (
    for /f "usebackq tokens=1,* delims==" %%A in ("build\CMakeCache.txt") do (
        if "%%A"=="CMAKE_HOME_DIRECTORY:INTERNAL" if /i not "%%B"=="%SOURCE_DIR%" set "FRESH=--fresh"
        if "%%A"=="CMAKE_CACHEFILE_DIR:INTERNAL" if /i not "%%B"=="%SOURCE_DIR%/build" set "FRESH=--fresh"
        if "%%A"=="CMAKE_GENERATOR:INTERNAL" if "%%B"=="Visual Studio 16 2019" set "GENERATOR=%%B"
    )
)

set "PHASE=Configure Release build"
echo [BUILD] %PHASE%
"%CMAKE_EXE%" %FRESH% -S . -B build -G "%GENERATOR%" -A x64 -DCS2OVERLAY_MUTATE_BINARY=OFF -DBUILD_TESTING=ON -DCS2OVERLAY_BUILD_TESTS=ON || goto :failed

set "PHASE=Compile Release"
echo [BUILD] %PHASE%
if not defined CMAKE_BUILD_PARALLEL_LEVEL set "CMAKE_BUILD_PARALLEL_LEVEL=1"
"%CMAKE_EXE%" --build build --config Release || goto :failed

set "PHASE=Run Release tests"
echo [BUILD] %PHASE%
"%CTEST_EXE%" --test-dir build -C Release --output-on-failure --no-tests=error || goto :failed

set "PHASE=Copy optional local cache files"
for %%F in (offsets.json client_dll.json offsets.hpp client_dll.hpp) do (
    if exist "offsets\output\%%F" (
        if not exist "%RELEASE_DIR%\cache_offsets" mkdir "%RELEASE_DIR%\cache_offsets"
        copy /Y "offsets\output\%%F" "%RELEASE_DIR%\cache_offsets\%%F" >nul || goto :failed
    )
)

set "PHASE=Install Release build"
echo [BUILD] %PHASE%
"%CMAKE_EXE%" --install build --config Release --prefix "%RELEASE_DIR%" || goto :failed

set "PHASE=Verify offline depth preview"
echo [BUILD] %PHASE%
"%CMAKE_EXE%" -E env "%RELEASE_DIR%\GenesisLauncher.exe" --self-test-scene-preview || goto :failed

set "PHASE=Verify installed agent models"
for %%F in (catalog.json tm_phoenix.glb ctm_sas.glb) do (
    if not exist "%RELEASE_MODELS%\%%F" (
        echo [ERROR] Missing "%RELEASE_MODELS%\%%F". Put the model pack in "assets\player_preview". 1>&2
        goto :failed
    )
)
for %%F in ("assets\player_preview\*.glb") do (
    if exist "%%~fF" if not exist "%RELEASE_MODELS%\%%~nxF" (
        echo [ERROR] Missing "%RELEASE_MODELS%\%%~nxF". 1>&2
        goto :failed
    )
)

echo [BUILD] Ready: "%RELEASE_DIR%\GenesisLauncher.exe"
echo [BUILD] Agent models: "%RELEASE_MODELS%"
set "BUILD_RESULT=0"
goto :finish

:failed
echo [ERROR] %PHASE% failed. 1>&2
set "BUILD_RESULT=1"

:finish
popd
if not defined CI if /i not "%~1"=="--no-pause" pause
exit /b %BUILD_RESULT%

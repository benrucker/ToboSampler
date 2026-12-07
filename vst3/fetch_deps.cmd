@echo off
rem Fetches what the VST3 is built with into deps\ (not kept in the repository): JUCE, ysfx (with patches\ysfx.patch),
rem FFmpeg's shared libraries and nasm. Needs git, curl and tar (all three come with Windows 10 and Git for Windows).
setlocal
set "HERE=%~dp0"
set "DEPS=%HERE%deps"
if not exist "%DEPS%\dl" mkdir "%DEPS%\dl"

if not exist "%DEPS%\JUCE\CMakeLists.txt" (
    git clone --depth 1 --branch 8.0.9 https://github.com/juce-framework/JUCE.git "%DEPS%\JUCE" || exit /b 1
)

if not exist "%DEPS%\ysfx\CMakeLists.txt" (
    git clone https://github.com/JoepVanlier/ysfx.git "%DEPS%\ysfx" || exit /b 1
    git -C "%DEPS%\ysfx" checkout 5c3452fee62583aa3d1b7e877d0c758c4024af89 || exit /b 1
    git -C "%DEPS%\ysfx" submodule update --init thirdparty/dr_libs || exit /b 1
    git -C "%DEPS%\ysfx" apply --ignore-whitespace "%HERE%patches\ysfx.patch" || exit /b 1
)

rem (FFmpeg 8.1, shared, the GPL build: the plugin loads its DLLs from its own bundle)
if not exist "%DEPS%\ffmpeg\ffmpeg-n8.1-latest-win64-gpl-shared-8.1\include" (
    curl -L --fail -o "%DEPS%\dl\ffmpeg.zip" https://github.com/BtbN/FFmpeg-Builds/releases/download/latest/ffmpeg-n8.1-latest-win64-gpl-shared-8.1.zip || exit /b 1
    if not exist "%DEPS%\ffmpeg" mkdir "%DEPS%\ffmpeg"
    tar -xf "%DEPS%\dl\ffmpeg.zip" -C "%DEPS%\ffmpeg" || exit /b 1
)

rem (nasm assembles EEL2's x64 code generator)
if not exist "%DEPS%\nasm\nasm-2.16.03\nasm.exe" (
    curl -L --fail -o "%DEPS%\dl\nasm.zip" https://www.nasm.us/pub/nasm/releasebuilds/2.16.03/win64/nasm-2.16.03-win64.zip || exit /b 1
    if not exist "%DEPS%\nasm" mkdir "%DEPS%\nasm"
    tar -xf "%DEPS%\dl\nasm.zip" -C "%DEPS%\nasm" || exit /b 1
)
echo The dependencies are in "%DEPS%".

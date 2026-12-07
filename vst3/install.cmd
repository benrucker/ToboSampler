@echo off
rem Copies the built plugin into the system's VST3 folder (asks for administrator rights: the folder needs them).
rem   install.cmd            C:\Program Files\Common Files\VST3\Bebo Sampler.vst3
setlocal
set "SRC=%~dp0build\Release\ToboSampler_artefacts\Release\VST3\Bebo Sampler.vst3"
set "DST=%CommonProgramFiles%\VST3\Bebo Sampler.vst3"
if not exist "%SRC%\Contents\x86_64-win\Bebo Sampler.vst3" (
    echo The plugin is not built yet: run build.cmd ToboSampler_VST3 Release
    pause
    exit /b 1
)
net session >nul 2>&1
if errorlevel 1 (
    powershell -NoProfile -Command "Start-Process -FilePath '%~f0' -Verb RunAs"
    exit /b
)
robocopy "%SRC%" "%DST%" /MIR /NFL /NDL /NP /R:1 /W:1
if errorlevel 8 (
    echo.
    echo The copy failed. Is Live open with the plugin loaded? Close it and run this again.
    pause
    exit /b 1
)
echo.
echo Bebo Sampler is installed: %DST%
echo In Live: Preferences, Plug-Ins, "Use VST3 Plug-In System Folders" on, then Rescan.
pause

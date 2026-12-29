@echo off
rem Builds GW-BASIC Games Revived: the exe (CMake + Visual Studio 2022) and the game folder.
setlocal
cd /d "%~dp0"
set CMAKE=cmake
where cmake >nul 2>nul || set CMAKE="%ProgramFiles%\Microsoft Visual Studio\2022\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
%CMAKE% -S port -B port\build || exit /b 1
%CMAKE% --build port\build --config Release || exit /b 1
python tools\build.py %* || exit /b 1

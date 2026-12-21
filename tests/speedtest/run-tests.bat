@echo off
rem Builds and runs the speed test unit tests (Windows, Qt 6.8.3 MSVC).
setlocal
set SRC=%~dp0
set REPO=%~dp0..\..
set OUT=%TEMP%\pheme-speedtest
set QTBIN=C:\Qt\6.8.3\msvc2022_64\bin

call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
if not exist "%OUT%" mkdir "%OUT%"
pushd "%OUT%"
"%QTBIN%\qmake.exe" "%SRC%speedtest.pro" CONFIG+=release || (popd & exit /b 1)
"%REPO%\scripts\jom.exe" /nologo || (popd & exit /b 1)
set PATH=%QTBIN%;%REPO%\libs\windows\lib\x64;%PATH%
release\tst_speedtest.exe -o "%OUT%\results.txt,txt"
set RC=%ERRORLEVEL%
type "%OUT%\results.txt"
popd
exit /b %RC%

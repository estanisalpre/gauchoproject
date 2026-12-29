@echo off
rem Compila gaucho.dll y las pruebas en build\. Requiere Visual Studio con C++.
setlocal
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -prerelease -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VS=%%i"
if not defined VS echo No se encontro Visual Studio con C++ & exit /b 1
rem pushd acepta rutas \\wsl.localhost
pushd "%~dp0" || exit /b 1
rem Usa el Windows SDK mas nuevo que este completo (hay instalaciones a medias)
set "KITS=%ProgramFiles(x86)%\Windows Kits\10\Include"
for /d %%d in ("%KITS%\10.*") do if exist "%%d\shared\specstrings_strict.h" if exist "%%d\ucrt\stdio.h" set "WINSDK=%%~nxd"
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" %WINSDK% >nul || exit /b 1
if not exist build mkdir build
set FLAGS=/nologo /std:c++17 /utf-8 /O2 /W4 /WX /EHsc /MT /DNOMINMAX /DWIN32_LEAN_AND_MEAN /external:W0 /external:I third_party\scs-sdk\include /external:I third_party\scs-sdk\include\common /Fobuild\
cl %FLAGS% /LD src\plugin.cpp src\render.cpp /Fe:build\gaucho.dll /link /DEF:src\gaucho.def ws2_32.lib user32.lib gdi32.lib || goto :fail
cl %FLAGS% test\core_test.cpp src\render.cpp /Fe:build\core_test.exe /link user32.lib gdi32.lib || goto :fail
cl %FLAGS% test\fake_game.cpp /Fe:build\fake_game.exe || goto :fail
cl %FLAGS% /LD observer\observer.cpp /Fe:build\gaucho-observador.dll /link /DEF:observer\observer.def || goto :fail
cl %FLAGS% observer\spy_test.cpp /Fe:build\spy_test.exe || goto :fail
cl %FLAGS% /LD spawner\spawner.cpp /Fe:build\gaucho-aparicion.dll /link /DEF:spawner\spawner.def user32.lib || goto :fail
popd
exit /b 0
:fail
popd
exit /b 1

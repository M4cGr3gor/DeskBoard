@echo off
setlocal
rem Siempre en UTF-8: cl escribe el prefijo de /showIncludes ("Nota: inclusión del archivo:") con la página de códigos
rem de la consola. Si CMake lo detecta con una (850) y se compila con otra (65001), Ninja no reconoce el prefijo, no ve
rem ninguna dependencia de los .h y un .h cambiado deja objetos viejos (el programa se cuelga al arrancar).
chcp 65001 >nul
call "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul || exit /b 1
cd /d "%~dp0"
rem Una carpeta build configurada sin UTF-8 se regenera (una sola vez; la marca la deja la configuración).
if exist build\build.ninja if not exist build\utf8.ok rmdir /s /q build
if not exist build\build.ninja cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release >nul || exit /b 1
if not exist build\utf8.ok type nul > build\utf8.ok
cmake --build build || exit /b 1
if /i "%1"=="test" build\deskboard_tests.exe

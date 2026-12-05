@echo off
setlocal EnableExtensions
rem ===== Compila la MSXGr.dll de substitucio (32 bits) i les eines de prova =====
rem Executa aquest script des de qualsevol lloc: treballa sobre la carpeta arrel del projecte.
rem Si has instal.lat les coses en un altre lloc, edita aquestes dues rutes:
set "GCC32=C:\winlibs32\mingw32\bin"
set "LIBUSB=C:\libusb"

cd /d "%~dp0.."
set "PATH=%GCC32%;%PATH%"

where gcc >nul 2>nul
if errorlevel 1 (
  echo ERROR: no trobo gcc a "%GCC32%". Edita GCC32 a dalt de build_dll.bat.
  exit /b 1
)
for /f "delims=" %%m in ('gcc -dumpmachine') do set "MACHINE=%%m"
echo Compilador: %MACHINE%
echo %MACHINE% | find "i686" >nul
if errorlevel 1 (
  echo ERROR: aquest gcc no es de 32 bits. Cal la versio i686 de WinLibs.
  exit /b 1
)

set "LIBUSB_INC="
if exist "%LIBUSB%\include\libusb.h" set "LIBUSB_INC=%LIBUSB%\include"
if exist "%LIBUSB%\include\libusb-1.0\libusb.h" set "LIBUSB_INC=%LIBUSB%\include\libusb-1.0"
if "%LIBUSB_INC%"=="" (
  echo ERROR: no trobo libusb.h dins "%LIBUSB%\include". Edita LIBUSB a dalt de build_dll.bat.
  exit /b 1
)
set "LIBUSB_DLL=%LIBUSB%\MinGW32\dll\libusb-1.0.dll"
if not exist "%LIBUSB_DLL%" (
  echo ERROR: no trobo "%LIBUSB_DLL%", la DLL de 32 bits de libusb.
  exit /b 1
)

if not exist dist mkdir dist

echo Compilant MSXGr.dll ...
gcc -shared -O2 -Wall -Wno-deprecated-declarations -I"%LIBUSB_INC%" src\msxgr_dll.c src\msxgr.def -o dist\MSXGr.dll "%LIBUSB_DLL%" -static-libgcc -Wl,--kill-at
if errorlevel 1 (
  echo ERROR compilant MSXGr.dll
  exit /b 1
)

echo Compilant grtest.exe ...
gcc -O2 -Wall tools\grtest.c -o dist\grtest.exe
if errorlevel 1 (
  echo ERROR compilant grtest.exe
  exit /b 1
)

rem La libusb de MinGW32 es diu internament msys-usb-1.0.dll: MSXGr.dll la demana amb aquest nom.
copy /y "%LIBUSB_DLL%" dist\libusb-1.0.dll >nul
copy /y "%LIBUSB_DLL%" dist\msys-usb-1.0.dll >nul
copy /y config\MSXGr.ini.example dist\ >nul

echo.
echo Fet. Fitxers a la carpeta dist:
dir /b dist
echo.
echo Seguent pas: executa dist\grtest.exe amb el lector connectat (vegeu docs\GUIA_WINDOWS.md, pas 5).
pause

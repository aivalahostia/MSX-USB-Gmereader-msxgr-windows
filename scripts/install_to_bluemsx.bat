@echo off
setlocal EnableExtensions
cd /d "%~dp0.."
if "%~1"=="" (
  echo Us: install_to_bluemsx.bat "C:\Program Files ^(x86^)\blueMSX"
  echo Si blueMSX es a Program Files, executa aquest script com a administrador.
  exit /b 1
)
set "DEST=%~1"
if not exist "%DEST%\blueMSX.exe" (
  echo ERROR: no trobo blueMSX.exe a "%DEST%".
  exit /b 1
)
if not exist dist\MSXGr.dll (
  echo ERROR: primer executa build_dll.bat
  exit /b 1
)
rem Guarda la MSXGr.dll que hi hagi (per exemple l'original) un sol cop
if exist "%DEST%\MSXGr.dll" if not exist "%DEST%\MSXGr.dll.orig" copy /y "%DEST%\MSXGr.dll" "%DEST%\MSXGr.dll.orig" >nul
copy /y dist\MSXGr.dll "%DEST%\" >nul || goto :fail
copy /y dist\libusb-1.0.dll "%DEST%\" >nul || goto :fail
copy /y dist\msys-usb-1.0.dll "%DEST%\" >nul || goto :fail
echo Instal.lat a "%DEST%".
exit /b 0
:fail
echo ERROR copiant els fitxers. Executa aquest script com a administrador.
exit /b 1

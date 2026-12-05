# Historial de canvis

Format inspirat en [Keep a Changelog](https://keepachangelog.com/).

## [1.0.0] - 2026-11-07

Primera versió publicada.

### Afegit
- `MSXGr.dll` de substitució amb el mateix API C que l'original (12 funcions `MSXGR_*`), sobre libusb/WinUSB.
- Memòria cau de lectura (línies d'1 KB, s'invalida a cada escriptura) i neteja de bytes sobrants del lector.
- Funció `MSXGR_OpenReplacement` per identificar aquesta DLL.
- Configuració opcional a `MSXGr.ini` (`cache_line`, `flush_ms`, `grace_ms`, `debug`) i registre de diagnòstic `msxgrlog.txt`.
- Eina `grtest` (càrrega de la DLL, identificació, estat de la ranura, lectura de `4000h`, i comprovació de dependències en cas d'error 126).
- Scripts `build_dll.bat` i `install_to_bluemsx.bat`.
- Proves contra un lector simulat (`make test`).
- Documentació: guia de Windows, API i protocol.

### Limitacions conegudes
- No s'exporten les funcions `MSXGRVB_*`; `MSXGR_SetEventNotification` és un esquelet.
- Provat només amb un lector Sunrise (AC02) i blueMSX de 32 bits.

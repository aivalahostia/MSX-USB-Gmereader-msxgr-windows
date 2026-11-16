[README.md](https://github.com/user-attachments/files/34938042/README.md)
# msxgr-windows

**`MSXGr.dll` de substitució per al MSX Game Reader d'ASCII / Sunrise a Windows 11, per usar-lo amb blueMSX.**

> **English summary.** Open-source replacement for ASCII's `MSXGr.dll` (same C API) that talks to the MSX Game Reader cartridge adapter through libusb/WinUSB instead of the 2004 WinDriver kernel driver, which does not work on Windows 11. Built for 32-bit programs such as blueMSX. Docs are in Catalan.

| | |
|---|---|
| Plataforma | Windows 11 (DLL de **32 bits**) |
| Llicència | GPL-2.0 |
| Versió | 1.0.0 |
| Estat | funciona amb un lector Sunrise i blueMSX de 32 bits (vegeu [Estat de les proves](#estat-de-les-proves)) |

## Què fa

El lector de cartutxos MSX d'ASCII (i el de Sunrise) només s'havia pogut usar amb el programari d'ASCII, que carregava un driver de nucli antic (WinDriver, 2004) que no funciona a Windows 11. blueMSX l'usa carregant la `MSXGr.dll` original.

Aquest projecte és una `MSXGr.dll` nova amb **el mateix API C**, que parla amb el lector per **WinUSB** amb libusb. No és un driver de nucli: només cal instal·lar WinUSB al dispositiu (amb Zadig) i posar la DLL a la carpeta de blueMSX.

    blueMSX.exe ──▶ MSXGr.dll (aquest projecte) ──▶ libusb ──▶ WinUSB ──▶ lector ──▶ cartutx MSX

Extres respecte a l'original:

- memòria cau de lectura (blueMSX llegeix en blocs de 256 bytes);
- neteja dels bytes sobrants que de tant en tant deixa el lector;
- registre de diagnòstic opcional (`debug=1`);
- eina `grtest` que comprova la DLL pas a pas i diu on falla.

> **Procés complet, pas a pas** (de zero fins que blueMSX llegeix el cartutx). La mateixa guia és a [`docs/GUIA_WINDOWS.md`](docs/GUIA_WINDOWS.md).

## 2. El que necessites

| Programa | Per a què | On |
|---|---|---|
| WinLibs GCC de **32 bits (i686)** | compilar la DLL | winlibs.com (zip) |
| libusb per a Windows (`libusb-1.0.xx.7z`) | la biblioteca USB | github.com/libusb/libusb/releases |
| 7-Zip | descomprimir el `.7z` | 7-zip.org |
| Zadig | instal·lar WinUSB al lector | zadig.akeo.ie |

Recomanació de carpetes (sense accents ni espais): WinLibs a `C:\winlibs32`, libusb a `C:\libusb` i aquest paquet a `C:\msxgr`.

Comprova la llibreria libusb descomprimida: ha de contenir `include\libusb.h` (o `include\libusb-1.0\libusb.h`) i `MinGW32\dll\libusb-1.0.dll`. Dins de WinLibs ha d'haver-hi `mingw32\bin\gcc.exe`.

> No facis servir MSYS2 per a això: ha anat retirant els paquets de 32 bits (per exemple `mingw-w64-i686-libusb` ja no es troba) i la shell «MinGW32» pot no funcionar. WinLibs no en depèn.

## 3. Instal·la el driver USB (Zadig)

1. Connecta el lector.
2. Obre Zadig i marca **Options > List All Devices**.
3. Tria el dispositiu amb USB ID **1125 AC01** o **1125 AC02** (pot sortir amb un nom genèric).
4. Com a driver de destinació, **WinUSB**, i prem **Install Driver** (o **Replace Driver**).
5. **No toquis cap altre dispositiu.**

## 4. Compila la DLL

### 4.1 Amb l'script (recomanat)

1. Descomprimeix el projecte (`msxgr-windows-v1.0.0.zip`) a `C:\msxgr`.
2. Si has posat WinLibs i libusb en altres carpetes, obre `scripts\build_dll.bat` amb el Bloc de notes i edita les dues línies de dalt (`GCC32` i `LIBUSB`).
3. Fes doble clic a `scripts\build_dll.bat` (o executa'l des de `cmd`).
4. L'script comprova que el compilador és de 32 bits, que troba `libusb.h` i la DLL de libusb, i deixa a la carpeta `dist`: `MSXGr.dll`, `libusb-1.0.dll`, `msys-usb-1.0.dll`, `grtest.exe` i `MSXGr.ini.example`.

### 4.2 A mà (si l'script falla)

A `cmd` (el `PATH` només val per a aquesta finestra; l'has de tornar a posar si n'obres una de nova):

    set PATH=C:\winlibs32\mingw32\bin;%PATH%
    gcc -dumpmachine
    cd /d C:\msxgr
    mkdir dist
    gcc -shared -O2 -Wall -Wno-deprecated-declarations -IC:\libusb\include src\msxgr_dll.c src\msxgr.def -o dist\MSXGr.dll C:\libusb\MinGW32\dll\libusb-1.0.dll -static-libgcc -Wl,--kill-at
    gcc -O2 -Wall tools\grtest.c -o dist\grtest.exe
    copy C:\libusb\MinGW32\dll\libusb-1.0.dll dist\libusb-1.0.dll
    copy C:\libusb\MinGW32\dll\libusb-1.0.dll dist\msys-usb-1.0.dll

`gcc -dumpmachine` ha de dir `i686-w64-mingw32`. Comprovació final: `objdump -f dist\MSXGr.dll` ha de dir `pei-i386` (32 bits).

**Per què la còpia `msys-usb-1.0.dll`?** La libusb de MinGW32 s'anomena internament `msys-usb-1.0.dll`; en enllaçar-hi directament, la nostra DLL la demana amb aquest nom. Sense la còpia, Windows dóna l'**error 126**.

## 5. Prova la DLL sense blueMSX

1. Connecta el lector amb un cartutx.
2. Executa `dist\grtest.exe` (des de la carpeta `dist`).
3. Resultat esperat:

        Loaded file: ...\dist\MSXGr.dll
        OK: this is the open-source replacement (...)
        OK: MSXGR_Init -> 0 (No error)
        Slot 1: status 01 FF 00 (ok)
          memory at 4000h: 41 42 ...   <- 'AB' header: this is an MSX ROM
        DONE: the DLL works with this reader.

Opcional: copia-hi `grdump.exe` (de Vincent van Dam) i executa `grdump -l`: ha de dir `Found MSX Game Reader, Slot 1, cartridge inserted.`

## 6. Instal·la-la a blueMSX

1. Troba la carpeta de blueMSX (la que té `blueMSX.exe`); comprova que és de 32 bits al Gestor de tasques.
2. Opció A: executa `scripts\install_to_bluemsx.bat "C:\Program Files (x86)\blueMSX"` **com a administrador**. Si hi havia una `MSXGr.dll`, en fa una còpia a `MSXGr.dll.orig`.
3. Opció B, a mà: copia a la carpeta de blueMSX `MSXGr.dll`, `libusb-1.0.dll` i `msys-usb-1.0.dll`. Si és a `Program Files`, l'Explorador et demanarà permís d'administrador.
4. Posa un cartutx al lector i, a la configuració del cartutx de blueMSX (Slot 1 o 2), tria el Game Reader. (No he pogut verificar el nom exacte del menú a cada versió.)

### Opcions (`MSXGr.ini`, opcional)

Copia `config\MSXGr.ini.example` com a `MSXGr.ini` al costat de la DLL. Valors: `cache_line` (64–4096, potència de 2; 0 = sense memòria cau; per defecte 1024), `flush_ms`, `grace_ms` i `debug`.

Amb `debug=1` es crea `msxgrlog.txt` **al costat de la DLL** amb totes les crides (si blueMSX és a `Program Files`, Windows pot redirigir-lo a `%LOCALAPPDATA%\VirtualStore\...`). **Posa `debug=0` quan acabis**: escriure al disc a cada crida alenteix l'emulació.

## 7. Si alguna cosa falla

| Símptoma | Causa probable | Què fer |
|---|---|---|
| `gcc` no es reconeix | el `PATH` es perd en tancar `cmd` | repeteix el `set PATH=...` o fes servir `build_dll.bat` |
| `libusb.h: No such file` | carpeta de libusb incorrecta | comprova `LIBUSB` (a `build_dll.bat`) i que hi ha `include\libusb.h` |
| `grtest`: error **126** | falta una DLL | comprova que hi ha `libusb-1.0.dll` i `msys-usb-1.0.dll` a la mateixa carpeta; `grtest --deps MSXGr.dll` mostra què falta |
| `grtest`: error **193** | DLL i programa de bitness diferent | tot ha de ser de 32 bits |
| «this is NOT the open-source replacement» o «Internal system error» | s'ha carregat l'`MSXGr.dll` **original** (p. ex. la de `C:\Windows`) | `where MSXGr.dll`; posa la nova al costat del programa |
| `MSXGR_Init` bé però cap lector | WinUSB no instal·lat, o lector desconnectat | repeteix el pas 3 (Zadig); prova un altre port USB |
| blueMSX no el veu | DLL a una carpeta equivocada, o blueMSX de 64 bits | comprova la carpeta, el nom dels 3 fitxers i els 32 bits; activa `debug=1` |

## 8. Desfer-ho

- **blueMSX:** esborra de la seva carpeta `MSXGr.dll`, `libusb-1.0.dll` i `msys-usb-1.0.dll` (i, si en tens, restaura `MSXGr.dll.orig` com a `MSXGr.dll`).
- **Lector:** al Gestor de dispositius, desinstal·la el dispositiu amb driver WinUSB i torna'l a connectar. El driver original d'ASCII (WinDriver, 2004) probablement no funciona a Windows 11.

## 9. Limitacions conegudes

- Provat amb un únic lector (Sunrise, AC02) i amb blueMSX de 32 bits.
- No s'exporten les funcions `MSXGRVB_*` (per a Visual Basic) i `MSXGR_SetEventNotification` no fa res.
- Cada accés a memòria passa per USB (uns ms). La DLL té una memòria cau de lectura que s'invalida a cada escriptura; blueMSX llegeix en blocs de 256 bytes.
- De tant en tant el lector envia bytes sobrants (de pocs bytes a uns quants kilobytes); la DLL els descarta abans de cada lectura. No se sap què els provoca.
- No s'ha provat l'escriptura a cartutxos amb SRAM o flash.

## Estructura del repositori

    msxgr-windows/
    ├── README.md                 aquest fitxer
    ├── LICENSE                   GPL-2.0
    ├── CHANGELOG.md              historial de canvis
    ├── CONTRIBUTING.md           com informar d'errors i col·laborar
    ├── Makefile                  només per a proves de desenvolupament (make test)
    ├── src/
    │   ├── msxgr_dll.c           codi font de la DLL
    │   └── msxgr.def             funcions exportades
    ├── tools/
    │   └── grtest.c              eina de prova (carrega la DLL i diu on falla)
    ├── scripts/
    │   ├── build_dll.bat         compila la DLL i grtest.exe a dist\
    │   └── install_to_bluemsx.bat  copia els fitxers a la carpeta de blueMSX
    ├── config/
    │   └── MSXGr.ini.example     opcions de la DLL
    ├── docs/
    │   ├── GUIA_WINDOWS.md       guia de compilació i instal·lació
    │   ├── API.md                funcions que exporta la DLL
    │   └── PROTOCOL.md           com parla el lector per USB
    └── tests/                    proves contra un lector simulat (no calen maquinari ni Windows)

## Estat de les proves

**Provat amb el lector real:** lector Sunrise (AC02), Windows 11, blueMSX de 32 bits (llegeix i executa un cartutx), `grdump.exe` v0.5d (bolcat de 128 KB idèntic a un bolcat fet a part) i `grtest`.

**Provat només amb un lector simulat** (`make test`): bancs, lectures de 32 KB, cau, bytes sobrants, ports d'E/S, errors, lector connectat després d'iniciar.

**No provat:** el lector d'ASCII (AC01), altres emuladors, altres versions de blueMSX, escriptura a cartutxos amb SRAM o flash, i l'ús des de programes de 64 bits (no es pot: la DLL és de 32 bits).

## Limitacions

- Cada accés a memòria passa per USB (uns mil·lisegons). La cau ajuda, però no es pot garantir que tots els jocs vagin fluids.
- No s'exporten les funcions `MSXGRVB_*` (Visual Basic); `MSXGR_SetEventNotification` no fa res.
- Mentre el lector tingui WinUSB, l'MSXPLAYer original (que usa WinDriver) no el veurà.
- El lector envia de tant en tant bytes sobrants; la DLL els descarta, però no se sap què els provoca (vegeu [`docs/PROTOCOL.md`](docs/PROTOCOL.md)).

## Documentació

- [`docs/GUIA_WINDOWS.md`](docs/GUIA_WINDOWS.md): compilar, instal·lar, provar i resoldre problemes.
- [`docs/API.md`](docs/API.md): funcions exportades, codis d'error i comportament.
- [`docs/PROTOCOL.md`](docs/PROTOCOL.md): protocol USB i particularitats del firmware.

## Proves de desenvolupament

A Linux, WSL o MSYS2 (no cal Windows ni el lector):

    make test

Compila la DLL contra un lector simulat (`tests/fakeusb.c`, amb una capçalera de libusb només per a proves) i en comprova el comportament.

## Avís

Projecte independent: no té cap relació amb ASCII, Sunrise ni blueMSX. Fes-lo servir sota la teva responsabilitat i només amb cartutxos que posseeixis; la legalitat de fer-ne còpies depèn del teu país.

## Llicència i crèdits

GPL-2.0 (vegeu [`LICENSE`](LICENSE)). L'API reproduït és el que descriu el `msxgr.h` de Vincent van Dam (grdump). El protocol ve de la feina de psxdev (biblioteca d'espai d'usuari per a Linux) i de l'anàlisi del `MSXGr.dll` original. libusb és LGPL i no s'inclou en aquest repositori.

# Com col·laborar

## Informar d'un problema

Perquè es pugui entendre, adjunta:

1. El sistema i el lector (Windows 11, ID USB `1125:AC01` o `AC02`).
2. La sortida **sencera** de `dist\grtest.exe`.
3. Si el problema és amb un programa (blueMSX…): el `msxgrlog.txt` amb `debug=1` a `MSXGr.ini`, i quina versió del programa és (i si és de 32 bits).
4. El nom del cartutx i què passa exactament.

## Proves

    make test

Han de passar totes abans d'enviar canvis. Si afegeixes una funcionalitat, afegeix-hi la prova a `tests/test_msxgr_dll.c`.

## Estil

- C99 (`-std=gnu99`), codi portable: `#ifdef _WIN32` només quan calgui.
- No es poden fer servir funcions de libusb fora del subconjunt que ja té `tests/stub/libusb.h` sense afegir-les també al simulador (`tests/fakeusb.c`).
- Tot el codi és GPL-2.0.

## Què seria especialment útil

- Proves amb el lector d'ASCII (AC01) i amb altres versions de blueMSX.
- Mesures de rendiment amb jocs reals.
- Informació sobre l'origen dels bytes sobrants que envia el lector (vegeu `docs/PROTOCOL.md`).

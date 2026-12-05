# Nomes per a desenvolupament (Linux, WSL o MSYS2): prova la logica de la DLL contra un lector simulat.
# Per compilar la DLL de Windows feu servir scripts\build_dll.bat (vegeu docs\GUIA_WINDOWS.md).
CC ?= gcc

test: tests/test_msxgr_dll.c tests/fakeusb.c src/msxgr_dll.c
	$(CC) -std=gnu99 -Wall -Itests/stub tests/test_msxgr_dll.c tests/fakeusb.c src/msxgr_dll.c -o dlltest -lpthread
	./dlltest

clean:
	rm -f dlltest

.PHONY: test clean

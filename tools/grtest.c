/*
 * grtest: checks MSXGr.dll the way a client program (blueMSX, grdump) would use it.
 *   Windows: grtest.exe   (loads MSXGr.dll from the same folder)       Linux test build: grtest ./libmsxgr.so
 * It reports exactly where things fail: DLL not found / wrong 32-64 bit, missing libusb, no reader, bad status, read.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#define LIBHANDLE HMODULE
#define SYM(h, n) ((void *)GetProcAddress(h, n))
#else
#include <dlfcn.h>
#define LIBHANDLE void *
#define SYM(h, n) dlsym(h, n)
#endif


/* ---------------------------------------------------------------------------------------------
 * Dependency check: lists the DLLs a file imports and, on Windows, whether each one can be found.
 * Used automatically when loading fails with error 126 ("module not found"), or with: grtest --deps file.dll
 * ------------------------------------------------------------------------------------------- */
static unsigned rd16(const unsigned char *p) { return p[0] | (p[1] << 8); }
static unsigned rd32(const unsigned char *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((unsigned)p[3] << 24); }

static long rva2off(const unsigned char *sec, int nsec, unsigned rva)
{
	int i;
	for (i = 0; i < nsec; i++)
	{
		unsigned va = rd32(sec + i * 40 + 12), vs = rd32(sec + i * 40 + 8), raw = rd32(sec + i * 40 + 16), ptr = rd32(sec + i * 40 + 20);
		if (rva >= va && rva < va + (vs > raw ? vs : raw)) return (long)(ptr + (rva - va));
	}
	return -1;
}

/* returns number of imported DLL names (max 'max'), or -1 on error; *machine = 0x14C (32-bit) / 0x8664 (64-bit) */
static int pe_imports(const char *path, char names[][64], int max, unsigned *machine)
{
	FILE *f = fopen(path, "rb");
	unsigned char *d;
	long sz, lfa, imp, off;
	int n = 0, nsec;
	const unsigned char *pe, *opt, *sec;
	unsigned optsz, magic, dirOff, impRva;
	if (!f) return -1;
	fseek(f, 0, SEEK_END); sz = ftell(f); fseek(f, 0, SEEK_SET);
	d = (unsigned char *)malloc((size_t)sz);
	if (!d || fread(d, 1, (size_t)sz, f) != (size_t)sz) { fclose(f); free(d); return -1; }
	fclose(f);
	if (sz < 0x100 || d[0] != 'M' || d[1] != 'Z') { free(d); return -1; }
	lfa = (long)rd32(d + 0x3C);
	if (lfa + 24 > sz || memcmp(d + lfa, "PE\0\0", 4)) { free(d); return -1; }
	pe = d + lfa;
	*machine = rd16(pe + 4);
	nsec = (int)rd16(pe + 6);
	optsz = rd16(pe + 20);
	opt = pe + 24;
	magic = rd16(opt);
	dirOff = magic == 0x20b ? 112 : 96;
	impRva = rd32(opt + dirOff + 8);
	sec = opt + optsz;
	if (impRva == 0) { free(d); return 0; }
	imp = rva2off(sec, nsec, impRva);
	while (imp > 0 && imp + 20 <= sz && n < max)
	{
		const unsigned char *desc = d + imp;
		unsigned nameRva = rd32(desc + 12);
		if (nameRva == 0) break;
		off = rva2off(sec, nsec, nameRva);
		if (off > 0 && off < sz)
		{
			strncpy(names[n], (const char *)d + off, 63);
			names[n][63] = 0;
			n++;
		}
		imp += 20;
	}
	free(d);
	return n;
}

#ifdef _WIN32
static int file_exists(const char *p) { DWORD a = GetFileAttributesA(p); return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY); }
#endif

static void check_deps(const char *path, int depth)
{
	char names[64][64];
	unsigned machine = 0;
	int n, i;
	char dir[512];
	size_t l;
	if (depth > 3) return;
	n = pe_imports(path, names, 64, &machine);
	if (n < 0) { printf("%*s(cannot read %s)\n", depth * 2, "", path); return; }
	printf("%*s%s  [%s], needs:\n", depth * 2, "", path, machine == 0x14C ? "32-bit" : machine == 0x8664 ? "64-bit" : "?");
	strncpy(dir, path, sizeof dir - 1); dir[sizeof dir - 1] = 0;
	l = strlen(dir);
	while (l > 0 && dir[l - 1] != '\\' && dir[l - 1] != '/') l--;
	dir[l] = 0;
	for (i = 0; i < n; i++)
	{
#ifdef _WIN32
		char cand[600];
		HMODULE m;
		snprintf(cand, sizeof cand, "%s%s", dir, names[i]);
		if (file_exists(cand))
		{
			printf("%*s  %-40s FOUND in the same folder\n", depth * 2, "", names[i]);
			check_deps(cand, depth + 1);
		}
		else if ((m = LoadLibraryExA(names[i], NULL, DONT_RESOLVE_DLL_REFERENCES)) != NULL)
		{
			printf("%*s  %-40s found (system)\n", depth * 2, "", names[i]);
			FreeLibrary(m);
		}
		else
		{
			printf("%*s  %-40s **MISSING** (error %lu)\n", depth * 2, "", names[i], (unsigned long)GetLastError());
		}
#else
		printf("%*s  %s\n", depth * 2, "", names[i]);
#endif
	}
}

typedef int (*f_init)(void);
typedef void (*f_uninit)(void);
typedef int (*f_ver)(void);
typedef char *(*f_err)(int);
typedef int (*f_slot)(int);
typedef int (*f_status)(int, int *);
typedef int (*f_rw)(int, char *, int, int);

int main(int argc, char **argv)
{
	const char *name = argc > 1 ? argv[1] : "MSXGr.dll";
	if (argc > 2 && !strcmp(argv[1], "--deps")) { check_deps(argv[2], 0); return 0; }
	LIBHANDLE h;
	f_init Init; f_uninit Uninit; f_ver GetVersion; f_err Err2Str; f_slot IsSlotEnable; f_status GetSlotStatus; f_rw ReadMemory;
	int slot, found = 0, r;

#ifdef _WIN32
	{
		char full[MAX_PATH];
		const char *target = name;
		if (argc <= 1)
		{
			/* prefer the DLL next to grtest.exe over any copy in System32 / PATH */
			DWORD n = GetModuleFileNameA(NULL, full, (DWORD)sizeof full);
			while (n > 0 && full[n - 1] != '\\' && full[n - 1] != '/') n--;
			if (n + 10 < sizeof full) { strcpy(full + n, "MSXGr.dll"); target = full; }
		}
		h = LoadLibraryExA(target, NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
		if (!h)
		{
			DWORD e = GetLastError();
			printf("FAIL: cannot load %s (Windows error %lu).\n", target, (unsigned long)e);
			if (e == 126)
			{
				printf("  -> 126: the DLL or one of its dependencies is missing. Dependency check:\n");
				check_deps(target, 0);
			}
			if (e == 193) printf("  -> 193: wrong bitness. This program and the DLL must both be 32-bit (or both 64-bit).\n");
			return 1;
		}
		{
			char loaded[MAX_PATH];
			if (GetModuleFileNameA(h, loaded, (DWORD)sizeof loaded)) printf("Loaded file: %s\n", loaded);
		}
	}
#else
	h = dlopen(name, RTLD_NOW);
	if (!h) { printf("FAIL: cannot load %s: %s\n", name, dlerror()); return 1; }
#endif
	printf("OK: %s loaded.\n", name);
	Init = (f_init)SYM(h, "MSXGR_Init"); Uninit = (f_uninit)SYM(h, "MSXGR_Uninit"); GetVersion = (f_ver)SYM(h, "MSXGR_GetVersion");
	Err2Str = (f_err)SYM(h, "MSXGR_Err2Str"); IsSlotEnable = (f_slot)SYM(h, "MSXGR_IsSlotEnable");
	GetSlotStatus = (f_status)SYM(h, "MSXGR_GetSlotStatus"); ReadMemory = (f_rw)SYM(h, "MSXGR_ReadMemory");
	if (!Init || !Uninit || !GetVersion || !Err2Str || !IsSlotEnable || !GetSlotStatus || !ReadMemory)
	{
		printf("FAIL: the DLL does not export all the MSXGR_* functions.\n");
		return 1;
	}
	printf("OK: version 0x%08X\n", (unsigned)GetVersion());
	{
		typedef const char *(*f_id)(void);
		f_id id = (f_id)SYM(h, "MSXGR_OpenReplacement");
		if (id) printf("OK: this is the open-source replacement (%s).\n", id());
		else printf("WARNING: this is NOT the open-source replacement: it looks like the ORIGINAL ASCII MSXGr.dll,\n"
		            "  which needs the old WinDriver driver and fails on Windows 11. Put the new MSXGr.dll next to grtest.exe.\n");
	}
	r = Init();
	printf("%s: MSXGR_Init -> %d (%s)\n", r == 0 ? "OK" : "FAIL", r, Err2Str(r));
	if (r != 0) return 1;
	for (slot = 0; slot < 16; slot++)
	{
		int st[3] = {0, 0, 0};
		char buf[32];
		if (!IsSlotEnable(slot)) continue;
		found++;
		r = GetSlotStatus(slot, st);
		printf("Slot %d: status %02X %02X %02X (%s)\n", slot, st[0], st[1], st[2], r == 0 ? "ok" : Err2Str(r));
		if (r == 0 && st[1])
		{
			memset(buf, 0, sizeof buf);
			r = ReadMemory(slot, buf, 0x4000, 16);
			if (r == 0)
			{
				int i;
				printf("  memory at 4000h:");
				for (i = 0; i < 16; i++) printf(" %02X", (unsigned char)buf[i]);
				printf("%s\n", ((unsigned char)buf[0] == 'A' && (unsigned char)buf[1] == 'B') ? "   <- 'AB' header: this is an MSX ROM" : "");
			}
			else printf("  FAIL reading memory: %d (%s)\n", r, Err2Str(r));
		}
		else if (r == 0) printf("  no cartridge detected in this slot\n");
	}
	if (!found)
	{
		printf("FAIL: no reader found. Check: WinUSB installed with Zadig for USB ID 1125:AC01/AC02; reader plugged in; libusb-1.0.dll (32-bit) next to the DLL.\n");
		Uninit();
		return 2;
	}
	Uninit();
	printf("DONE: the DLL works with this reader.\n");
	return 0;
}

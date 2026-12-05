/* Tests the MSXGr.dll replacement (source/msxgr_dll.c) against the fake reader in fakeusb.c */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int MSXGR_Init(void); void MSXGR_Uninit(void); char *MSXGR_Err2Str(int); int MSXGR_GetVersion(void);
int MSXGR_IsSlotEnable(int); int MSXGR_GetSlotStatus(int,int*);
int MSXGR_ReadMemory(int,char*,int,int); int MSXGR_WriteMemory(int,char*,int,int);
int MSXGR_ReadIO(int,char*,int,int); int MSXGR_WriteIO(int,char*,int,int);
extern int g_present, g_stale_every, g_submits; extern unsigned char g_rom[256*1024]; extern int g_bank[4];

static int fails = 0;
static void check(const char *n, int c) { printf("%-60s %s\n", n, c ? "OK" : "FAIL"); if (!c) fails++; }

int main(void)
{
	char buf[65536]; int st[3];
	unsigned seed = 7; for (size_t i = 0; i < sizeof g_rom; i++) { seed = seed * 1103515245u + 12345u; g_rom[i] = (unsigned char)(seed >> 16); }

	check("GetVersion = 0x01000006", MSXGR_GetVersion() == 0x01000006);
	check("Err2Str(0) is text", strlen(MSXGR_Err2Str(0)) > 0);
	check("ReadMemory before Init -> error", MSXGR_ReadMemory(1, buf, 0x4000, 16) != 0);

	check("Init = 0", MSXGR_Init() == 0);
	check("IsSlotEnable(1)", MSXGR_IsSlotEnable(1) == 1);
	check("IsSlotEnable(0) and (2) false", MSXGR_IsSlotEnable(0) == 0 && MSXGR_IsSlotEnable(2) == 0);
	check("GetSlotStatus = 01 FF 00", MSXGR_GetSlotStatus(1, st) == 0 && st[0] == 1 && st[1] == 0xFF && st[2] == 0);

	/* walk all 32 banks through window A000 (ASCII8 register 7800) like msxdump does */
	int ok = 1;
	for (int b = 0; b < 32 && ok; b++)
	{
		char bank = (char)b;
		ok = MSXGR_WriteMemory(1, &bank, 0x7800, 1) == 0 && MSXGR_ReadMemory(1, buf, 0xA000, 8192) == 0 &&
		     !memcmp(buf, g_rom + (size_t)b * 8192, 8192);
	}
	check("32 banks read back correctly (8 KB reads)", ok);

	/* 32 KB read spanning two USB chunks */
	{ char z = 0; for (int w = 0; w < 4; w++) { char v = (char)(w + 4); MSXGR_WriteMemory(1, &v, 0x6000 + 0x800 * w, 1); } (void)z; }
	ok = MSXGR_ReadMemory(1, buf, 0x4000, 0x8000) == 0;
	for (int w = 0; w < 4 && ok; w++) ok = !memcmp(buf + w * 8192, g_rom + (size_t)(w + 4) * 8192, 8192);
	check("32 KB read in one call (chunked)", ok);

	/* cache: single-byte reads inside one line cost one USB command */
	{ char v = 9; MSXGR_WriteMemory(1, &v, 0x7800, 1); }
	int s0 = g_submits; ok = 1;
	for (int i = 0; i < 16; i++) { char c; ok &= MSXGR_ReadMemory(1, &c, 0xA000 + i, 1) == 0 && (unsigned char)c == g_rom[9 * 8192 + i]; }
	check("16 one-byte reads -> data right, only 1 USB command", ok && g_submits - s0 == 1);
	{ char v = 10; MSXGR_WriteMemory(1, &v, 0x7800, 1); }
	{ char c; int s1 = g_submits; ok = MSXGR_ReadMemory(1, &c, 0xA000, 1) == 0 && (unsigned char)c == g_rom[10 * 8192] && g_submits > s1;
	  check("write invalidates the cache (new bank is read)", ok); }

	/* stale bytes left by the reader are discarded */
	g_stale_every = 2; ok = 1;
	for (int i = 0; i < 60 && ok; i++)
	{
		char v = (char)(i % 32); MSXGR_WriteMemory(1, &v, 0x7800, 1);
		ok = MSXGR_ReadMemory(1, buf, 0xA000, 4096) == 0 && !memcmp(buf, g_rom + (size_t)(i % 32) * 8192, 4096);
	}
	g_stale_every = 0;
	check("60 reads with stray bytes in the FIFO stay correct", ok);

	/* I/O ports */
	{ char w = 0x5A, r = 0; check("WriteIO/ReadIO round trip", MSXGR_WriteIO(1, &w, 0x77, 1) == 0 && MSXGR_ReadIO(1, &r, 0x77, 1) == 0 && r == 0x5A); }

	check("invalid slot -> error", MSXGR_ReadMemory(5, buf, 0x4000, 16) != 0);
	check("address+length > 64 KB -> error", MSXGR_ReadMemory(1, buf, 0xFFF0, 32) != 0);
	check("NULL buffer -> error", MSXGR_ReadMemory(1, NULL, 0x4000, 16) != 0);

	MSXGR_Uninit();
	check("after Uninit -> error", MSXGR_ReadMemory(1, buf, 0x4000, 16) != 0);

	/* reader plugged in after Init is found by IsSlotEnable (rescan throttled to 1 s) */
	g_present = 0; MSXGR_Init();
	check("no reader: IsSlotEnable(1) false", MSXGR_IsSlotEnable(1) == 0);
	g_present = 1; sleep(2);
	check("reader plugged later is found", MSXGR_IsSlotEnable(1) == 1);
	MSXGR_Uninit();

	printf("%s\n", fails ? "SOME TESTS FAILED" : "ALL DLL TESTS PASSED");
	return fails != 0;
}

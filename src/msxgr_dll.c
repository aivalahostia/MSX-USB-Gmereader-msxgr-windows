/*
 * MSXGr.dll replacement for the ASCII / Sunrise MSX Game Reader, built on libusb (WinUSB on Windows).
 * It exports the same C API as the original library (see "msxgr.h" of Vincent van Dam's grdump), so programs
 * written for it (blueMSX, grdump...) can use the reader without the 2004 WinDriver kernel driver.
 *
 * Protocol (found by reverse engineering, see README): vendor request 0xC0 with cmd/address/length, then a bulk
 * transfer on endpoint 0x82 (read) or 0x02 (write). The firmware never completes the control transfer by itself,
 * so it is submitted asynchronously, the bulk stage is done, and the control transfer is cancelled afterwards.
 *
 * Extras over the original: a small read cache (invalidated by any write) so that emulators that read a few bytes
 * at a time do not pay a USB round trip per byte, and automatic removal of stale bytes left in the reader.
 * Settings (optional) in MSXGr.ini next to the DLL:  cache_line=1024  flush_ms=2  grace_ms=2  debug=0
 *
 * License: GPL-2.0 (same as the rest of the project).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdarg.h>
#include <libusb.h>

#ifdef _WIN32
#include <windows.h>
#define MSXGR_API __declspec(dllexport)
#else
#include <pthread.h>
#include <time.h>
#define MSXGR_API __attribute__((visibility("default")))
#endif

#define GR_VID 0x1125
#define GR_PID_ASCII 0xAC01
#define GR_PID_SUNRISE 0xAC02
#define GR_MAX_SLOTS 16
#define GR_VERSION 0x01000006
#define CACHE_LINES 64
#define CACHE_MAXLINE 4096
#define CHUNK 16384

enum { GR_OK = 0, GR_ERR_USB = -1, GR_ERR_PARAM = -2, GR_ERR_NOINIT = -3 };

typedef struct { libusb_device_handle *h; int present; } Reader;
typedef struct { int valid; int slot; unsigned base; unsigned char data[CACHE_MAXLINE]; } Line;
typedef struct { unsigned char setup[LIBUSB_CONTROL_SETUP_SIZE]; int done; struct libusb_transfer *xfer; } AsyncCtrl;

static libusb_context *g_ctx = NULL;
static Reader g_rd[GR_MAX_SLOTS];
static int g_init = 0;
static int g_debug = 0;
static FILE *g_log = NULL;
static unsigned g_lastScan = 0;
static Line g_cache[CACHE_LINES];
static int cfg_line = 1024, cfg_flush_ms = 2, cfg_grace_ms = 2;
static char g_dir[512] = "";   /* folder of the DLL (Windows); empty = current directory */
static void load_config(void);
static void open_log(void);

/* ---------------------------------------------------------------- locking and time */
#ifdef _WIN32
static CRITICAL_SECTION g_lock;
#define LOCK() EnterCriticalSection(&g_lock)
#define UNLOCK() LeaveCriticalSection(&g_lock)
BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID r)
{
	(void)h; (void)r;
	if (reason == DLL_PROCESS_ATTACH)
	{
		InitializeCriticalSection(&g_lock);
		load_config();
		if (g_debug)
		{
			char exe[MAX_PATH] = "?";
			open_log();
			GetModuleFileNameA(NULL, exe, (DWORD)sizeof exe);
			if (g_log) { fprintf(g_log, "MSXGr.dll loaded by %s\n", exe); fflush(g_log); }
		}
	}
	return TRUE;
}
static unsigned now_ms(void) { return (unsigned)GetTickCount(); }
#else
static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
#define LOCK() pthread_mutex_lock(&g_lock)
#define UNLOCK() pthread_mutex_unlock(&g_lock)
static unsigned now_ms(void)
{
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (unsigned)(ts.tv_sec * 1000u + ts.tv_nsec / 1000000u);
}
#endif

static void logf_(const char *fmt, ...)
{
	va_list ap;
	if (!g_debug || !g_log) return;
	va_start(ap, fmt);
	vfprintf(g_log, fmt, ap);
	va_end(ap);
	fputc('\n', g_log);
	fflush(g_log);
}

/* ---------------------------------------------------------------- settings */
static void open_log(void)
{
	char path[600];
	if (g_log) return;
	snprintf(path, sizeof path, "%smsxgrlog.txt", g_dir);
	g_log = fopen(path, "a");
}

static void load_config(void)
{
	char path[512] = "MSXGr.ini";
	FILE *f;
	char line[256];
#ifdef _WIN32
	HMODULE hm = NULL;
	if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
	                       (LPCSTR)&load_config, &hm))
	{
		DWORD n = GetModuleFileNameA(hm, path, (DWORD)sizeof(path) - 12);
		while (n > 0 && path[n - 1] != '\\' && path[n - 1] != '/') n--;
		memcpy(g_dir, path, n);
		g_dir[n] = 0;
		strcpy(path + n, "MSXGr.ini");
	}
#endif
	f = fopen(path, "r");
	if (!f) return;
	while (fgets(line, sizeof line, f))
	{
		int v;
		if (sscanf(line, "cache_line=%d", &v) == 1) cfg_line = v;
		else if (sscanf(line, "flush_ms=%d", &v) == 1) cfg_flush_ms = v;
		else if (sscanf(line, "grace_ms=%d", &v) == 1) cfg_grace_ms = v;
		else if (sscanf(line, "debug=%d", &v) == 1 && v) { g_debug = v; }
	}
	fclose(f);
	if (cfg_line < 0 || cfg_line > CACHE_MAXLINE) cfg_line = 1024;
	if (cfg_line && (cfg_line & (cfg_line - 1))) cfg_line = 1024;   /* power of two or 0 (= cache off) */
	if (cfg_flush_ms < 1) cfg_flush_ms = 1;
	if (cfg_grace_ms < 0) cfg_grace_ms = 0;
}

/* ---------------------------------------------------------------- USB protocol */
static void LIBUSB_CALL ctrl_cb(struct libusb_transfer *t)
{
	((AsyncCtrl *)t->user_data)->done = 1;
}

static int ctrl_begin(AsyncCtrl *c, libusb_device_handle *h, uint8_t cmd, uint16_t wValue, uint16_t wIndex)
{
	int r;
	c->done = 0;
	c->xfer = libusb_alloc_transfer(0);
	if (!c->xfer) return -1;
	libusb_fill_control_setup(c->setup, 0xC0, cmd, wValue, wIndex, 0);
	libusb_fill_control_transfer(c->xfer, h, c->setup, ctrl_cb, c, 1000);
	r = libusb_submit_transfer(c->xfer);
	if (r != 0)
	{
		libusb_free_transfer(c->xfer);
		c->xfer = NULL;
	}
	return r;
}

static void ctrl_end(AsyncCtrl *c)
{
	struct timeval tv;
	int i;
	if (!c->xfer) return;
	tv.tv_sec = 0;
	tv.tv_usec = cfg_grace_ms * 1000;
	if (cfg_grace_ms > 0 && !c->done) libusb_handle_events_timeout_completed(g_ctx, &tv, &c->done);
	if (!c->done)
	{
		libusb_cancel_transfer(c->xfer);
		tv.tv_usec = 100000;
		for (i = 0; i < 30 && !c->done; i++) libusb_handle_events_timeout_completed(g_ctx, &tv, &c->done);
	}
	if (c->done) libusb_free_transfer(c->xfer);
	c->xfer = NULL;
}

/* Discard bytes the reader still holds in its bulk IN FIFO so that replies stay in sync. */
static void flush_stale(libusb_device_handle *h)
{
	static unsigned char tmp[4096];
	int n, r, round;
	for (round = 0; round < 512; round++)
	{
		n = 0;
		r = libusb_bulk_transfer(h, 0x82, tmp, (int)sizeof tmp, &n, (unsigned)cfg_flush_ms);
		if (n > 0) logf_("discarded %d stale byte(s)", n);
		if (r != 0 || n == 0) break;
	}
}

/* One reader command. dirIn: cmd 1,2,4 read `len` bytes into data; cmd 3,5 write `len` bytes from data. */
static int usb_cmd(libusb_device_handle *h, uint8_t cmd, uint16_t wValue, uint16_t wIndex,
                   unsigned char *data, int len, int dirIn)
{
	AsyncCtrl c;
	int r = 0, n = 0, zero = 0;
	int ok;
	unsigned char *tmp = NULL;
	int got = 0;
	if (dirIn)
	{
		tmp = (unsigned char *)malloc((size_t)((len + 63) & ~63) + 64);
		if (!tmp) return GR_ERR_USB;
		flush_stale(h);
	}
	if (ctrl_begin(&c, h, cmd, wValue, wIndex) != 0)
	{
		free(tmp);
		return GR_ERR_USB;
	}
	if (dirIn)
	{
		while (r == 0 && got < len)
		{
			int want = ((len - got) + 63) & ~63;
			n = 0;
			r = libusb_bulk_transfer(h, 0x82, tmp + got, want, &n, 10000);
			if (r == 0 && n == 0 && ++zero > 3) r = LIBUSB_ERROR_IO;
			got += n;
		}
		ok = (r == 0);
		if (ok) memcpy(data, tmp, (size_t)len);
	}
	else
	{
		int sent = 0;
		while (r == 0 && sent < len)
		{
			n = 0;
			r = libusb_bulk_transfer(h, 0x02, data + sent, len - sent, &n, 10000);
			if (r == 0 && n == 0 && ++zero > 3) r = LIBUSB_ERROR_IO;
			sent += n;
		}
		ok = (r == 0);
	}
	ctrl_end(&c);
	free(tmp);
	if (!ok) logf_("usb command %d failed: %s", cmd, libusb_error_name(r));
	return ok ? GR_OK : GR_ERR_USB;
}

static int read_status(libusb_device_handle *h, unsigned char st[3])
{
	return usb_cmd(h, 1, 0, 3, st, 3, 1);
}

/* ---------------------------------------------------------------- device discovery */
static void close_all(void)
{
	int i;
	for (i = 0; i < GR_MAX_SLOTS; i++)
	{
		if (g_rd[i].present)
		{
			libusb_release_interface(g_rd[i].h, 0);
			libusb_close(g_rd[i].h);
		}
		g_rd[i].present = 0;
		g_rd[i].h = NULL;
	}
}

static void scan_devices(void)
{
	libusb_device **list = NULL;
	ssize_t n, i;
	g_lastScan = now_ms();
	n = libusb_get_device_list(g_ctx, &list);
	for (i = 0; i < n; i++)
	{
		struct libusb_device_descriptor d;
		libusb_device_handle *h = NULL;
		unsigned char st[3];
		int id, known = 0, k;
		if (libusb_get_device_descriptor(list[i], &d) != 0) continue;
		if (d.idVendor != GR_VID || (d.idProduct != GR_PID_ASCII && d.idProduct != GR_PID_SUNRISE)) continue;
		for (k = 0; k < GR_MAX_SLOTS; k++)
		{
			if (g_rd[k].present && libusb_get_device(g_rd[k].h) == list[i]) known = 1;
		}
		if (known) continue;
		if (libusb_open(list[i], &h) != 0) continue;
		libusb_set_configuration(h, 1);
		if (libusb_claim_interface(h, 0) != 0)
		{
			libusb_close(h);
			continue;
		}
		libusb_set_interface_alt_setting(h, 0, 0);
		libusb_clear_halt(h, 0x82);
		libusb_clear_halt(h, 0x02);
		if (read_status(h, st) != GR_OK)
		{
			libusb_release_interface(h, 0);
			libusb_close(h);
			continue;
		}
		id = st[0];
		if (id >= GR_MAX_SLOTS || g_rd[id].present)
		{
			libusb_release_interface(h, 0);
			libusb_close(h);
			continue;
		}
		g_rd[id].h = h;
		g_rd[id].present = 1;
		logf_("reader attached as slot %d (status %02X %02X %02X)", id, st[0], st[1], st[2]);
	}
	if (n >= 0) libusb_free_device_list(list, 1);
}

static int valid_slot(int slot)
{
	return g_init && slot >= 0 && slot < GR_MAX_SLOTS && g_rd[slot].present;
}

static void cache_invalidate(void)
{
	int i;
	for (i = 0; i < CACHE_LINES; i++) g_cache[i].valid = 0;
}

/* ---------------------------------------------------------------- exported API */
MSXGR_API int MSXGR_Init(void)
{
	int r = 0;
	LOCK();
	if (!g_init)
	{
		load_config();
		if (g_debug) open_log();
		r = libusb_init(&g_ctx);
		if (r == 0)
		{
			g_init = 1;
			cache_invalidate();
			scan_devices();
		}
		else
		{
			g_ctx = NULL;
			r = GR_ERR_USB;
		}
	}
	UNLOCK();
	logf_("MSXGR_Init -> %d", r);
	return r;
}

MSXGR_API void MSXGR_Uninit(void)
{
	LOCK();
	if (g_init)
	{
		close_all();
		libusb_exit(g_ctx);
		g_ctx = NULL;
		g_init = 0;
	}
	if (g_log)
	{
		fclose(g_log);
		g_log = NULL;
	}
	UNLOCK();
}

MSXGR_API char *MSXGR_Err2Str(int err)
{
	switch (err)
	{
		case GR_OK: return "No error";
		case GR_ERR_USB: return "USB communication error";
		case GR_ERR_PARAM: return "Invalid slot or parameter";
		case GR_ERR_NOINIT: return "Library not initialised";
		default: return "Unknown error";
	}
}

/* Extra export (not in the original DLL): lets tools tell this replacement from the ASCII original. */
MSXGR_API const char *MSXGR_OpenReplacement(void)
{
	return "msxGameReader libusb replacement for MSXGr.dll";
}

MSXGR_API int MSXGR_GetVersion(void)
{
	return GR_VERSION;
}

MSXGR_API void MSXGR_SetDebugMode(int level)
{
	LOCK();
	g_debug = level;
	if (g_debug) open_log();
	UNLOCK();
}

MSXGR_API int MSXGR_SetEventNotification(int x)
{
	logf_("MSXGR_SetEventNotification(%d)", x);
	return GR_OK;
}

MSXGR_API int MSXGR_IsSlotEnable(int slot)
{
	int r = 0;
	LOCK();
	if (g_init)
	{
		int any = 0, i;
		for (i = 0; i < GR_MAX_SLOTS; i++) any |= g_rd[i].present;
		if (!any && now_ms() - g_lastScan > 1000) scan_devices();   /* reader plugged in after start */
		r = valid_slot(slot);
	}
	UNLOCK();
	logf_("MSXGR_IsSlotEnable(%d) -> %d", slot, r);
	return r;
}

MSXGR_API int MSXGR_GetSlotStatus(int slot, int *buf)
{
	unsigned char st[3];
	int r;
	if (!g_init) return GR_ERR_NOINIT;
	if (!buf) return GR_ERR_PARAM;
	LOCK();
	if (!valid_slot(slot)) { UNLOCK(); return GR_ERR_PARAM; }
	r = read_status(g_rd[slot].h, st);
	UNLOCK();
	logf_("MSXGR_GetSlotStatus(%d) -> %d (%02X %02X %02X)", slot, r, st[0], st[1], st[2]);
	if (r == GR_OK)
	{
		buf[0] = st[0];
		buf[1] = st[1];
		buf[2] = st[2];
	}
	return r;
}

/* reads len bytes of memory/IO in chunks, directly from the reader */
static int hw_read(int slot, uint8_t cmd, unsigned char *buf, unsigned addr, int len)
{
	int done = 0;
	while (done < len)
	{
		int n = len - done > CHUNK ? CHUNK : len - done;
		int r = usb_cmd(g_rd[slot].h, cmd, (uint16_t)(addr + done), (uint16_t)n, buf + done, n, 1);
		if (r != GR_OK) return r;
		done += n;
	}
	return GR_OK;
}

static int hw_write(int slot, uint8_t cmd, unsigned char *buf, unsigned addr, int len)
{
	int done = 0;
	while (done < len)
	{
		int n = len - done > CHUNK ? CHUNK : len - done;
		int r = usb_cmd(g_rd[slot].h, cmd, (uint16_t)(addr + done), (uint16_t)n, buf + done, n, 0);
		if (r != GR_OK) return r;
		done += n;
	}
	return GR_OK;
}

MSXGR_API int MSXGR_ReadMemory(int slot, char *buf, int address, int length)
{
	int r = GR_OK;
	if (!g_init) return GR_ERR_NOINIT;
	if (!buf || address < 0 || length < 0 || address + length > 0x10000) return GR_ERR_PARAM;
	if (length == 0) return GR_OK;
	LOCK();
	if (!valid_slot(slot)) { UNLOCK(); return GR_ERR_PARAM; }
	if (cfg_line == 0 || length >= cfg_line)
	{
		r = hw_read(slot, 2, (unsigned char *)buf, (unsigned)address, length);
	}
	else
	{
		int done = 0;
		while (done < length && r == GR_OK)
		{
			unsigned a = (unsigned)address + (unsigned)done;
			unsigned base = a & ~((unsigned)cfg_line - 1);
			Line *ln = &g_cache[(base / (unsigned)cfg_line) % CACHE_LINES];
			unsigned off = a - base;
			int n = (int)((unsigned)cfg_line - off);
			if (n > length - done) n = length - done;
			if (!(ln->valid && ln->slot == slot && ln->base == base))
			{
				int lineLen = 0x10000 - (int)base < cfg_line ? 0x10000 - (int)base : cfg_line;
				r = hw_read(slot, 2, ln->data, base, lineLen);
				if (r == GR_OK)
				{
					ln->valid = 1;
					ln->slot = slot;
					ln->base = base;
				}
				else
				{
					ln->valid = 0;
				}
			}
			if (r == GR_OK)
			{
				memcpy(buf + done, ln->data + off, (size_t)n);
				done += n;
			}
		}
	}
	UNLOCK();
	logf_("MSXGR_ReadMemory(%d, addr=%04X, len=%d) -> %d", slot, address, length, r);
	return r;
}

MSXGR_API int MSXGR_WriteMemory(int slot, char *buf, int address, int length)
{
	int r;
	if (!g_init) return GR_ERR_NOINIT;
	if (!buf || address < 0 || length < 0 || address + length > 0x10000) return GR_ERR_PARAM;
	if (length == 0) return GR_OK;
	LOCK();
	if (!valid_slot(slot)) { UNLOCK(); return GR_ERR_PARAM; }
	cache_invalidate();                      /* a write may switch banks or change RAM */
	r = hw_write(slot, 3, (unsigned char *)buf, (unsigned)address, length);
	UNLOCK();
	logf_("MSXGR_WriteMemory(%d, addr=%04X, len=%d, first=%02X) -> %d", slot, address, length, (unsigned char)buf[0], r);
	return r;
}

MSXGR_API int MSXGR_ReadIO(int slot, char *buf, int address, int length)
{
	int r;
	if (!g_init) return GR_ERR_NOINIT;
	if (!buf || address < 0 || length < 0 || address + length > 0x10000) return GR_ERR_PARAM;
	if (length == 0) return GR_OK;
	LOCK();
	if (!valid_slot(slot)) { UNLOCK(); return GR_ERR_PARAM; }
	r = hw_read(slot, 4, (unsigned char *)buf, (unsigned)address, length);
	UNLOCK();
	logf_("MSXGR_ReadIO(%d, port=%02X, len=%d) -> %d", slot, address, length, r);
	return r;
}

MSXGR_API int MSXGR_WriteIO(int slot, char *buf, int address, int length)
{
	int r;
	if (!g_init) return GR_ERR_NOINIT;
	if (!buf || address < 0 || length < 0 || address + length > 0x10000) return GR_ERR_PARAM;
	if (length == 0) return GR_OK;
	LOCK();
	if (!valid_slot(slot)) { UNLOCK(); return GR_ERR_PARAM; }
	cache_invalidate();
	r = hw_write(slot, 5, (unsigned char *)buf, (unsigned)address, length);
	UNLOCK();
	logf_("MSXGR_WriteIO(%d, port=%02X, len=%d, first=%02X) -> %d", slot, address, length, (unsigned char)buf[0], r);
	return r;
}

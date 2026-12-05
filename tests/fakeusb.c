/* Fake libusb that behaves like the MSX Game Reader at USB level (for testing msxgr_dll.c without hardware). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <libusb.h>

int g_present = 1;            /* is the fake reader plugged in? */
int g_stale_every = 0;        /* every Nth bulk IN data transfer leaves one stray byte in the FIFO */
int g_submits = 0;            /* control transfers submitted (= reader commands) */
int g_ctrl_completed_by_device = 0;
unsigned char g_rom[256 * 1024];
int g_bank[4];
unsigned char g_io[256];

static unsigned char fifo[200000]; static int fh = 0, ft = 0;
static struct libusb_transfer *pending = NULL; static int cancelled = 0;
static libusb_transfer_cb_fn saved_cb; static unsigned char *saved_setup;
static int wr_addr = -1, wr_len = 0, wr_io = 0;
static int bulk_count = 0;
static int dummy_ctx, dummy_dev;

static void push(const unsigned char *d, int n) { memcpy(fifo + ft, d, (size_t)n); ft += n; }
static unsigned char cart_read(unsigned a)
{
	if (a < 0x4000 || a > 0xBFFF) return 0xFF;
	return g_rom[((size_t)g_bank[(a - 0x4000) >> 13] % (sizeof g_rom / 8192)) * 8192 + (a & 0x1FFF)];
}
static void cart_write(unsigned a, unsigned char v)
{
	unsigned m = a & 0xF800;
	if (m == 0x6000) g_bank[0] = v; else if (m == 0x6800) g_bank[1] = v;
	else if (m == 0x7000) g_bank[2] = v; else if (m == 0x7800) g_bank[3] = v;
}

int libusb_init(libusb_context **c) { *c = (libusb_context *)&dummy_ctx; return 0; }
void libusb_exit(libusb_context *c) { (void)c; }
void libusb_set_debug(libusb_context *c, int l) { (void)c; (void)l; }
int libusb_get_device_list(libusb_context *c, libusb_device ***l)
{
	(void)c;
	*l = (libusb_device **)calloc(2, sizeof(void *));
	if (g_present) (*l)[0] = (libusb_device *)&dummy_dev;
	return g_present ? 1 : 0;
}
void libusb_free_device_list(libusb_device **l, int u) { (void)u; free(l); }
int libusb_get_device_descriptor(libusb_device *d, struct libusb_device_descriptor *x) { (void)d; x->idVendor = 0x1125; x->idProduct = 0xAC02; return 0; }
libusb_device *libusb_get_device(libusb_device_handle *h) { (void)h; return (libusb_device *)&dummy_dev; }
int libusb_open(libusb_device *d, libusb_device_handle **h) { (void)d; *h = (libusb_device_handle *)&dummy_dev; return 0; }
void libusb_close(libusb_device_handle *h) { (void)h; }
int libusb_set_configuration(libusb_device_handle *h, int c) { (void)h; (void)c; return 0; }
int libusb_claim_interface(libusb_device_handle *h, int i) { (void)h; (void)i; return 0; }
int libusb_release_interface(libusb_device_handle *h, int i) { (void)h; (void)i; return 0; }
int libusb_set_interface_alt_setting(libusb_device_handle *h, int i, int a) { (void)h; (void)i; (void)a; return 0; }
int libusb_clear_halt(libusb_device_handle *h, unsigned char e) { (void)h; (void)e; return 0; }
const char *libusb_error_name(int e) { return e == -7 ? "TIMEOUT" : e == -8 ? "OVERFLOW" : "ERR"; }

struct libusb_transfer *libusb_alloc_transfer(int n) { (void)n; return (struct libusb_transfer *)calloc(1, sizeof(struct libusb_transfer)); }
void libusb_free_transfer(struct libusb_transfer *t) { free(t); }
void libusb_fill_control_setup(unsigned char *b, uint8_t rt, uint8_t r, uint16_t v, uint16_t i, uint16_t l)
{ b[0]=rt; b[1]=r; b[2]=v&255; b[3]=v>>8; b[4]=i&255; b[5]=i>>8; b[6]=l&255; b[7]=l>>8; }
void libusb_fill_control_transfer(struct libusb_transfer *t, libusb_device_handle *h, unsigned char *b, libusb_transfer_cb_fn cb, void *ud, unsigned int to)
{ (void)h; (void)to; t->user_data = ud; saved_cb = cb; saved_setup = b; }

int libusb_submit_transfer(struct libusb_transfer *t)
{
	int cmd = saved_setup[1], addr = saved_setup[2] | (saved_setup[3] << 8), len = saved_setup[4] | (saved_setup[5] << 8);
	g_submits++;
	if (cmd == 1) { unsigned char s[3] = {1, 0xFF, 0}; push(s, 3); }
	else if (cmd == 2) { for (int i = 0; i < len; i++) { unsigned char b = cart_read((unsigned)addr + i); push(&b, 1); } }
	else if (cmd == 4) { for (int i = 0; i < len; i++) push(&g_io[(addr + i) & 255], 1); }
	else if (cmd == 3) { wr_addr = addr; wr_len = len; wr_io = 0; }
	else if (cmd == 5) { wr_addr = addr; wr_len = len; wr_io = 1; }
	pending = t; cancelled = 0;
	return 0;
}
int libusb_cancel_transfer(struct libusb_transfer *t) { (void)t; cancelled = 1; return 0; }
int libusb_handle_events_timeout_completed(libusb_context *c, struct timeval *tv, int *completed)
{
	(void)c; (void)tv; (void)completed;
	if (pending && cancelled) { struct libusb_transfer *t = pending; pending = NULL; t->status = 3; saved_cb(t); }
	return 0;
}

int libusb_bulk_transfer(libusb_device_handle *h, unsigned char e, unsigned char *d, int l, int *t, unsigned int to)
{
	(void)h; (void)to;
	*t = 0;
	if (e == 0x02)
	{
		for (int i = 0; i < l && wr_addr >= 0; i++)
		{
			if (wr_io) g_io[(wr_addr + i) & 255] = d[i]; else cart_write((unsigned)wr_addr + i, d[i]);
		}
		wr_addr = -1; *t = l; return 0;
	}
	int rem = l;
	while (rem > 0)
	{
		int avail = ft - fh; if (avail <= 0) return *t > 0 ? 0 : LIBUSB_ERROR_TIMEOUT;
		int pk = avail < 64 ? avail : 64;
		if (pk > rem) return -8;
		memcpy(d + *t, fifo + fh, (size_t)pk); fh += pk; *t += pk; rem -= pk;
		if (pk < 64) break;
	}
	if (fh == ft) { fh = ft = 0; }
	if (*t > 3 || (*t > 0 && l > 64)) { bulk_count++; if (g_stale_every && bulk_count % g_stale_every == 0) { unsigned char s = 0xEE; push(&s, 1); } }
	return 0;
}

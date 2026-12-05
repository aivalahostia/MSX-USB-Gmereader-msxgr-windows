/* Minimal libusb-1.0 declarations used ONLY for tests (tests/fakeusb.c) and syntax checks without hardware.
   Not a replacement for the real libusb header. */
#ifndef FAKE_LIBUSB_H
#define FAKE_LIBUSB_H
#include <stdint.h>
typedef struct libusb_context libusb_context;
typedef struct libusb_device libusb_device;
typedef struct libusb_device_handle libusb_device_handle;
struct libusb_device_descriptor { uint16_t idVendor, idProduct; };
int libusb_init(libusb_context **c);
void libusb_exit(libusb_context *c);
void libusb_set_debug(libusb_context *c,int l);
int libusb_get_device_list(libusb_context *c,libusb_device ***l);
int libusb_get_device_descriptor(libusb_device *d,struct libusb_device_descriptor *x);
int libusb_open(libusb_device *d,libusb_device_handle **h);
void libusb_close(libusb_device_handle *h);
const char *libusb_error_name(int e);
int libusb_set_configuration(libusb_device_handle *h,int c);
int libusb_claim_interface(libusb_device_handle *h,int i);
int libusb_set_interface_alt_setting(libusb_device_handle *h,int i,int a);
int libusb_control_transfer(libusb_device_handle *h,uint8_t rt,uint8_t r,uint16_t v,uint16_t i,unsigned char *d,uint16_t l,unsigned int t);
int libusb_bulk_transfer(libusb_device_handle *h,unsigned char e,unsigned char *d,int l,int *t,unsigned int to);
int libusb_clear_halt(libusb_device_handle *h,unsigned char e);
int libusb_reset_device(libusb_device_handle *h);
#include <sys/time.h>
#define LIBUSB_CALL
#define LIBUSB_CONTROL_SETUP_SIZE 8
#define LIBUSB_ERROR_IO (-1)
#define LIBUSB_ERROR_TIMEOUT (-7)
struct libusb_transfer;
typedef void (*libusb_transfer_cb_fn)(struct libusb_transfer *);
struct libusb_transfer { int status; void *user_data; };
struct libusb_transfer *libusb_alloc_transfer(int n);
void libusb_free_transfer(struct libusb_transfer *t);
int libusb_submit_transfer(struct libusb_transfer *t);
int libusb_cancel_transfer(struct libusb_transfer *t);
void libusb_fill_control_setup(unsigned char *b,uint8_t rt,uint8_t r,uint16_t v,uint16_t i,uint16_t l);
void libusb_fill_control_transfer(struct libusb_transfer *t,libusb_device_handle *h,unsigned char *b,libusb_transfer_cb_fn cb,void *ud,unsigned int to);
int libusb_handle_events_timeout_completed(libusb_context *c,struct timeval *tv,int *completed);
void libusb_free_device_list(libusb_device **list,int unref);
libusb_device *libusb_get_device(libusb_device_handle *h);
int libusb_release_interface(libusb_device_handle *h,int i);
#endif

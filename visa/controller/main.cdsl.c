#include "lv_cdsl_api.h"
#include "bench.generated.h"
/* Local Windows DLL transport, using the installed IVI VISA ABI. */
#include <windows.h>
#include <stdint.h>
typedef int32_t (WINAPI *OpenRM)(uint32_t *);
typedef int32_t (WINAPI *OpenDevice)(uint32_t, const char *, uint32_t, uint32_t, uint32_t *);
typedef int32_t (WINAPI *SetAttribute)(uint32_t, uint32_t, uintptr_t);
typedef int32_t (WINAPI *Transfer)(uint32_t, uint8_t *, uint32_t, uint32_t *);
typedef int32_t (WINAPI *CloseSession)(uint32_t);
static HMODULE driver;
static uint32_t manager;
static SetAttribute set_attr;
static Transfer send_bytes, receive_bytes;
static CloseSession close_session;

static void release_driver(void) {
    if (manager && close_session) close_session(manager);
    manager = 0;
    if (driver) FreeLibrary(driver);
    driver = NULL;
}

static uint32_t lv_visa_open(const char *name, int32_t *err) {
    uint32_t session = 0;
    if (driver) { *err = -1; return 0; }
#ifdef _WIN64
    driver = LoadLibraryExW(L"visa64.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
#else
    driver = LoadLibraryExW(L"visa32.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
#endif
    if (!driver) { *err = -(int32_t)GetLastError(); return 0; }
    OpenRM open_rm = (OpenRM)GetProcAddress(driver, "viOpenDefaultRM");
    OpenDevice open_device = (OpenDevice)GetProcAddress(driver, "viOpen");
    set_attr = (SetAttribute)GetProcAddress(driver, "viSetAttribute");
    send_bytes = (Transfer)GetProcAddress(driver, "viWrite");
    receive_bytes = (Transfer)GetProcAddress(driver, "viRead");
    close_session = (CloseSession)GetProcAddress(driver, "viClose");
    if (!open_rm || !open_device || !set_attr || !send_bytes || !receive_bytes || !close_session) {
        *err = -ERROR_PROC_NOT_FOUND;
        release_driver();
        return 0;
    }
    *err = open_rm(&manager);
    if (*err >= 0) *err = open_device(manager, name, 0, 1000, &session);
    if (*err < 0) { release_driver(); return 0; }
    return session;
}

static void lv_visa_close(uint32_t h, int32_t *err) {
    if (driver && h) *err = close_session(h);
    release_driver();
}

static void lv_visa_configure_serial(uint32_t h, int baud, int bits, int parity, int stop, int32_t *err) {
    if (*err >= 0) *err = set_attr(h, 0x3FFF0021, baud);
    if (*err >= 0) *err = set_attr(h, 0x3FFF0022, bits);
    if (*err >= 0) *err = set_attr(h, 0x3FFF0023, parity);
    if (*err >= 0) *err = set_attr(h, 0x3FFF0024, stop);
}

static void lv_visa_set_timeout(uint32_t h, int ms, int32_t *err) {
    if (*err >= 0) *err = set_attr(h, 0x3FFF001A, ms);
}

static void lv_visa_set_termination(uint32_t h, int enabled, int term, int32_t *err) {
    if (*err >= 0) *err = set_attr(h, 0x3FFF0018, term);
    if (*err >= 0) *err = set_attr(h, 0x3FFF0038, enabled);
    if (*err >= 0) *err = set_attr(h, 0x3FFF00B3, enabled ? 2 : 0);
}

static uint32_t lv_visa_write(uint32_t h, uint8_t *data, uint32_t n, int32_t *err) {
    uint32_t sent = 0;
    if (*err >= 0) *err = send_bytes(h, data, n, &sent);
    if (*err >= 0 && sent != n) *err = -1;
    return sent;
}

static uint32_t lv_visa_read(uint32_t h, uint8_t *data, uint32_t n, int32_t *err) {
    uint32_t received = 0;
    if (*err >= 0) *err = receive_bytes(h, data, n, &received);
    if (*err >= 0 && received != n) *err = -1;
    return received;
}
#define lv_tick_ms GetTickCount
#define lv_wait_ms Sleep

static uint32_t handle;
static int ready;
static uint8_t rx[4];
static double replies;

static void connect_demo(void) {
    bench_ui.received.value=0;
    if (ready) return;
    int32_t err=0;
    handle=lv_visa_open(bench_ui.port.text,&err);
    if (err >= 0) {
        lv_visa_configure_serial(handle,9600u,8u,0u,10u,&err);
        if (err >= 0) lv_visa_set_timeout(handle,300u,&err);
        if (err >= 0) lv_visa_set_termination(handle,1,10u,&err);
        if (err >= 0) {
            ready=1;
            bench_ui.active.value=1;
        } else {
            int32_t cleanup=0;
            lv_visa_close(handle,&cleanup);
            handle = 0;
        }
    }
    bench_ui.status.value=(double)err;
}
static void disconnect_demo(void) {
    int32_t err=0;
    if (ready) lv_visa_close(handle,&err);
    handle = 0;
    ready=0;
    bench_ui.active.value=0;
    if (err < 0) bench_ui.status.value=(double)err;
}
static void query(void) {
    bench_ui.received.value=0;
    if (!ready) return;
    int32_t err=0;
    uint8_t tx[3]={63,48,10};
    double ch=bench_ui.channel.value;
    if (!(ch>=0 && ch<=3) || ch!=(int)ch) { bench_ui.status.value=-104; return; }
    tx[1]+=(uint8_t)ch;
    uint32_t sent=lv_visa_write(handle,tx,3u,&err);
    uint32_t n=0;
    if (err >= 0) {
        if (sent != 3) { bench_ui.status.value=-103; return; }
        else n=lv_visa_read(handle,rx,4u,&err);
    }
    double status=(double)err; bench_ui.received.value=(double)n;
    if (err >= 0) {
        if (n != 4) status=-101;
        else if (rx[0]!=79 || rx[1]!=75 || rx[2]!=tx[1] || rx[3]!=10) status=-102;
        else {
            status=0;
            replies+=1.0;
            bench_ui.replies.value=replies;
            bench_ui.last.value=(double)(rx[2]-48);
        }
    }
    bench_ui.status.value=status;
}
void app_init(LV_Context *ctx) { ready=0; replies=0; }
void app_shutdown(LV_Context *ctx) { disconnect_demo(); }
static void on_start(LV_Context *ctx,const LV_BoolEvent *e) { if (!e->value) return; bench_ui.start.value=0; connect_demo(); }
static void on_stop(LV_Context *ctx,const LV_BoolEvent *e) { if (!e->value) return; bench_ui.stop.value=0; disconnect_demo(); }
static void on_sample(LV_Context *ctx,const LV_BoolEvent *e) { if (!e->value) return; bench_ui.sample.value=0; if (ready) query(); else { bench_ui.received.value=0; bench_ui.status.value=-105; } }
void dsl_main(void) {
    register_signal_handler(bench_ui.start.value_changed,on_start);
    register_signal_handler(bench_ui.stop.value_changed,on_stop);
    register_signal_handler(bench_ui.sample.value_changed,on_sample);
}

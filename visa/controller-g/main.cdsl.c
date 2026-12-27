#include "lv_cdsl_api.h"
#include "bench.generated.h"
#include "lv_native_vi_api.h"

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
    tx[1]=(uint8_t)(48u+(uint32_t)ch);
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

#include "lv_cdsl_api.h"
#include "bench.generated.h"
#include "lv_native_vi_api.h"

static void encode(LV_Context *ctx, const LV_BoolEvent *event) {
    double p = bench_ui.power.value;
    double t = bench_ui.seconds.value;
    double count = bench_ui.count.value;
    if (p < 0 || p > 100 || t < 0 || t > 999.9 || count < 1 || count > 28 ||
        p != (int)p || count != (int)count) {
        bench_ui.length.value = 0;
        bench_ui.hexout.text = "";
        return;
    }
    int ticks = (int)(t * 10.0 + 0.5);
    uint8_t packet[95];
    packet[0]=66; packet[1]=88; packet[2]=0; packet[3]=89;
    packet[4]=1; packet[5]=0; packet[6]=(uint8_t)count; packet[7]=1;
    for (int j=0; j<28; ++j) {
        packet[8+3*j] = j<count ? (uint8_t)p : 0;
        packet[9+3*j] = j<count ? (uint8_t)(ticks >> 8) : 0;
        packet[10+3*j] = j<count ? (uint8_t)(ticks & 255) : 1;
    }
    packet[92]=0; packet[93]=13; packet[94]=10;
    const char *out="";
    for (uint32_t i=0; i<95; ++i) {
        out=lv_text_join(out,lv_text_slice("0123456789ABCDEF",packet[i] >> 4,1));
        out=lv_text_join(out,lv_text_slice("0123456789ABCDEF",packet[i] & 15,1));
    }
    bench_ui.hexout.text=out;
    bench_ui.length.value=95;
}
void app_init(LV_Context *ctx) {}
void dsl_main(void) { register_signal_handler(bench_ui.encode.value_changed, encode); }

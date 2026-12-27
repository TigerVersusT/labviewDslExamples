#include "lv_cdsl_api.h"
#include "bench.generated.h"
#include "lv_native_vi_api.h"

void loop_demo(void) {
    for (int i=0; i<2; ++i) {
        int32_t err=0;
        uint32_t h=lv_visa_open(bench_ui.port.text,&err);
        if (err>=0) lv_visa_close(h,&err);
        bench_ui.status.value=(double)err;
        lv_wait_ms(500u);
    }
}
void app_init(LV_Context *ctx) { lv_spawn_loop(loop_demo); }
void dsl_main(void) {}

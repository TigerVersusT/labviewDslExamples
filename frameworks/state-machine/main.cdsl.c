#include "lv_cdsl_api.h"
#include "lv_native_vi_api.h"
#include "cycle.generated.h"
#include "lv_panel_bindings.h"
LV_EXIT_ON(finish,stopping)
LV_EXIT_ON_DONE(cleaned)
enum Phase { INIT=1, TEST=2, FAULT=3, CLEANUP=4, DONE=5 };
void run_cycle(void) {
    int32_t phase=INIT, trace=0, result=0;
    double sample=cycle_ui.sample.value;
    while (phase!=DONE) {
        trace=trace*10+phase;
        switch(phase) {
        case INIT: phase=TEST; break;
        case TEST:
            result=1;
            phase=(sample<0.0 || sample>20.0) ? FAULT : CLEANUP;
            break;
        case FAULT: result=-1; phase=CLEANUP; break;
        default: cycle_ui.cleaned.value=true; phase=DONE; break;
        }
    }
    cycle_ui.result.value=result;
    cycle_ui.trace.value=trace;
}
void app_init(LV_Context *ctx) { lv_spawn_loop(run_cycle); }
void app_shutdown(LV_Context *ctx) {}
void dsl_main(void) {}



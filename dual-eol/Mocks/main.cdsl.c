#include "lv_cdsl_api.h"
#include "probe.generated.h"
#include "assembly.generated.h"
void run(LV_Context *ctx,const LV_BoolEvent *e){
 probe_ui.value.text=Echo(probe_ui.src.text);
 probe_ui.done.value=probe_ui.done.value+1;
}
void app_init(LV_Context *ctx){}
void dsl_main(void){register_signal_handler(probe_ui.go.value_changed,run);}

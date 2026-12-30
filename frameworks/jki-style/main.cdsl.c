#include "lv_cdsl_api.h"
#include "lv_native_vi_api.h"
#include "cycle.generated.h"
#include "lv_panel_bindings.h"
#define UI cycle_ui
LV_EXIT_ON(finish,stopping)
LV_EXIT_ON_DONE(done)

void run_states(void){
    const char *pending="Init|Exit|";
    const char *trace="";
    int32_t result=0,count=0,fault=0;
    for(int32_t k=0;k<8;k++){
        int32_t size=lv_text_length(pending);
        int32_t j=0;
        while(j<size && lv_text_byte(pending,j)!=124) j++;
        if(j==size){fault=-1;break;}
        const char *state=lv_text_slice(pending,0,j);
        pending=lv_text_slice(pending,j+1,size-j-1);
        trace=lv_text_join(trace,lv_text_join(state,"|"));
        count++;
        if(lv_text_equal(state,"Init")) pending=lv_text_join("Test:12|",pending);
        else if(lv_text_equal(lv_text_slice(state,0,5),"Test:")){
            result=(int32_t)lv_text_parse(state,5);
            pending=lv_text_join("Double|",pending);
        }
        else if(lv_text_equal(state,"Double")) result*=2;
        else if(lv_text_equal(state,"Exit")) break;
        else {fault=-2;break;}
    }
    UI.sequence.text=trace;
    UI.result.value=result;
    UI.steps.value=count;
    UI.fault.value=fault;
    UI.done.value=true;
}
void app_init(LV_Context *ctx) { lv_spawn_loop(run_states); }
void app_shutdown(LV_Context *ctx) {}
void dsl_main(void) {  }


#include "lv_cdsl_api.h"
#include "lv_native_vi_api.h"
#include "cycle.generated.h"
#include "lv_panel_bindings.h"
#define UI cycle_ui
LV_EXIT_ON(finish,stopping)
LV_EXIT_ON_DONE(done)

static void tick(LV_Context *ctx,const LV_TimerEvent *e){
    int32_t err=0,release=0;
    uint32_t q=lv_queue_obtain("LabX.Events",sizeof(int32_t),8,&err);
    if(!err){
        for(int32_t i=0;i<3;i++){
            int32_t cmd=(i==0)?7:((i==1)?-2:0);
            int ok=lv_queue_enqueue(q,&cmd,200,&err);
            if(err || !ok) break;
        }
        lv_queue_release(q,&release);
    }
    UI.dispatchError.value=err?err:release;
}
void handler(void){
    int32_t err=0,release=0,cmd=0,processed=0,fault=0,result=0;
    uint32_t q=lv_queue_obtain("LabX.Events",sizeof(int32_t),8,&err);
    if(!err){
        for(int32_t k=0;k<4;k++){
            int ok=lv_queue_dequeue(q,&cmd,3000,&err);
            if(err || !ok){fault=-99;break;}
            if(cmd==0) break;
            processed++;
            if(cmd<0) fault=cmd;
            else result=cmd*3;
        }
        lv_queue_release(q,&release);
    }
    UI.processed.value=processed;
    UI.result.value=result;
    UI.errorCode.value=err?err:(release?release:fault);
    UI.done.value=true;
}
void app_init(LV_Context *ctx) { lv_spawn_loop(handler); lv_timer_arm(ctx,1u,500u); }
void app_shutdown(LV_Context *ctx) {}
void dsl_main(void) { register_timer_handler(1,tick); }


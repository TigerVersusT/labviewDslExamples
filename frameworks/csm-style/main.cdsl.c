#include "lv_cdsl_api.h"
#include "lv_native_vi_api.h"
#include "cycle.generated.h"
#include "lv_panel_bindings.h"
#define UI cycle_ui
LV_EXIT_ON(finish,stopping)
LV_EXIT_ON_DONE(done)
LV_RESET_FLAG(ready)
/* Positive commands add to the accumulator. -1 subscribes, -2 cancels,
   -3 reads synchronously, 0 stops. Each module owns its queue references. */
void accumulator(void){
    int32_t e=0,c=0,state=0,subscribed=0,code=0,release=0;
    uint32_t inbox=lv_queue_obtain("LabX.CSM.In",sizeof(int32_t),12,&e);
    uint32_t answers=lv_queue_obtain("LabX.CSM.Ack",sizeof(int32_t),4,&e);
    uint32_t updates=lv_queue_obtain("LabX.CSM.Out",sizeof(int32_t),4,&e);
    UI.ready.value=true;
    for(int32_t i=0;i<10 && !e;i++){
        int got=lv_queue_dequeue(inbox,&c,3000,&e);
        if(e || !got || !c) break;
        if(c==-1) subscribed=1;
        else if(c==-2) subscribed=0;
        else if(c==-3){
            int sent=lv_queue_enqueue(answers,&state,500,&e);
            if(!sent) code=-10;
        } else if(c>0){
            state+=c;
            if(subscribed){
                int sent=lv_queue_enqueue(updates,&state,500,&e);
                if(!sent) code=-11;
            }
        }
    }
    UI.serverValue.value=state;
    lv_queue_release(updates,&release);
    lv_queue_release(answers,&release);
    lv_queue_release(inbox,&release);
    UI.serverError.value=e?e:(code?code:release);
}
void dashboard(void){
    int32_t e=0,release=0,notice=0,reply=0,late=0,code=0;
    uint32_t inbox=lv_queue_obtain("LabX.CSM.In",sizeof(int32_t),12,&e);
    uint32_t answers=lv_queue_obtain("LabX.CSM.Ack",sizeof(int32_t),4,&e);
    uint32_t updates=lv_queue_obtain("LabX.CSM.Out",sizeof(int32_t),4,&e);
    for(int32_t i=0;i<100 && !UI.ready.value;i++) lv_wait_ms(10u);
    for(int32_t j=0;j<5;j++){
        int32_t cmd=(j==0)?-1:((j==1)?12:((j==2)?-2:((j==3)?7:-3)));
        int sent=lv_queue_enqueue(inbox,&cmd,500,&e);
        if(e || !sent){code=-20;break;}
    }
    int ok=lv_queue_dequeue(answers,&reply,2000,&e);
    int first=lv_queue_dequeue(updates,&notice,500,&e);
    int extra=lv_queue_dequeue(updates,&late,100,&e);
    if(!ok || !first || extra) code=-21;
    UI.answer.value=reply;
    UI.update.value=notice;
    UI.afterUnsubscribe.value=extra;
    int32_t stop=0;
    int stopped=lv_queue_enqueue(inbox,&stop,500,&e);
    if(!stopped) code=-22;
    lv_queue_release(updates,&release);
    lv_queue_release(answers,&release);
    lv_queue_release(inbox,&release);
    UI.clientError.value=e?e:(code?code:release);
    UI.done.value=true;
}
void app_init(LV_Context *ctx) { lv_spawn_loop(accumulator); lv_spawn_loop(dashboard); }
void app_shutdown(LV_Context *ctx) {}
void dsl_main(void) {  }


#include "lv_cdsl_api.h"
#include "lv_native_vi_api.h"
#include "cycle.generated.h"
#include "lv_panel_bindings.h"
#define UI cycle_ui
LV_EXIT_ON(finish,stopping)
LV_EXIT_ON_DONE(done)
LV_RESET_FLAG(ready)
void produce(void){
    int32_t err=0, release=0, count=0;
    uint32_t q=lv_queue_obtain("LabX.Drain",sizeof(int32_t),12,&err);
    if(!err){
        for(int32_t k=1;k<=9;k++){
            int32_t msg=(k==9)?-1:k;
            int ok=lv_queue_enqueue(q,&msg,1000,&err);
            if(!ok || err) break;
            count++;
        }
        UI.sent.value=count;
        UI.ready.value=true;
        for(int32_t i=0;i<500 && !UI.done.value;i++) lv_wait_ms(10u);
        lv_queue_release(q,&release);
    }
    UI.producerError.value=err?err:release;
}
void consume(void){
    int32_t err=0,release=0,total=0,count=0,msg=0;
    uint32_t q=lv_queue_obtain("LabX.Drain",sizeof(int32_t),12,&err);
    if(!err){
        for(int32_t i=0;i<100 && !UI.ready.value;i++) lv_wait_ms(10u);
        UI.backlog.value=UI.sent.value;
        for(int32_t i=0;i<10;i++){
            int ok=lv_queue_dequeue(q,&msg,500,&err);
            if(!ok || err || msg==-1) break;
            total+=msg;
            count++;
            lv_wait_ms(25u);
        }
        lv_queue_release(q,&release);
    }
    UI.consumed.value=count;
    UI.sum.value=total;
    UI.consumerError.value=err?err:release;
    UI.done.value=true;
}
void app_init(LV_Context *ctx) { lv_spawn_loop(produce); lv_spawn_loop(consume); }
void app_shutdown(LV_Context *ctx) {}
void dsl_main(void) {  }


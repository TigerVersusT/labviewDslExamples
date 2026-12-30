#include "lv_cdsl_api.h"
#include "lv_native_vi_api.h"
#include "cycle.generated.h"
#include "lv_panel_bindings.h"
#define UI cycle_ui
LV_EXIT_ON(finish,stopping)
LV_EXIT_ON_DONE(done)
LV_RESET_FLAG(ready)
/* The UI event loop owns the subscriber and reply channels.
   The message loop serializes positive writes, -1 reads and 0 shutdown. */
static void tick(LV_Context *ctx,const LV_TimerEvent *event){
    int32_t e=0,release=0,write=37,read=-1,stop=0,notice=0,value=0,none=0;
    uint32_t cmd=lv_queue_obtain("LabX.Module.In",sizeof(int32_t),8,&e);
    uint32_t ack=lv_queue_obtain("LabX.Module.Reply",sizeof(int32_t),4,&e);
    uint32_t pub=lv_queue_obtain("LabX.Module.Subscriber1",sizeof(int32_t),4,&e);
    int sent=lv_queue_enqueue(cmd,&write,200,&e);
    int first=lv_queue_dequeue(pub,&notice,2000,&e);
    int requested=lv_queue_enqueue(cmd,&read,200,&e);
    int received=lv_queue_dequeue(ack,&value,2000,&e);
    int unexpected=lv_queue_dequeue(ack,&none,100,&e);
    int ended=lv_queue_enqueue(cmd,&stop,200,&e);
    lv_queue_release(pub,&release);
    lv_queue_release(ack,&release);
    lv_queue_release(cmd,&release);
    UI.firstBroadcast.value=notice;
    UI.reply.value=value;
    UI.expired.value=!unexpected;
    UI.errorCode.value=e?e:(release?release:((sent && first && requested && received && ended)?0:-31));
}
void module(void){
    int32_t e=0,release=0,value=0,msg=0,code=0;
    uint32_t cmd=lv_queue_obtain("LabX.Module.In",sizeof(int32_t),8,&e);
    uint32_t ack=lv_queue_obtain("LabX.Module.Reply",sizeof(int32_t),4,&e);
    uint32_t pub=lv_queue_obtain("LabX.Module.Subscriber1",sizeof(int32_t),4,&e);
    UI.ready.value=true;
    for(int32_t i=0;i<6;i++){
        int ok=lv_queue_dequeue(cmd,&msg,4000,&e);
        if(!ok || e){code=-32;break;}
        if(msg==0) break;
        if(msg>0){
            value=msg;
            int sent=lv_queue_enqueue(pub,&value,300,&e);
            if(!sent) code=-33;
        }else if(msg==-1){
            int sent=lv_queue_enqueue(ack,&value,300,&e);
            if(!sent) code=-34;
        }
    }
    lv_queue_release(pub,&release);
    lv_queue_release(ack,&release);
    lv_queue_release(cmd,&release);
    UI.stored.value=value;
    UI.handlerError.value=e?e:(code?code:release);
    UI.done.value=true;
}
void app_init(LV_Context *ctx) { lv_spawn_loop(module); lv_timer_arm(ctx,1u,500u); }
void app_shutdown(LV_Context *ctx) {}
void dsl_main(void) { register_timer_handler(1,tick); }


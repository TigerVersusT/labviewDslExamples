#include "lv_cdsl_api.h"
#include "assembly.generated.h"
#include "probe.generated.h"
#define RUNNER lv_text_join(folder,"\\vi\\RunnerC\\RunnerRunnerC.vi")

LV_SUBVI int HealthPairC(const char *s){
 int i=0,slashes=0,gap=0,fault=0;
 while(i<lv_text_length(s)){
    int c=lv_text_byte(s,i);i++;
    if(c==47){
       if(slashes==0 && lv_text_parse(s,i)>0){fault=1;}
       slashes++;
    }
    if(c==124){slashes=0;}
    if(c==45){gap=1;}
    if(c==33 || c==35){fault=3;}
 }
 if(slashes<5){fault=3;}
 if(!fault && gap){fault=2;}
 return fault;
}

void run(LV_Context *ctx,const LV_BoolEvent *e){
 int32_t io=0;
 int err=0;
 
 const char *folder=probe_ui.folder.text;
 const char *path=lv_text_join(lv_text_join(folder,"\\samples\\"),probe_ui.src.text);
 const char *prefix=lv_text_join(folder,"|");
 const char *pace=probe_ui.dst.text;
 const char *s=lv_text_join(path,pace);
 const char *x=lv_text_join("1",lv_text_join(probe_ui.left.text,s));
 const char *y=lv_text_join("2",lv_text_join(probe_ui.right.text,s));
 const char *result="invalid";
 if(lv_text_length(folder)>2 && lv_text_length(probe_ui.left.text)==20 && lv_text_length(probe_ui.right.text)==20 &&
  (lv_text_equal(pace,"1") || lv_text_equal(pace,"0"))){
    result=TwinsPairC(RUNNER,lv_text_join(prefix,x),lv_text_join(prefix,y),&io);
 }
 int health=HealthPairC(result);
 if(io!=0){health=3;}
 probe_ui.value.text=result;
 probe_ui.code.value=io;
 err=health;

 probe_ui.status.value=err;
 probe_ui.done.value=probe_ui.done.value+1;
}
void app_init(LV_Context *ctx){}
void dsl_main(void){register_signal_handler(probe_ui.go.value_changed,run);}

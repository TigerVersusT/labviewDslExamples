#include "lv_cdsl_api.h"
#include "assembly.generated.h"
#include "probe.generated.h"
#define DISPATCH J(base,"\\vi\\DeviceC\\DispatchDeviceC.vi")

// Demonstration rules only. No vendor binaries or station-specific limits.
LV_SUBVI int BarcodeRunnerC(const char *s){
 int ok=0;if(lv_text_length(s)==20){ok=1;}return ok;
}
LV_SUBVI int LimitRunnerC(const char *kind,const char *mode,const char *value,const char *lo,const char *hi){
 int ok=0;
 double sample=lv_text_parse(value,0);
 if(sample<=lv_text_parse(hi,0) && (lv_text_equal(mode,"Upper") || sample>=lv_text_parse(lo,0))){ok=1;}
 return ok;
}
#define J lv_text_join
#define E lv_text_equal
#define L lv_text_length
#define S lv_text_slice
#define B lv_text_byte
#define N lv_text_i32
#define C(x) lv_text_chr((uint8_t)(x))
#define NUM(s) ((int)lv_text_parse(s,0))
LV_SUBVI int HeadRunnerC(const char *s,int p){
 int n=-1;
 if(p>=0 && p+4<=L(s)){n=(((int)B(s,p)*256+B(s,p+1))*256+B(s,p+2))*256+B(s,p+3);}
 return n;
}
LV_SUBVI int SkipRunnerC(const char *s,int p,int n){
 int i=0;
 while(i<n && p>=0){
   int k=HeadRunnerC(s,p);
   if(k<0 || k>L(s)-p-4){p=-1;}
   else{p+=4+k;}
   i++;
 }
 return p;
}
LV_SUBVI const char *ItemRunnerC(const char *s,int p,int i){
 int a=SkipRunnerC(s,p,i);
 const char *v="";
 if(a>=0){v=S(s,a+4,HeadRunnerC(s,a));}
 return v;
}
#define F(s,i) ItemRunnerC(s,0,i)
LV_SUBVI const char *PackRunnerC(const char *s){
 int32_t e=0;
 return J(SignedRunnerC(L(s),&e),s);
}
#define P PackRunnerC
LV_SUBVI const char *FoldRunnerC(const char *s){
 int i=0;
 const char *v="";
 while(i<L(s)){
  int c=B(s,i);i++;
  if(c>=65 && c<=90){c+=32;}
  v=J(v,C(c));
  if(c>=128 && i<L(s)){v=J(v,C(B(s,i)));i++;}
 }
 return v;
}
LV_SUBVI const char *LookupRunnerC(const char *s,const char *name){
 int p=0,done=0;
 const char *v="";
 while(p>=0 && p<L(s) && !done){
  if(E(ItemRunnerC(s,p,0),name)){v=ItemRunnerC(s,p,1);done=1;}
  p=SkipRunnerC(s,p,2);
 }
 return v;
}
LV_SUBVI const char *VariablesRunnerC(const char *s,const char *serial){
 int n=HeadRunnerC(s,0),p=4,i=0;
 const char *env="";
 if(n<0 || n>4096){p=-1;}
 while(p>=0 && i<n){
   int kind=(int)B(s,p)*256+B(s,p+1);p+=2;
   const char *key=FoldRunnerC(ItemRunnerC(s,p,0));
   const char *v=ItemRunnerC(s,p,1);
   p=SkipRunnerC(s,p,2);
   if((kind!=27 && kind!=29) || p<0 || L(key)==0 || p>=L(s)){p=-1;}
   else{
     if(E(key,"sn")){v=serial;}
     env=J(env,J(P(key),P(J(C(1),v))));
     p++;
   }
   i++;
 }
 if(p!=L(s)){env="";}
 return env;
}
LV_SUBVI int BadFlowRunnerC(const char *row){
 int invalid=1;
 const char *flags=J(P(F(row,8)),J(P(F(row,9)),P(F(row,10))));
 if(E(flags,J(P(""),J(P(""),P("")))) || E(flags,J(P("T"),J(P("T"),P("0"))))){invalid=0;}
 if(!E(F(row,2),"VI")){invalid=1;}
 return invalid;
}
LV_SUBVI const char *ParseRunnerC(const char *s,int slot,const char *serial){
 int p=SkipRunnerC(s,0,4),t=0,integrity=0;
 const char *vars=VariablesRunnerC(F(s,3),serial);
 const char *seq="";
 if(L(vars)==0 || slot<1 || slot>2){p=-1;}
 while(t<26 && p>=0){
   int n=HeadRunnerC(s,p),w=HeadRunnerC(s,p+4),i=0;
   p+=8;
   if(n<0 || n>10000 || (w!=12 && (n!=0 || w!=0))){p=-1;}
   while(i<n && p>=0){
     int next=SkipRunnerC(s,p,12);
     if(next>=0 && (t<2 || (t>=3*slot-1 && t<=3*slot+1))){
       const char *row=S(s,p,next-p);
       if(!E(F(row,11),"1")){
         seq=J(seq,J(C(t),P(row)));
         integrity+=BadFlowRunnerC(row);
       }
     }
     p=next;i++;
   }
   t++;
 }
 const char *out="";
 if(p==L(s) && L(seq)>0 && integrity==0){out=J(P(vars),seq);}
 return out;
}
LV_SUBVI const char *LoadRunnerC(const char *request){
 int32_t e=0;
 const char *s=lv_blob_read(S(request,21,L(request)), -1,&e);
 const char *out="";
 if(e==0){out=ParseRunnerC(s,(int)B(request,0)-48,S(request,1,20));}
 return out;
}
LV_SUBVI const char *DecodeRunnerC(const char *s){
 int n=lv_text_length(s),i=0,b=0,d=0,ok=1;
 const char *out="";
 while(i<n && ok){
  int c=lv_text_byte(s,i);i++;
  if(c==9 || c==10 || c==13 || c==32){
   if(d>0){out=lv_text_join(out,lv_text_chr((uint8_t)b));d=0;b=0;}
  }else{
   if(c>=48 && c<=57){b=b*16+c-48;}
   else if(c>=65 && c<=70){b=b*16+c-55;}
   else if(c>=97 && c<=102){b=b*16+c-87;}
   else{ok=0;}
   d++;if(d>2){ok=0;}
  }
 }
 if(d>0){out=lv_text_join(out,lv_text_chr((uint8_t)b));}
 if(!ok){out="";}
 return out;
}
// Parse a string matrix with 16 columns. Reject truncation before touching the target.
LV_SUBVI int MatrixRunnerC(const char *s){
 int n=HeadRunnerC(s,0);
 if(n<0 || n>4096 || HeadRunnerC(s,4)!=16 || SkipRunnerC(s,8,n*16)!=L(s)){n=-1;}
 return n;
}
LV_SUBVI const char *MeasureRunnerC(const char *t,const char *v,int element){
 const char *s="";
 int32_t e=0;
 if(E(t,"String")){
    if(element<0){s=F(v,0);}
    else if(element<HeadRunnerC(v,0)){s=ItemRunnerC(v,4,element);}
 }else if(E(t,"Boolean") && L(v)>0){
   s="FALSE";
   if(B(v,0)!=0){s="TRUE";}
 }else if(E(t,"U8") && L(v)>0){s=N(B(v,0));}
 else if(E(t,"U16") && element>=0 && element<HeadRunnerC(v,0)){
   s=N((int)B(v,4+2*element)*256+B(v,5+2*element));
 }else if((E(t,"I32") || E(t,"U32")) && L(v)==4){s=N(HeadRunnerC(v,0));}
 else if(E(t,"Double Float") && element>=0 && element<HeadRunnerC(v,0)){
    double d=RealRunnerC(S(v,4+8*element,8),&e);
    if(e==0){s=lv_text_fixed(d,6);}
 }
 return s;
}
LV_SUBVI const char *AssessRunnerC(const char *outputs,const char *s){
 int p=8,n=MatrixRunnerC(s),i=0,idx=-1,count=0,verdict=1,updates=0;
 const char *delta="";
 const char *prior="";
 while(i<n){
   const char *parent=ItemRunnerC(s,p,0);
   const char *name=ItemRunnerC(s,p,1);
   const char *t=ItemRunnerC(s,p,3);
   const char *mode=ItemRunnerC(s,p,4);
   const char *key=ItemRunnerC(s,p,8);
   if(L(parent)>0){
     name=parent;
     if(!E(prior,parent)){idx=0;}
     else{idx++;}
   }else{idx=-1;}
   prior=parent;
   const char *v=LookupRunnerC(outputs,name);
   if(E(t,"Cluster") && (L(v)<9 || B(v,0)!=0)){verdict=0;}
   if(E(mode,"Upper") || E(mode,"Low&Up") || E(mode,"Display") || L(key)>0){
      const char *sample=MeasureRunnerC(t,v,idx);
      if(L(v)==0){verdict=0;}
      if(E(mode,"Upper") || E(mode,"Low&Up")){
         if(L(sample)==0 || !LimitRunnerC(t,mode,sample,ItemRunnerC(s,p,6),ItemRunnerC(s,p,7))){verdict=0;}
      }
      if(L(key)>0){
        delta=J(delta,J(P(FoldRunnerC(key)),P(J(C(1),sample))));
        updates++;
      }
      if(L(mode)>0){count++;}
   }
   p=SkipRunnerC(s,p,16);i++;
 }
 if(n<1){verdict=0;}
 if(count==0){count=1;}
 return J(P(N(verdict)),J(P(N(count)),J(P(N(updates)),delta)));
}
LV_SUBVI const char *ActionRunnerC(const char *row,const char *env,const char *serial,const char *base){
 int32_t err=0;
 const char *reply=CallTextRunnerC(DISPATCH,J(P(base),J(P(env),row)),&err);
 const char *out="";
 if(err!=0 || L(reply)==0){out=J("!run",N(err));}
 else if(B(reply,0)==33){out=reply;}
 else{
   const char *mark=F(reply,0);
   int offset=SkipRunnerC(reply,0,2);
   const char *values=S(reply,offset,L(reply));
   const char *name=F(row,3);
   const char *assess=J(P("1"),J(P("1"),P("0")));
   int proof=0;
   if(E(mark,"+")){
     assess=AssessRunnerC(values,DecodeRunnerC(F(row,7)));
     if(E(name,"Echo.vi")){
       if(E(F(LookupRunnerC(values,"$return"),0),serial)){proof=1;}
       else{proof=-1;}
     }
   }
   const char *delta=S(assess,SkipRunnerC(assess,0,3),L(assess));
   out=J(S(reply,0,offset),J(P(N(proof)),J(P(F(assess,0)),J(P(F(assess,1)),J(P(F(assess,2)),P(delta))))));
 }
 return out;
}
LV_SUBVI int PauseRunnerC(const char *row){
 int ms=0;
 if(E(F(row,3),"Delay.vi")){
  const char *args=DecodeRunnerC(F(row,6));
  ms=NUM(ItemRunnerC(args,8,5));
 }
 return ms;
}
LV_SUBVI const char *WalkRunnerC(const char *data,const char *serial,int slot,int pace,const char *base){
 int p=SkipRunnerC(data,0,1),pc=0,failed=0,stop=0,fields=0,lines=0,proof=0,writes=0;
 const char *env=F(data,0);
 const char *trace="";
 while(p>=0 && p<L(data) && !stop){
  int stage=B(data,p);p++;pc++;
  const char *row=ItemRunnerC(data,p,0);
  p=SkipRunnerC(data,p,1);
  if(!failed || stage==slot*3+1){
    const char *a=ActionRunnerC(row,env,serial,base);
    trace=J(trace,J(".",N(pc)));
    if(L(a)==0 || B(a,0)==33){trace=J(trace,a);stop=1;}
    else{
      trace=J(trace,F(a,0));
      fields+=NUM(F(a,1));
      proof+=NUM(F(a,2));
      lines+=NUM(F(a,4));
      writes+=NUM(F(a,5));
      env=J(F(a,6),env);
      if(!failed && (!E(F(a,3),"1") || E(F(a,2),"-1"))){failed=pc;}
      if(pace){
        int ms=PauseRunnerC(row);
        if(ms>0 && ms<=60000){lv_wait_ms((uint32_t)ms);}
        if(ms<0 || ms>60000){stop=1;}
      }
    }
  }
 }
 const char *t=J(N(writes),J("/",J(N(proof),trace)));
 t=J(N(fields),J("/",J(N(lines),J("/",t))));
 return J(serial,J("/",J(N(failed),J("/",t))));
}
LV_SUBVI const char *RunnerRunnerC(const char *incoming){
 int sep=0;
 while(sep<L(incoming) && B(incoming,sep)!=124){sep++;}
 const char *base=S(incoming,0,sep);
 const char *request=S(incoming,sep+1,L(incoming));
 const char *out="invalid";
 if(L(request)>22){
   const char *serial=S(request,1,20);
   const char *data=LoadRunnerC(S(request,0,L(request)-1));
   if(L(data)>0 && BarcodeRunnerC(serial)){
     int pace=0;
     if(B(request,L(request)-1)==49){pace=1;}
     out=WalkRunnerC(data,serial,(int)B(request,0)-48,pace,base);
   }
 }
 return out;
}

void run(LV_Context *ctx,const LV_BoolEvent *e){
 int32_t io=0;
 int err=0;
 probe_ui.value.text=RunnerRunnerC(probe_ui.src.text);
 probe_ui.status.value=err;
 probe_ui.done.value=probe_ui.done.value+1;
}
void app_init(LV_Context *ctx){}
void dsl_main(void){register_signal_handler(probe_ui.go.value_changed,run);}

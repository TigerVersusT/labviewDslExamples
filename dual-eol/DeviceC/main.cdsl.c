#include "lv_cdsl_api.h"
#include "assembly.generated.h"
#include "probe.generated.h"
#define REGISTRY ";testfunctions\\demo\\echo.vi=Echo.vi|_115_101_114_105_97_108:String:|;"
#define DEVROOT ""
#define J lv_text_join
#define E lv_text_equal
#define L lv_text_length
#define S lv_text_slice
#define B lv_text_byte
#define N lv_text_i32
#define C(x) lv_text_chr((uint8_t)(x))
#define NUM(s) ((int)lv_text_parse(s,0))
LV_SUBVI int HeadDeviceC(const char *s,int p){
 int n=-1;
 if(p>=0 && p+4<=L(s)){n=(((int)B(s,p)*256+B(s,p+1))*256+B(s,p+2))*256+B(s,p+3);}
 return n;
}
LV_SUBVI int SkipDeviceC(const char *s,int p,int n){
 int i=0;
 while(i<n && p>=0){
   int k=HeadDeviceC(s,p);
   if(k<0 || k>L(s)-p-4){p=-1;}
   else{p+=4+k;}
   i++;
 }
 return p;
}
LV_SUBVI const char *ItemDeviceC(const char *s,int p,int i){
 int a=SkipDeviceC(s,p,i);
 const char *v="";
 if(a>=0){v=S(s,a+4,HeadDeviceC(s,a));}
 return v;
}
#define F(s,i) ItemDeviceC(s,0,i)
LV_SUBVI const char *PackDeviceC(const char *s){
 int32_t e=0;
 return J(SignedDeviceC(L(s),&e),s);
}
#define P PackDeviceC
LV_SUBVI const char *FoldDeviceC(const char *s){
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
LV_SUBVI const char *LookupDeviceC(const char *s,const char *name){
 int p=0,done=0;
 const char *v="";
 while(p>=0 && p<L(s) && !done){
  if(E(ItemDeviceC(s,p,0),name)){v=ItemDeviceC(s,p,1);done=1;}
  p=SkipDeviceC(s,p,2);
 }
 return v;
}
LV_SUBVI const char *DecodeDeviceC(const char *s){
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
LV_SUBVI int MatrixDeviceC(const char *s){
 int n=HeadDeviceC(s,0);
 if(n<0 || n>4096 || HeadDeviceC(s,4)!=16 || SkipDeviceC(s,8,n*16)!=L(s)){n=-1;}
 return n;
}
LV_SUBVI int FindDeviceC(const char *s,const char *part,int base){
 int i=base,k=-1;
 while(i+L(part)<=L(s) && k<0){
  if(E(S(s,i,L(part)),part)){k=i;}
  i++;
 }
 return k;
}
LV_SUBVI const char *TokenDeviceC(const char *v){
 int i=0;
 const char *out="";
 while(i<L(v)){out=J(out,J("_",N(B(v,i))));i++;}
 return out;
}
LV_SUBVI const char *ExpandDeviceC(const char *source,const char *env,const char *literal){
 const char *v=literal;
 if(L(source)>0 && !E(source,"Length")){
   int a=FindDeviceC(source,"${",0),b=FindDeviceC(source,"}",0);
   const char *key=source;
   if(a>=0 && b>a){key=S(source,a+2,b-a-2);}
   int op=FindDeviceC(key,"+",1);
   if(op<0){op=FindDeviceC(key,"-",1);}
   const char *base=key;
   if(op>0){base=S(key,0,op);}
   const char *pair=LookupDeviceC(env,FoldDeviceC(base));
   if(L(pair)==0){v=C(255);}
   else{
     v=S(pair,1,L(pair));
     if(op>0){
       const char *offset=S(key,op,L(key));
       double x=lv_text_parse(v,0)+lv_text_parse(offset,0);
       if(L(v)==0 || lv_text_number_end(v,0)!=L(v) || lv_text_number_end(offset,0)!=L(offset) || x< -2147483648.0 || x>2147483647.0){v=C(255);}
       else{v=N((int)x);}
     }
     if(a>=0 && b>a){v=J(S(source,0,a),J(v,S(source,b+1,L(source))));}
   }
 }
 return v;
}
LV_SUBVI int EnumDeviceC(const char *list,const char *v){
 int i=0,n=0,p=0,found=-1;
 while(i<=L(list)){
   int c=B(list,i);
   if(c==9 || c==13 || c==10 || i==L(list)){
     if(i>p && E(v,S(list,p,i-p))){found=n;}
     p=i+1;n++;
   }
   i++;
 }
 return found;
}
LV_SUBVI const char *EncodeFieldDeviceC(const char *t,const char *v,const char *choices){
 const char *out="";
 if(E(t,"String") || E(t,"VISA Resource")){out=P(v);}
 else if(E(t,"Boolean")){
  if(E(v,"TRUE")){out=C(1);}
  if(E(v,"FALSE")){out=C(0);}
 }else if(E(t,"Enum U16")){
  int idx=EnumDeviceC(choices,TokenDeviceC(v));
  if(idx>=0){int32_t e=0;out=S(SignedDeviceC(idx,&e),2,2);}
 }else if(L(v)>0 && lv_text_number_end(v,0)==L(v)){
  double x=lv_text_parse(v,0);
  if(E(t,"U8") && x>=0.0 && x<=255.0){out=C((int)x);}
  if(E(t,"U32") && x>=0.0 && x<=4294967295.0){int32_t e=0;out=EncodeDeviceC(x,&e);}
  if(E(t,"I32") && x>=-2147483648.0 && x<=2147483647.0){int32_t e=0;out=SignedDeviceC((int)x,&e);}
 }
 if(E(v,C(255))){out="";}
 return out;
}
LV_SUBVI const char *PacketDeviceC(const char *label,const char *value){
 const char *pad=C(0);
 int i=0;
 while(i<8){pad=J(pad,pad);i++;}
 const char *key=label;

 const char *s="";
 if(L(key)>0 && L(key)<=64 && L(value)>0 && L(value)<=189){
   s=J(C(L(key)),J(C(L(value)),C(2)));
   s=J(s,S(J(key,pad),0,64));
   s=J(s,S(J(value,pad),0,189));
 }
 return s;
}
LV_SUBVI const char *SignatureDeviceC(const char *schema,const char *key,const char *t){
 const char *spec=J("|",J(TokenDeviceC(key),J(":",J(t,":"))));
 int pos=FindDeviceC(schema,spec,0);
 const char *choices="!";
 if(pos>=0){
    int start=pos+L(spec);
    choices=S(schema,start,FindDeviceC(schema,"|",start)-start);
 }
 return choices;
}
LV_SUBVI const char *MemberDeviceC(const char *child,const char *x,int count,int array){
 const char *part=EncodeFieldDeviceC(child,x,"");
 if(array){
    if(!E(child,"U8")){part="";}
 }else{
    if(count==0 && !E(child,"Boolean")){part="";}
    if(count==1 && !E(child,"I32")){part="";}
    if(count==2 && !E(child,"String")){part="";}
 }
 return part;
}
LV_SUBVI const char *InputsDeviceC(const char *s,const char *env,const char *schema){
 int n=MatrixDeviceC(s),i=0,p=8,ok=1;
 const char *result="";
 while(i<n && ok){
   const char *key=ItemDeviceC(s,p,1);
   const char *t=ItemDeviceC(s,p,3);
   const char *v=ExpandDeviceC(ItemDeviceC(s,p,4),env,ItemDeviceC(s,p,5));
   const char *data="";
   const char *choices=SignatureDeviceC(schema,key,t);
   if(E(choices,"!") || L(ItemDeviceC(s,p,0))>0){ok=0;}
   if(E(t,"Array") || E(t,"Cluster")){
     int count=0;
     int array=E(t,"Array");
     p=SkipDeviceC(s,p,16);i++;
     while(i<n && E(ItemDeviceC(s,p,0),key) && ok){
       const char *child=ItemDeviceC(s,p,3);
       const char *x=ExpandDeviceC(ItemDeviceC(s,p,4),env,ItemDeviceC(s,p,5));
       const char *part=MemberDeviceC(child,x,count,array);
       if(L(part)==0){ok=0;}
       data=J(data,part);
       p=SkipDeviceC(s,p,16);i++;count++;
     }
     if(array){
       if(count!=NUM(v)){ok=0;}
       data=P(data);
     }else if(count!=3 || B(data,0)!=0){ok=0;}
   }else{
     data=EncodeFieldDeviceC(t,v,choices);
     p=SkipDeviceC(s,p,16);i++;
   }
   const char *packet=PacketDeviceC(key,data);
   if(L(packet)==0){ok=0;}
   result=J(result,packet);
 }
 if(!ok || n<1){result="";}
 return result;
}
LV_SUBVI const char *RouteDeviceC(const char *file,const char *path){
 const char *s=FoldDeviceC(path);
 const char *result="";
 int p=FindDeviceC(s,"testfunctions\\",0);
 if(p>=0){
   const char *rel=S(s,p,L(s));
   const char *name=FoldDeviceC(file);
   if(E(S(rel,L(rel)-L(name)-1,L(name)+1),J("\\",name))){
     {
       const char *list=REGISTRY;
       const char *key=J(";",J(rel,"="));
       int pos=FindDeviceC(list,key,0);
       if(pos>=0){
         int start=pos+L(key);
         int end=FindDeviceC(list,";",start);
         if(end>start){result=J(DEVROOT,S(list,start,end-start));}
       }
     }
   }
 }
 return result;
}
LV_SUBVI const char *DispatchDeviceC(const char *message){
 const char *base=F(message,0); const char *env=F(message,1);
 const char *row=S(message,L(base)+L(env)+8,L(message));
 const char *schema=RouteDeviceC(F(row,3),F(row,4));
 int split=FindDeviceC(schema,"|",0);
 const char *path=S(schema,0,split);
 const char *s=DecodeDeviceC(F(row,6));
 const char *table=InputsDeviceC(s,env,schema);
 const char *result="!path";
 if(E(schema,"-")){result=J(P("-"),P(N(HeadDeviceC(s,0))));}
 else if(split>0 && L(path)>0){
   result="!input";
   if(L(table)>0){
    int32_t err=0;
    const char *values=InvokeDeviceC(J(base,J("\\vi\\Mocks\\",path)),table,L(table)/256,&err);
    result=J("!call",N(err));
    if(err==0 && L(values)>0){result=J(P("+"),J(P(N(HeadDeviceC(s,0))),values));}
   }
 }
 return result;
}

void run(LV_Context *ctx,const LV_BoolEvent *e){
 int32_t io=0;
 int err=0;
 probe_ui.value.text=DispatchDeviceC(probe_ui.src.text);
 probe_ui.status.value=err;
 probe_ui.done.value=probe_ui.done.value+1;
}
void app_init(LV_Context *ctx){}
void dsl_main(void){register_signal_handler(probe_ui.go.value_changed,run);}

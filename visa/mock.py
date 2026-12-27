"""Exercise the shipped C event bodies with deterministic virtual I/O."""
import argparse, ctypes, subprocess, tempfile
from pathlib import Path
from vectors import frame

HEADER=r"""
typedef unsigned char uint8_t;
typedef unsigned int uint32_t;
typedef int int32_t;
typedef struct { int value; } LV_BoolEvent,LV_TimerEvent,LV_Context;
typedef struct { double value; const char *text; } Field;
static struct { Field received,status,active,replies,channel,last,port,start,stop,sample,power,seconds,count,hexout,length; } bench_ui;
#define register_signal_handler(a,b)
#define register_timer_handler(a,b)
static int fault,opened,writes,closes,delay,channel,broken;
static unsigned lv_visa_open(const char *p,int *e){
    if(fault==1){*e=-21;return 0;}
    if(opened) broken=1;
    opened=1;return 17;
}
static void lv_visa_configure_serial(unsigned h,int b,int d,int p,int s,int *e){
    if(h!=17||b!=9600||d!=8||p||s!=10) broken=1;
    if(fault==2)*e=-22;
}
static void lv_visa_set_termination(unsigned h,int on,int term,int *e){if(!on||term!=10)broken=1;}
static void lv_visa_set_timeout(unsigned h,int ms,int *e){if(ms!=300)broken=1;}
static void lv_visa_close(unsigned h,int *e){
    if(!opened||h!=17)broken=1;
    closes++;opened=0;
}
static unsigned lv_visa_write(unsigned h,uint8_t *p,unsigned n,int *e){
    if(!opened||h!=17||n!=3||p[0]!=63||p[2]!=10)broken=1;
    channel=p[1]-48;writes++;return fault==6 ? 1 : n;
}
static unsigned lv_visa_read(unsigned h,uint8_t *p,unsigned n,int *e){
    if(!opened||h!=17||n!=4)broken=1;
    if(fault==3){*e=-23;return 0;}
    if(fault==4){p[0]=79;p[1]=10;return 2;}
    p[0]=fault==5?78:79;p[1]=75;p[2]=48+channel;p[3]=10;
    *e=7;return 4;
}
static unsigned lv_tick_ms(void){return 0;}
static void lv_timer_arm(LV_Context *ctx,int id,unsigned ms){delay=ms;}
static char output[200],digit[2];
static const char *lv_text_slice(const char *s,int i,int n){digit[0]=s[i];return digit;}
static const char *lv_text_join(const char *s,const char *d){
    int i=0;while(s[i])i++;
    output[i]=*d;output[i+1]=0;return output;
}
#ifdef _WIN32
#define API __declspec(dllexport)
int entry(void *a,unsigned b,void *c){return 1;}
int _fltused=0;
#else
#define API
#endif
"""
TEST=r"""
#define CHECK(x) if(!(x))return __LINE__
API int test(void){
    LV_BoolEvent e={1};
    app_init(0);
#ifdef POLL
    fault=1;on_start(0,&e);CHECK(!opened&&bench_ui.status.value==-21);
    fault=2;on_start(0,&e);CHECK(!opened&&closes==1&&bench_ui.status.value==-22);
    fault=0;on_start(0,&e);on_start(0,&e);
    for(int i=0;i<10;i++) tick(0,0);
    CHECK(replies==10&&delay==500&&bench_ui.status.value==0);
    fault=3;tick(0,0);CHECK(bench_ui.status.value==-23&&replies==10);
    on_stop(0,&e);tick(0,0);CHECK(writes==11&&!opened);
    fault=0;on_start(0,&e);tick(0,0);tick(0,0);CHECK(replies==12);
    on_stop(0,&e);tick(0,0);CHECK(writes==13&&!opened&&closes==3);
#elif defined(ONCE)
    on_once(0,&e);CHECK(replies==1&&!opened);
    fault=4;on_once(0,&e);CHECK(bench_ui.received.value==2&&bench_ui.status.value==-101);
    fault=5;on_once(0,&e);CHECK(bench_ui.status.value==-102);
    fault=3;on_once(0,&e);CHECK(bench_ui.status.value==-23);
    bench_ui.received.value=4;fault=6;on_once(0,&e);CHECK(bench_ui.status.value==-103&&bench_ui.received.value==0&&closes==5&&replies==1);
    bench_ui.received.value=4;fault=1;on_once(0,&e);CHECK(bench_ui.received.value==0&&bench_ui.status.value==-21);
#else
    on_sample(0,&e);CHECK(bench_ui.status.value==-105);
    on_start(0,&e);
    for(int i=0;i<4;i++){
        bench_ui.channel.value=i;on_sample(0,&e);CHECK(channel==i&&bench_ui.last.value==i);
    }
    bench_ui.channel.value=4;on_sample(0,&e);CHECK(bench_ui.status.value==-104&&writes==4);
    on_stop(0,&e);CHECK(!opened&&closes==1);
#endif
    app_shutdown(0);CHECK(!broken&&!opened);return 0;
}
"""
ENCODE=r"""
API const char *render(double p,double s,double n){
    bench_ui.power.value=p;bench_ui.seconds.value=s;bench_ui.count.value=n;
    encode(0,0);return bench_ui.hexout.text;
}
"""

def run(cc,flags):
    for kind in ["st-frame","single-frame","poll","poll-compat","controller","controller-g"]:
        src=(Path(__file__).parent/kind/"main.cdsl.c").read_text(encoding="utf8")
        if kind=="controller":
            src=src[src.index("static uint32_t handle;"):]
        src="\n".join(line for line in src.splitlines() if not line.startswith("#include"))
        define="#define ONCE\n" if kind=="single-frame" else "#define POLL\n" if kind.startswith("poll") else ""
        with tempfile.TemporaryDirectory() as td:
            c=Path(td)/"mock.c"
            lib=Path(td)/"mock.dll"
            c.write_text(HEADER+define+src+(ENCODE if kind=="st-frame" else TEST))
            if Path(cc).name.lower() in ("cl","cl.exe"):
                symbol="render" if kind=="st-frame" else "test"
                subprocess.run([cc,"/nologo","/std:c11","/utf-8","/LD",*flags,c.name,"/Fe:mock.dll","/link","/export:"+symbol],cwd=td,check=True)
            else:
                subprocess.run([cc,"-shared",*flags,str(c),"-o",str(lib)],cwd=td,check=True)
            dll=ctypes.CDLL(str(lib))
            try:
                if kind=="st-frame":
                    dll.render.argtypes=[ctypes.c_double]*3
                    dll.render.restype=ctypes.c_char_p
                    for args in [(60,10,1),(0,0,1),(100,999.9,28),(60,.25,1),(60,10,0),(101,0,1)]:
                        actual=dll.render(*args)
                        if actual!=frame(*args).hex().upper().encode():
                            raise ValueError((args,actual))
                else:
                    result=dll.test()
                    if result: raise ValueError((kind,"mock.c",result))
                print(kind,"PASS")
            finally:
                import _ctypes
                if hasattr(_ctypes,"FreeLibrary"): _ctypes.FreeLibrary(dll._handle)

if __name__=="__main__":
    p=argparse.ArgumentParser()
    p.add_argument("--cc",default="gcc")
    p.add_argument("flags",nargs=argparse.REMAINDER)
    a=p.parse_args()
    run(a.cc,[f for f in a.flags if f!="--"])


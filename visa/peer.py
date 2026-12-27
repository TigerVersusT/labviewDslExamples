"""Virtual bench peer. No device is opened without both explicit arguments."""
import argparse
import json
import re
import time

def respond(request, fault="ok"):
    if request not in (b"?0\n", b"?1\n", b"?2\n", b"?3\n"):
        raise ValueError("Unexpected query: "+request.hex())
    return {"ok": b"OK"+request[1:], "timeout": b"", "short": b"O\n",
            "wrong": b"NO"+request[1:]}[fault]

def record(t, request, fault):
    return dict(ms=t, query=request.hex(), response=respond(request,fault).hex())

def main():
    p=argparse.ArgumentParser()
    p.add_argument("--log", required=True)
    p.add_argument("--virtual-port")
    p.add_argument("--confirm-isolated-pair",action="store_true")
    p.add_argument("--fault", choices=["short","wrong","timeout","ok"], default="timeout")
    p.add_argument("--at", type=int,default=11)
    a=p.parse_args()
    if a.at<1: p.error("Supply a positive --at")
    previous=None
    def reply(i,t,request):
        nonlocal previous
        if i==a.at or (previous is not None and t-previous<1500):
            item=record(t,request,a.fault)
            if a.fault=="timeout": previous=t
        else:
            previous=None
            item=record(t,request,"ok")
        stream.write(json.dumps(item)+"\n")
        stream.flush()
        print(i,item,flush=True)
        return bytes.fromhex(item["response"])
    with open(a.log,"x",encoding="ascii") as stream:
        if not a.virtual_port:
            print("Synthetic timestamps only. No hardware.")
            for i in range(1,15):
                reply(i,i*500+(2000 if i>11 else 0),b"?0\n")
            stream.write(json.dumps({"end_ms":11000})+"\n")
            return
        if not a.confirm_isolated_pair or not re.fullmatch(r"COM[1-9][0-9]*",a.virtual_port):
            p.error("Name the virtual peer and confirm isolation")
        import serial
        with serial.Serial(a.virtual_port,9600,timeout=.2,write_timeout=.3) as pair:
            start=time.monotonic_ns()
            def ms(): return (time.monotonic_ns()-start)//1000000
            i=0
            try:
                while True:
                    request=pair.read_until(b"\n",3)
                    if not request: continue
                    i+=1
                    output=reply(i,ms(),request)
                    if output and pair.write(output)!=len(output):
                        raise IOError("Short write")
            except KeyboardInterrupt:
                stream.write(json.dumps({"end_ms":ms()})+"\n")

if __name__=="__main__":
    main()


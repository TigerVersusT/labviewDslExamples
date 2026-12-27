"""Reference vectors for manual comparison. No LabVIEW or serial hardware."""
from peer import respond
from check_poll import verify

def frame(power,seconds,count):
    from decimal import Decimal, ROUND_HALF_UP
    if not (0<=power<=100 and 0<=seconds<=999.9 and 1<=count<=28):
        return b""
    ticks=int((Decimal(str(seconds))*10).to_integral_value(rounding=ROUND_HALF_UP))
    return (b"BX\x00Y\x01\x00"+bytes([count,1])+
            (bytes([power])+ticks.to_bytes(2,"big"))*count+
            b"\x00\x00\x01"*(28-count)+b"\0\r\n")

def check():
    for case in [(60,10,1),(0,0,1),(100,999.9,28),(60,0.25,1),(0,0,0),(101,0,1)]:
        data=frame(*case)
        print(case,len(data),data.hex().upper())
    assert frame(60,10,1)==bytes.fromhex("42580059010001013C0064"+"000001"*27+"000D0A")
    assert frame(100,999.9,28)==bytes.fromhex("4258005901001C01"+"64270F"*28+"000D0A")
    assert frame(60,0.25,1)[10]==3
    assert not frame(0,0,0) and not frame(101,0,1)
    for ch in range(4):
        assert respond(bytes([63,48+ch,10]))==bytes([79,75,48+ch,10])
    assert respond(b"?0\n","short")==b"O\n"
    assert respond(b"?0\n","wrong")==b"NO0\n"
    assert respond(b"?0\n","timeout")==b""
    for bad in (b"",b"?4\n"):
        try: respond(bad)
        except ValueError: continue
        raise AssertionError(bad)
    rows=[dict(ms=i*500+(2000 if i>10 else 0),query="3f300a",response="" if i==10 else "4f4b300a") for i in range(13)]+[dict(end_ms=10000)]
    verify(rows)
    for i,patch in [(2,dict(ms=50)),(10,dict(response="00")),(11,dict(ms=5500)),(-1,dict(end_ms=8100))]:
        broken=rows.copy()
        broken[i]=dict(rows[i],**patch)
        try: verify(broken)
        except ValueError: continue
        raise AssertionError(patch)
    print("PASS: vectors, protocol and negative logs")

if __name__=="__main__": check()

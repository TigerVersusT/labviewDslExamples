"""Independent log validator. Intervals are illustrative acceptance limits."""
import json
import sys

def verify(rows):
    data=rows[:-1]
    if len(data)<13 or "end_ms" not in rows[-1]:
        raise ValueError("Need 10 normal, one dropped, two after reconnect and a clean end")
    resume=11
    while resume<len(data) and data[resume]["response"]=="": resume+=1
    if len(data)-resume<2: raise ValueError("Need two replies after reconnect")
    for i,row in enumerate(data):
        if row["query"]!="3f300a" or row["response"]!=("" if 10<=i<resume else "4f4b300a"):
            raise ValueError(f"Invalid query or response at {i+1}")
        if i:
            gap=row["ms"]-data[i-1]["ms"]
            if i==resume:
                if gap<1500: raise ValueError("First stop interval too short")
            elif not 350<=gap<=850:
                raise ValueError(f"Unexpected period {gap} at {i+1}")
    if rows[-1]["end_ms"]-data[-1]["ms"]<1500:
        raise ValueError("Second stop interval too short")
    print("PASS: 10 replies, timeout, quiet gap, reconnect,",len(data)-resume,"replies, quiet end")

if __name__=="__main__":
    with open(sys.argv[1], encoding="ascii") as f: verify([json.loads(line) for line in f])


"""Jetson side of the isolated PW-SH5 column 5 bench. No raw GPIO commands."""
import argparse,json,time,struct
from perf import packet,find_device

FIELDS='tag model stage job fault pin high low ssp reads pulses rows seen alt56 us mask'.split()
def status(dev):
    r=dict(zip(FIELDS,struct.unpack('<16I',packet(dev,0x52,5,64))))
    if r['tag']!=0x354c4f43 or r['model']!=5:
        raise ValueError("Expected SH5 column bench")
    return r

def main():
    p=argparse.ArgumentParser()
    p.add_argument('action',choices=['status','baseline','short','hold','train','keys'])
    p.add_argument('--port',required=True)
    p.add_argument('--wait',type=int,default=0)
    a=p.parse_args()
    until=time.monotonic()+a.wait
    while True:
        try:
            dev=open(find_device(a.port),'rb+',buffering=0)
            break
        except (FileNotFoundError,ValueError):
            if time.monotonic()>=until:raise
            time.sleep(.25)
    with dev:
        r=status(dev)
        print(json.dumps(r),flush=True)
        if a.action=='status':return
        target=['baseline','short','hold','train','keys'].index(a.action)+1
        if r['fault'] or r['job'] or target!=r['stage']+1 or (r['pin']&15)!=7:
            raise ValueError('Out of sequence or pin is not an idle GPIO output')
        packet(dev,0x54,20+target,0,64)
        until=time.monotonic()+80
        old=None
        while time.monotonic()<until:
            time.sleep(.04 if target==5 else .15)
            r=status(dev)
            changed=(r['rows'],r['seen'],r['alt56'])
            if changed!=old or not r['job']:
                print(json.dumps(r),flush=True)
                old=changed
            if r['fault']:raise RuntimeError('Bench interlock')
            if not r['job'] and r['stage']==target:return
        raise TimeoutError
if __name__=='__main__':main()

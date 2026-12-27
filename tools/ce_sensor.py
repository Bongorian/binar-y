"""H7800 only: one bounded CE-style sensor pulse per sample, stopped trial."""
import argparse,json,struct,time
from diagnose import status
from perf import packet,find_device
from power import snapshot

def sample(dev):
    r=status(dev)
    if r['version'] not in (31,32,33,34) or not r['trial'] or r['model']!=5 or r['phase']!='DONE' or r['output'] or r['playing']:
        raise RuntimeError('Expected H7800 v31 through v34 RAM trial at LOG DONE')
    def read(value):
        d=struct.unpack('<16I',packet(dev,0x5a,value,64))
        if d[0]!=0x3143544e:raise ValueError('Wrong endpoint')
        return d
    before=read(0x7800)
    time.sleep(.14)
    d=read(0)
    if d[1]!=before[1]+1 or d[3]!=before[3] or d[6]&1023 or not 9500<=d[5]<15000:
        raise RuntimeError(f'No valid conversion: {before[:7]} -> {d[:7]}')
    return dict(**snapshot(dev),seq=d[1],sensor_raw=d[2],failed=d[3],age_us=d[4],pulse_us=d[5],source_after=d[6]&1023)
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--port')
    p.add_argument('--h7800',action='store_true',required=True)
    p.add_argument('--count',type=int,default=1)
    a=p.parse_args()
    if not 1<=a.count<=120:p.error('count must be 1..120')
    with open(find_device(a.port),'rb+',buffering=0) as dev:
        for i in range(a.count):
            if i:time.sleep(1)
            row=sample(dev)
            print(json.dumps(row),flush=True)
            if not 1<row['sensor_raw']<4094:break

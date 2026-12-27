"""CE and bare-metal comparison, never infer cell temperature from an ADC code."""
from pathlib import Path
from statistics import median
from struct import unpack_from
import argparse,json

def decode(data):
    if len(data)!=26*128:
        raise ValueError('Unexpected or incomplete CE log')
    for i in range(26):
        r=data[128*i:128*(i+1)]
        magic,n,t,size,error=unpack_from('<5I',r)
        if magic!=0x31435942 or n!=i or size>96:
            raise ValueError('Invalid CE record')
        if not i: start=t
        row=dict(ms=(t-start)&0xffffffff,bytes=size,error=error)
        for key,offset,fmt in [('ac',0,'B'),('flags',1,'B'),('percent',2,'B'),
                               ('mV',24,'I'),('mA',28,'i'),('avg_mA',32,'i'),
                               ('avg_ms',36,'I'),('used_mAh',40,'i'),('temp_deciC',44,'i'),('backup_offset48_signed_raw',48,'i')]:
            if size>=offset+(1 if fmt=='B' else 4):
                row[key]=unpack_from('<'+fmt,r,32+offset)[0]
        yield row

def summary(rows,keys):
    out={}
    for k in keys:
        v=[r[k] for r in rows if k in r and r[k] is not None]
        if v:out[k]=[min(v),median(v),max(v)]
    return out

def compare(ce,logs):
    rows=list(decode(ce.read_bytes()))
    out=dict(ce_raw=summary(rows,set().union(*(r.keys() for r in rows))),
             samples=len(rows),usable_length=sum(r['bytes']>=48 for r in rows))
    out['charging_flag_count']=sum(bool(r['flags']&8) for r in rows
                                   if r.get('flags',255)!=255)
    out['current_all_zero']=all(r.get('mA')==0 for r in rows)
    for path in logs:
        seen={}
        for line in path.read_text().splitlines():
            r=json.loads(line)
            r=r.get('power',r)
            if r.get('ext_seq') and r['ext_age_us']<2000000:
                seen[r['ext_seq']]=r
        if not seen:raise ValueError('No fresh v29 measurements')
        out[path.name]=dict(samples=len(seen),bare_raw=summary(list(seen.values()),
            ['adc0','adc6','batt_field_mV_unverified','charge_setting_mA','last_die_C']))
    return out

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('ce',type=Path)
    parser.add_argument('logs',nargs='*',type=Path)
    parser.add_argument('--rows',action='store_true')
    a=parser.parse_args()
    print(json.dumps(list(decode(a.ce.read_bytes())) if a.rows else compare(a.ce,a.logs),indent=2,sort_keys=True))

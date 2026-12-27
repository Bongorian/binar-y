"""Bracket H7800 raw samples with two separate CE sessions. No extrapolation."""
import argparse,json,struct
from pathlib import Path
from statistics import median
from power import current_ma

def ce(path):
    b=path.read_bytes()
    tag,stage,err,n,driver,thread,unreg=struct.unpack_from('<7I',b)
    if tag!=0x31525942 or any([stage,err,driver,thread,unreg]) or n<100 or len(b)!=4096+96*n:
        raise ValueError(f'{path}: incomplete trace')
    api=[struct.unpack_from('<32I',b,i*128) for i in range(1,13)]
    if any(r[1]!=56 or r[19]>1000 for r in api):raise ValueError('Missing CE temperature')
    hardware=list(struct.iter_unpack('<24I',b[4096:]))
    pulse=[r for r in hardware if r[2]&1023==0x107 and r[14]&1023==0x107 and r[3]&15==0]
    if not pulse:raise ValueError('No matching LRADC0 excitation observed')
    return dict(api_deciC=[r[19] for r in api],ac=sorted({r[8]&255 for r in api}),
                charging=sum(bool(r[8]&2048) for r in api),samples=n,active=len(pulse),
                charge_register=sorted({hex(r[16]) for r in hardware}),
                supply_register=sorted({hex(r[19]) for r in hardware}),
                setting_mA=sorted({current_ma(r[16]&63) for r in hardware}),
                disabled=sum(bool(r[16]&65536) for r in hardware),
                shared_mA=sorted({current_ma(r[19]>>12) for r in hardware}))

def bracket(before,after,logs):
    if before.samefile(after):raise ValueError('Two CE sessions required')
    first,last=ce(before),ce(after)
    rows=[json.loads(line) for log in logs for line in log.read_text().splitlines()]
    if len(rows)<5 or any(r['source_after'] or r['failed'] or not 9500<=r['pulse_us']<15000
           or not 1<r['sensor_raw']<4094 for r in rows):
        raise ValueError('Sensor acquisition failed')
    if any(a['seq']>=b['seq'] or a['host_s']>=b['host_s'] for a,b in zip(rows,rows[1:])):
        raise ValueError('Reordered or repeated readings')
    raw=[r['sensor_raw'] for r in rows]
    temp=first['api_deciC']+last['api_deciC']
    return dict(before=first,after=last,measurements=len(rows),
                raw_min_median_max=[min(raw),median(raw),max(raw)],
                ce_reference_range_C=[min(temp)/10,max(temp)/10],
                calibrated=False)
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for name in ('before','after'):p.add_argument(name,type=Path)
    p.add_argument('logs',nargs='+',type=Path)
    args=p.parse_args()
    print(json.dumps(bracket(args.before,args.after,args.logs),indent=2))

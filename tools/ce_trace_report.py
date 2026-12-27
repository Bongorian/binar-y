"""Summarize BYTRACE snapshots. Raw ADC values are not degrees or current."""
from collections import Counter
from pathlib import Path
from struct import unpack_from
import sys
def decode(path):
    data=Path(path).read_bytes()
    magic,stage,error,n,driver,thread,unreg=unpack_from('<7I',data)
    if magic!=0x31525942 or n>12000 or len(data)!=4096+96*n:raise ValueError('Invalid BYTRACE file')
    print(dict(stage=stage,error=error,samples=n,driver=driver,thread=thread,unregister=unreg))
    ce=[unpack_from('<32I',data,128+i*128) for i in range(12)]
    print('CE tick, duration, size, AC, temperature (0.1C), voltage (mV)')
    for v in ce:
        if v[1]:print(v[0],v[2]-v[0],v[1],v[8]&255,v[19],v[14])
    return [unpack_from('<24I',data,4096+96*i) for i in range(n)]
def report(rows):
    if not rows:return
    for i,name in [(2,'CTRL2'),(3,'CTRL4'),(4,'CTRL0'),(16,'CHARGE'),(17,'STS'),(19,'5VCTRL')]:
        print(name,Counter('%08X'%r[i] for r in rows).most_common(12))
    print('Virtual channel, physical mux, current config, raw codes')
    for j in range(8):
        bands={}
        for r in rows:
            if r[2:4]!=r[14:16]:continue
            key=(r[3]>>(4*j)&15,r[2]&1023)
            bands.setdefault(key,[]).append(r[6+j])
        for (phys,bias),v in bands.items():
            print(j,phys,hex(bias),len(v),Counter('%08X'%x for x in v).most_common(4))
if __name__=='__main__':report(decode(sys.argv[1]))

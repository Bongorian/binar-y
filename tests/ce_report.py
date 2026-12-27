"""CE logs preserve signs, lengths and raw sentinel values."""
from pathlib import Path
from struct import pack_into
import sys
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from ce_compare import decode
data=bytearray(26*128)
for i in range(26):
    pack_into('<5I',data,i*128,0x31435942,i,(0xfffffff0+i*1000)&0xffffffff,56 if i else 24,0)
    pack_into('<IiiiIi',data,i*128+56,3800,-25,2,100,0,225)
rows=list(decode(data))
assert 'temp_deciC' not in rows[0] and 'mA' not in rows[0]
assert rows[-1]['ms']==25000
assert all(r['mA']==-25 and r['temp_deciC']==225 and r['mV']==3800 for r in rows[1:])
for broken in [data[:-1],b'????'+data[4:]]:
    try:list(decode(broken))
    except ValueError:continue
    raise AssertionError('Invalid log accepted')
print('CE length, timer, signed report OK')

"""Dropped control transfer, re-enumeration, reboot, and trace validation."""
import io
from unittest.mock import patch
import diagnose
from trace import create
from diagnose import Link
rows=[BrokenPipeError(),dict(model=5,session=3,phase='DONE',logging=1),
      ConnectionResetError(),dict(model=5,session=3,phase='DONE',logging=1),
      dict(model=5,session=4)]
ring=create()
def status(dev):
    r=rows.pop(0)
    if isinstance(r,Exception):raise r
    return r
def packet(dev,cmd,index,length):
    assert cmd==0x53 and length==512
    return ring[index*512:(index+1)*512]
with patch.object(diagnose,'find_device',return_value='test'),patch('builtins.open',side_effect=lambda *a,**k:io.BytesIO()),patch.object(diagnose,'status',status),patch.object(diagnose,'packet',packet):
    link=Link('1-4.4')
    try:
        assert link.read(2)['session']==3
        assert link.read(dump=True)==ring and link.recoveries==1
        try:link.read()
        except RuntimeError:pass
        else:raise AssertionError('reboot not detected')
    finally:link.close()
print('USB read retry, dump and restart boundary OK')

"""Send only a local RAM_TRIAL build to an idle development device."""
import argparse, ctypes as ct, struct, zlib
from pathlib import Path
from diagnose import status
from perf import Control, packet, find_device, check

def transmit(dev,req,value=0,body=b''):
    buf=ct.create_string_buffer(body)
    ctl=Control(64,req,value&65535,value>>16,len(body),3000,ct.addressof(buf))
    ret=ct.CDLL(None,use_errno=True).ioctl(dev.fileno(),ct.c_ulong(0xc0005500|(ct.sizeof(ctl)<<16)),ct.byref(ctl))
    if ret<0:raise OSError(ct.get_errno(),'Transfer interrupted. Check the display before retrying')
    check(ret==len(body),'Incomplete transfer')

def upload(dev,image):
    check(512<len(image)<=524288 and not len(image)%4,'Unexpected image size')
    h=struct.unpack_from('<12I',image)
    check(h[:2]==(0xea00000a,0x31525942) and h[9:]==(0x016f2818,0x42000000,0x42000000+len(image)),'Use make trial')
    row=status(dev)
    check(row['trial'] and row['phase']=='DONE' and not row['playing'] and not row['output'],'Expected idle RAM_TRIAL device')
    def query():
        return struct.unpack('<16I',packet(dev,0x62,0,64))[:5]
    check(query()[0]==0x31525942 and not query()[3],'Cancel pending trial with BACK')
    data=image.ljust((len(image)+511)&~511,b'\0')
    for i in range(0,len(data),512):
        transmit(dev,0x60,i//512,data[i:i+512])
    check(query()[1:4]==(len(image),len(data),0),'Wrong receive count')
    for i in range(0,len(data),512):
        check(packet(dev,0x63,i//512,512)==data[i:i+512],'Readback mismatch')
    crc=zlib.crc32(image)
    transmit(dev,0x61,crc)
    check(query()[3:]==(1,crc),'Image not ready')
    return crc

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--port',required=True)
    p.add_argument('image',type=Path)
    args=p.parse_args()
    with open(find_device(args.port),'rb+',buffering=0) as dev:
        crc=upload(dev,args.image.read_bytes())
    print(f'RAM CRC {crc:08X}  /  Compare on the device. ENTER runs the trial, BACK cancels.')

#!/usr/bin/env python3
"""Private binar-y USB bench. Monitor only unless a command is specified."""
import argparse, json, struct, time
from pathlib import Path
from perf import find_device, packet
from trace import decode
import power
phases='OFF WAIT MUTE HP_INIT DMA DONE FAILED SD_ERROR'.split()
commands=['watch','run','mute','hp','dma','stop','synth','display','soak','listen','listen12','listen16','pads','live16','speaker','speaker10','speaker12','speaker14','speaker16','speaker17','speaker18','speaker16long']
fields=['magic phase device_us model playing row pass step output level periods dma_fault max_us gap_us frame_us pcm_peak',
        'magic storage bpm rows muted voices blocks late draws scan_us key_us ssp_ctrl ssp_mode ssp_status lcd logging',
        'magic version mode depth low_water render_us paint_us paint_count max_voices synth_us codec scan_peak frame_gap slow_frames scan_count retries']
def status(dev):
    v=struct.unpack('<104I',packet(dev,0x55,0,416))
    if any(v[i]!=0x31315942 for i in (0,16,32,48)) or v[99]!=0x31325942:
        raise ValueError('Unexpected diagnostic snapshot')
    row=dict(host_ns=time.time_ns(),session=v[96],run_id=v[97],trial=v[98])
    for i,names in enumerate(fields):
        row.update(zip(names.split(),v[i*16:i*16+16]))
    row.pop('magic')
    if row['version'] not in (22,23,24,25,26,27,28,29,31,32,33,34,35,36,37,38,39) or row['phase']>=len(phases):
        raise ValueError('Expected diagnostic version 22 through 29 or 31/32/33/34/35/36/37/38/39')
    row.update(zip('raw_pad held_pad edges chords largest ambiguous edge_us last_edge last_us scans5 fault5 mute_mask scans peak_scan pending'.split(),v[49:64]))
    if row['mode']==13:
        if row['version']>=36:
            extra=struct.unpack('<16I',packet(dev,0x52,8,64))
            row.update(zip('paint_events paint_drops paint_queue bridged'.split(),extra))
        if row['version']>=35:
            ui=struct.unpack('<16I',packet(dev,0x52,7,64))
            row.update(zip('ui_us fx_page instrument track sends send delay feedback drive comp bypass xy_mode active nav_count nav_key contacts'.split(),ui))
        row['hits']=v[64:80]
        row['scenes']=v[80:88]
        row.update(zip('scene_applied last_scene flips flip_mask touches tap bars off_bar'.split(),v[88:96]))
        row.update(zip('scene_pending scene_current scene_us scene_used'.split(),v[100:104]))
        packed=row['scene_used']
        row.update(scene_used=packed&255,touch_x=((packed>>8)&255)*854//256,
                   touch_y=(255-((packed>>16)&255))*480//256,
                   down=packed>>24&1,adc_fault=packed>>25&1,song=packed>>26&1,calibrated=packed>>27&1)
    if row['mode']==12:
        levels=struct.pack('<4I',*v[100:])
        row.update(low=levels[:7].hex(),high=levels[8:15].hex())
        row['hits'],row['samples']=v[64:80],v[80:96]
    row['phase']=phases[row['phase']]
    return row

class Link:
    """Reopen the same physical link for reads only. Never replay a command."""
    def __init__(self,port,with_power=False):
        self.with_power=with_power
        self.port=port
        self.dev=None
        self.identity=None
        self.recoveries=0
    def close(self):
        if self.dev is not None:self.dev.close()
        self.dev=None
    def read(self,wait=12,dump=False):
        deadline=time.monotonic()+wait
        while True:
            try:
                if self.dev is None:self.dev=open(find_device(self.port),'rb+',buffering=0)
                row=status(self.dev)
                ident=row['model'],row['session']
                if self.identity is not None and self.identity!=ident:
                    raise RuntimeError('Brain restarted or changed; capture closed')
                self.identity=ident
                row['retries_usb']=self.recoveries
                if self.with_power and not dump:
                    if row['version']<28:
                        raise RuntimeError('--power requires version 28 or later')
                    row['power']=power.snapshot(self.dev)
                    row['power'].update(power.details(self.dev))
                    if row['version']>=32:
                        row['power'].update(power.eco(self.dev))
                    if row['version']>=29:
                        row['power'].update(power.candidates(self.dev))
                if not dump:return row
                if row['phase'] not in ('DONE','FAILED') or not row['logging']:
                    raise RuntimeError('Log is not stable')
                data=b''.join(packet(self.dev,0x53,i,512) for i in range(32))
                if any('error' in x for x in decode(data)):raise ValueError('Invalid trace CRC')
                return data
            except (OSError,ValueError):
                self.close()
                if time.monotonic()>=deadline:raise
                if self.identity:self.recoveries+=1
                time.sleep(.2)

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('command',nargs='?',choices=commands,default='watch')
    p.add_argument('--port')
    p.add_argument('--power',action='store_true',help='append power, thermal and PWM telemetry (v28+), passive ADC0/6 (v29+)')
    p.add_argument('--seconds',type=int,default=15,choices=range(1,3601),metavar='1..3600')
    p.add_argument('--wait',type=int,default=0)
    p.add_argument('--dir',type=Path,default=Path('build/logs'))
    a=p.parse_args()
    a.dir.mkdir(exist_ok=True,parents=True)
    base=a.dir/str(time.time_ns())
    link=Link(a.port,a.power)
    try:
        first=link.read(a.wait)
        with base.with_suffix('.jsonl').open('x') as f:
            print(base,first,flush=True)
            print(json.dumps(first),file=f,flush=True)
            if a.command=='speaker16long' and first['version']<29:
                raise ValueError('speaker16long requires v29')
            if a.command.startswith('speaker') and first['version']<28:
                raise ValueError('speaker requires version 28 or later')
            if a.command=='live16' and first['version']<26:
                raise ValueError('live16 requires version 26 or later')
            if a.command!='watch':
                packet(link.dev,0x54,commands.index(a.command),0,64)
            end=time.monotonic()+max(a.seconds,25 if a.command in ('speaker','speaker12','speaker14','speaker16','speaker17','speaker18') else 175 if a.command=='pads' else 190 if a.command in ('soak','listen','listen12','listen16','live16','speaker10','speaker16long') else 0)
            r=first
            while time.monotonic()<end:
                time.sleep(.05 if a.command in ('pads','live16') else .25)
                r=link.read()
                print(json.dumps(r),file=f,flush=True)
                print(r['phase'],r['periods'],r['dma_fault'],r['max_us'],flush=True)
                if r['phase'] in ('DONE','FAILED','SD_ERROR') and a.command!='watch':break
            if r['logging'] and r['phase'] in ('DONE','FAILED'):
                data=link.read(dump=True)
                base.with_suffix('.bin').write_bytes(data)
                print(json.dumps(decode(data),indent=2))
    finally:
        link.close()
if __name__=='__main__':main()

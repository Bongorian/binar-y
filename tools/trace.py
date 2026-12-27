"""Read an SD diagnostic ring, or provision an unused file on the host."""
import argparse, json, struct, zlib
from pathlib import Path

events='EMPTY ARM BOOT MUTE_START MUTE_END HP_INIT HP_READY PLAY_START PLAY_END DONE FAULT LCD_TIMEOUT OUTPUT_START OUTPUT_END'.split()
fields='version model us storage bpm rows row pass step playing output level dma_fault periods max_us gap_us late draws frame_us pcm_peak ssp_ctrl ssp_mode ssp_status lcd result mode low_water render_us paint_us paint_count max_voices blocks synth_us codec scan_peak frame_gap slow_frames scan_count retries start_status logo_us ready_us scans5 fault5 pad_total pad_chords pad_largest pad_ambiguous edge_us pad_Q pad_W pad_E pad_R pad_T pad_Y pad_U pad_I pad_A pad_S pad_D pad_F pad_G pad_H pad_J pad_K scene1 scene2 scene3 scene4 scene5 scene6 scene7 scene8 scene_applied last_scene flips flip_mask touches tap bars off_bar scene_us'.split()
def create(arm=False):
    def sector(i):
        init=int(arm and not i)
        data=struct.pack('<8s4I',b'BYTRACE1',i,init,init,0).ljust(508,b'\0')
        return data+struct.pack('<I',zlib.crc32(data))
    return b''.join(map(sector,range(32)))

def decode(data):
    if len(data)!=16384:raise ValueError('TRACE.BIN size')
    rows=[]
    for i in range(32):
        b=data[i*512:(i+1)*512]
        magic,slot,seq,event,n=struct.unpack_from('<8s4I',b)
        if (magic!=b'BYTRACE1' or slot!=i or n>len(fields) or event>=len(events)
            or zlib.crc32(b[:508])!=int.from_bytes(b[508:],'little')):
            rows.append(dict(slot=i,error='invalid sector'))
        elif seq:
            row=dict(seq=seq,event=events[event])
            row.update(zip(fields,struct.unpack_from(f'<{n}I',b,24)))
            for k in ('ssp_ctrl','ssp_mode','ssp_status','lcd','codec'):
                if k in row:row[k]=f'{row[k]:08X}'
            rows.append(row)
    return sorted(rows,key=lambda r:r.get('seq',0))

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('path',type=Path)
    p.add_argument('--create',action='store_true')
    p.add_argument('--arm',action='store_true',help='one automatic muted test on first boot')
    a=p.parse_args()
    if a.create:
        with a.path.open('xb') as f:f.write(create(a.arm))
    elif a.arm:p.error('--arm requires --create')
    else:
        for r in decode(a.path.read_bytes()):print(json.dumps(r))

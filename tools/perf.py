#!/usr/bin/env python3
"""binar-y PERF v13. Offline SD analysis or read-only Linux USB telemetry."""
import argparse
import csv
import ctypes as ct
import html
import json
import os
from pathlib import Path
import struct
import time
import zlib

NAMES = 'BASIC POLY RASP BEND FOLD RUST SUB SYNC WIRE BITE KICK SNAR CLAP HAT ACID REES PLUK ZAP PCM MOD FX RHYTHM STRESS'.split()
MODES = 'LIVE BENCH SOAK CLOCK'.split()
STATES = 'IDLE RUN DONE STOP ERROR'.split()
LIMIT = 2902
METRIC = struct.Struct('<Q67I4x')
WINDOW = struct.Struct('<10I')
HEADER = struct.Struct('<Q14I')
FIELDS = 'elapsed model mode state stage fault overflow draws keys key scan windows full link segments'.split()
COLS = 'ms stage count total_us peak_us gap_us voices draws key_us scan_us'.split()

def check(ok, message='計測データが不正です'):
    if not ok:
        raise ValueError(message)

def metric(data, pos):
    total, n, peak, gap, voices, warn, hot, late, *bins = METRIC.unpack_from(data, pos)
    check(sum(bins)==n and voices<=8 and late<=hot<=warn<=n and total<=peak*n)
    left = n-n//100
    for i, count in enumerate(bins):
        left -= count
        if left<=0:
            break
    return dict(count=n,avg=round(total/max(n,1),1),peak=peak,gap=gap,voices=voices,
                p99=min(peak,i*50+49) if i<59 else peak,warn=warn,hot=hot,late=late,bins=bins)

def valid(data, index):
    h,b = data[:512], data[512:]
    sig,slot,seq,crc = struct.unpack_from('<8sIII',h)
    if (sig==b'BYPERF13' and slot==index and zlib.crc32(h[:508])==int.from_bytes(h[508:],'little')
        and zlib.crc32(b)==crc):
        return seq,b

def decode(data, previous=False):
    check(len(data) in (65536,131072),'PERF.BIN のサイズが不正です')
    entries = []
    damaged = False
    for i in range(len(data)//65536):
        item = valid(data[i*65536:(i+1)*65536],i)
        if not item: damaged=True
        if item and any(item[1]):
            entries.append(item)
    check(entries,'有効な記録がありません。停止後に決定で保存してください')
    if len(entries)==2 and 0<(entries[1][0]-entries[0][0])%2**32<2**31:
        entries.reverse()
    check(not previous or len(entries)>1,'前回の有効なログがありません')
    seq,b = entries[int(previous)]
    r = dict(zip(FIELDS,HEADER.unpack_from(b)))
    check(r['model'] in (4,5) and r['stage']<23 and r['state'] in (2,3,4)
          and r['mode']<4 and r['windows']<=1441)
    r.update(mode=MODES[r['mode']],state=STATES[r['state']],seq=seq)
    r['damaged']=damaged
    r['summary']=metric(b,HEADER.size)
    r['cases']={}
    for i,name in enumerate(NAMES):
        m=metric(b,HEADER.size+(1+i)*METRIC.size)
        if m['count']:
            r['cases'][name if r['mode'] in ('BENCH','SOAK') else r['mode']]=m
    trend=[]
    last=0
    for i in range(r['windows']):
        p=dict(zip(COLS,WINDOW.unpack_from(b,HEADER.size+24*METRIC.size+i*WINDOW.size)))
        check(p['stage']<23 and p['ms']>=last and p['count']>0 and p['voices']<=8)
        dt=p['ms']-last
        last=p['ms']
        p.update(stage=NAMES[p['stage']] if r['mode'] in ('BENCH','SOAK') else r['mode'],
                 avg_us=round(p['total_us']/p['count'],1),fps=round(1000*p['draws']/max(dt,1),1))
        trend.append(p)
    r['trend']=trend
    m=r['summary']
    check(sum(c['count'] for c in r['cases'].values())==m['count'])
    check(r['full'] or sum(p['count'] for p in trend)==m['count'])
    tail=HEADER.size+24*METRIC.size+1441*WINDOW.size
    r['uptime'],=struct.unpack_from('<Q',b,tail)
    r['poly']=[]
    for i in range(9):
        total,n,peak=struct.unpack_from('<QII',b,tail+8+16*i)
        check(total<=n*peak)
        if n: r['poly'].append(dict(voices=i,count=n,avg=round(total/n,1),peak=peak))
    check(sum(p['count'] for p in r['poly'])==m['count'])
    r['hz']=None
    if r['mode']=='CLOCK' and r['elapsed']>=1000000 and not r['fault'] and r['segments']==1:
        r['hz']=(m['count']-1)*128e6/r['elapsed']
    return r

def rate(hz):
    return f'{hz:.3f} Hz   {120*hz/44100:.5f} BPM   {(hz/44100-1)*1e6:+.1f} ppm'

def summary(r):
    s=r['summary']
    msg=(f"SH{r['model']} / {r['mode']} / {r['state']} / {r['elapsed']/1e6:.2f}s / #{r['seq']}  "
         f"AVG {s['avg']}  P99 ≤ {s['p99']}  MAX {s['peak']} µs  "
         f"LATE {s['late']}  FAULT {r['fault']}  MIDI OV {r['overflow']}")
    if r['full']: msg+='  時系列上限'
    if r['damaged']: msg+='  片面の破損を検出。有効な世代を使用'
    if r['hz']: msg+='  本体時計基準 '+rate(r['hz'])
    return msg

# Linux usbfs. 1209:0002 is a private test ID, not a globally unique product.
# Match product and firmware in sysfs before sending even a read-only request.
class Control(ct.Structure):
    _fields_=[('type',ct.c_uint8),('request',ct.c_uint8),('value',ct.c_uint16),
              ('index',ct.c_uint16),('length',ct.c_uint16),('timeout',ct.c_uint32),('data',ct.c_void_p)]

def find_device(port):
    found=[]
    for d in Path('/sys/bus/usb/devices').glob('*'):
        if port and port!=d.name: continue
        try:
            def read(key): return (d/key).read_text().strip()
            if [read(k) for k in ('idVendor','idProduct','bcdDevice','product')]==['1209','0002','0d00','binar-y PERF']:
                found.append((d.name,f"/dev/bus/usb/{int(read('busnum')):03}/{int(read('devnum')):03}"))
        except FileNotFoundError:
            pass
    check(found,'USB LINK が見つかりません。PERF で X を押し、データケーブルを確認してください')
    check(len(found)==1,'--port で選択してください  '+' '.join(x for x,_ in found))
    return found[0][1]

def packet(dev,req,value,n,direction=192):
    buf=ct.create_string_buffer(n)
    ctl=Control(direction,req,value,0,n,1500,ct.addressof(buf))
    ioctl=ct.CDLL(None,use_errno=True).ioctl
    ret=ioctl(dev.fileno(),ct.c_ulong(0xc0005500|(ct.sizeof(ctl)<<16)),ct.byref(ctl))
    if ret<0: raise OSError(ct.get_errno(),os.strerror(ct.get_errno()))
    check(ret==n,'USB 転送が途中で終了しました')
    return buf.raw

def status(dev):
    a=time.monotonic_ns()
    v=struct.unpack('<16I',packet(dev,0x50,0,64))
    b=time.monotonic_ns()
    check(v[0]==0x31505942 and v[3]<4 and v[4]<5 and v[5]<23,'USB 応答が不正です')
    return v,(a+b)/2e9,(b-a)/1e6

def download(dev):
    v,_,_=status(dev)
    check(v[4]>=2,'計測を停止してから読み出してください')
    data=b''.join(packet(dev,0x51,i,512) for i in range(128))
    check(v[1]==status(dev)[0][1] and decode(data)['seq']==v[1],'測定が切り替わりました')
    return data

def fit(points):
    # Reject slow queries (redraw and scheduler stalls), regress DMA progress
    # against Jetson monotonic time. Count is quantized in blocks of 128.
    check(len(points)>=12 and all(0<=rtt<=10000 and t>=0 and k>=0 for t,k,rtt in points)
          and all(a[0]<b[0] and a[1]<=b[1] for a,b in zip(points,points[1:]))
          and points[-1][1]>points[0][1],'CLOCK 観測データが不正です')
    limit=sorted(p[2] for p in points)[len(points)//2]+0.5
    kept=[p for p in points if p[2]<=limit]
    check(len(kept)>=12 and kept[-1][0]-kept[0][0]>=10,'CLOCK の有効な観測が短すぎます')
    x=sum(p[0] for p in kept)/len(kept)
    y=sum(p[1] for p in kept)/len(kept)
    slope=sum((t-x)*(k-y) for t,k,_ in kept)/sum((t-x)**2 for t,_,_ in kept)
    return 128*slope,len(kept),limit

def watch(dev,seconds,base):
    start=time.monotonic()
    points=[]
    first=None
    while True:
        v,t,rtt=status(dev)
        _,run,model,mode,state,stage,count,peak,gap,fault,ov,fps,voices,last,now,segments=v
        print(f'{t-start:6.1f}s SH{model} {MODES[mode]} {STATES[state]} '
              f'{NAMES[stage] if mode in (1,2) else ""} {count} blocks  MAX {peak}  GAP {gap}  '
              f'FAULT {fault}  OV {ov}  FPS {fps}  VOICES {voices}  RTT {rtt:.2f}ms',flush=True)
        if state!=1: break
        if first is None: first=run
        check(first==run,'測定が切り替わりました')
        if mode==3 and count and segments==1 and not fault:
            # Backdate to last observed DMA completion using the short device-side interval.
            points.append((t-((now-last)&0xffffffff)/1e6,count,rtt))
        if time.monotonic()-start>=seconds: break
        time.sleep(.25)
    if points and not fault and points[-1][0]-points[0][0]>=11:
        hz,n,limit=fit(points)
        base.parent.mkdir(exist_ok=True,parents=True)
        path=Path(str(base)+'-clock.csv')
        with path.open('w',newline='') as f:
            out=csv.writer(f)
            out.writerow(['jetson_s','blocks','rtt_ms'])
            out.writerows(points)
        print(f'Jetson 基準の推定値  {rate(hz)}  n={n}  RTT ≤ {limit:.2f} ms  {path}')

def from_clock(path):
    with path.open(newline='') as f:
        rows=csv.reader(f)
        check(next(rows,None)==['jetson_s','blocks','rtt_ms'],'CLOCK の観測 CSV を選んでください')
        samples=[(float(t),int(k),float(rtt)) for t,k,rtt in rows]
    check(len(samples)>=12,'観測点が不足しています')
    return fit(samples)[0]

def export(r,base,demo=False):
    base.parent.mkdir(exist_ok=True,parents=True)
    for key,suffix,fields in [('trend','.csv',COLS+['avg_us','fps']),
                               ('poly','-voices.csv','voices count avg peak'.split()),
                               ('cases','-cases.csv','stage count avg p99 peak gap voices warn hot late'.split())]:
        with Path(str(base)+suffix).open('w',newline='') as f:
            out=csv.DictWriter(f,fields,extrasaction='ignore')
            out.writeheader()
            out.writerows(r[key] if key!='cases' else [dict(stage=k,**v) for k,v in r[key].items()])
    text=PAGE.replace('@TITLE@',html.escape(summary(r))).replace('@KIND@',
        'SIMULATION / 模擬データ・実測値ではありません' if demo else 'binar-y / PERF')
    Path(str(base)+'.html').write_text(text.replace('@DATA@',json.dumps(r)),encoding='utf-8')

PAGE="""<!doctype html><html lang="ja"><meta charset="utf-8"><meta name="viewport" content="width=device-width">
<title>binar-y / performance</title><style>
body{background:#111412;color:#fffdf2;font:16px system-ui;margin:4vw auto;padding:0 4vw;max-width:1080px}
h1,button,select{font:600 16px monospace;color:#ff734c;background:none;border:0}
h2{font-size:1.1em;letter-spacing:.04em}p{line-height:1.7;color:#c4cec7}select{background:#202522;padding:8px}
table{width:100%;border-collapse:collapse;text-align:right;font:15px monospace}td,th{padding:8px;border-bottom:1px solid #353b37}
th:first-child,td:first-child{text-align:left}th{color:#b1b8b2}tr:hover{background:#303933}
div{overflow:auto}svg{width:100%;height:180px}output{display:block;min-height:3em;color:#ff9866;font:14px monospace}
</style><h1>@KIND@</h1><p>@TITLE@</p>
<h2>時間推移　<select id="field"><option value="peak_us">MAX µs</option><option value="avg_us">AVG µs</option>
<option value="gap_us">GAP µs</option><option value="voices">VOICES</option><option value="fps">FPS</option>
<option value="key_us">KEY µs</option><option value="scan_us">SCAN µs</option></select></h2>
<svg id="trace"></svg><output id="detail"></output>
<h2>処理時間の分布　<select id="source"><option>ALL</option></select></h2>
<svg id="hist"></svg><output id="range"></output>
<h2>負荷別の集計</h2><div><table id="tab"><tr><th>TEST</th><th>BLOCKS</th><th>AVG</th><th>P99 ≤</th>
<th>MAX</th><th>GAP</th><th>VOICES</th><th>≥70%</th><th>≥85%</th><th>LATE</th></tr></table></div>
<h2>同時発音数別の負荷</h2><table id="poly"><tr><th>VOICES</th><th>BLOCKS</th><th>AVG</th><th>MAX</th></tr></table>
<p id="foot"></p><p>処理時間は µs 単位。横軸は上が計測開始からの経過、下が 50 µs 刻みの分布。
朱色の線は 2,902 µs の目安。棒に触れると値を表示。GAP は補充開始間隔。KEY は最初の検出から確定まで。</p>
<script>
const r=@DATA@, el=id=>document.getElementById(id), tests={ALL:r.summary,...r.cases};
for(const [k,s] of Object.entries(tests)){
 if(k!='ALL')el('source').add(new Option(k,k));
 const row=el('tab').insertRow();
 for(const v of [k,s.count,s.avg,s.p99,s.peak,s.gap,s.voices,s.warn,s.hot,s.late])row.insertCell().textContent=v;
 if(s.hot)row.style.color='#ff916e';
}
for(const p of r.poly){
 const row=el('poly').insertRow();
 for(const v of [p.voices,p.count,p.avg,p.peak])row.insertCell().textContent=v;
}
function bars(id,data,limit,out,describe){
 const svg=el(id), w=svg.clientWidth,h=155,step=w/data.length,scale=h/Math.max(1,...data,limit);
 svg.innerHTML=data.map((v,i)=>'<rect x="'+i*step+'" y="'+(h-scale*v)+'" width="'+Math.max(.25,step*.93)+'" height="'+(scale*v)+'" fill="'+(limit&&v>=limit*.85?'#ff643f':'#d9dfd7')+'"/>').join('')+
 (limit?'<path stroke="#ff643f" d="M0 '+(h-limit*scale)+' H'+w+'"/>':'');
 function show(i){el(out).textContent=data.length?describe(i):'データなし'}
 svg.onpointermove=e=>show(Math.max(0,Math.min(data.length-1,Math.floor((e.clientX-svg.getBoundingClientRect().left)/step))));
 show(data.indexOf(Math.max(...data)));
}
function draw(){
 const field=el('field').value, vals=tests[el('source').value].bins;
 bars('trace',r.trend.map(x=>x[field]),['avg_us','peak_us'].includes(field)?2902:0,'detail',i=>{
 const x=r.trend[i];return (i?r.trend[i-1].ms/1000:0)+' – '+x.ms/1000+' s  /  '+x.stage+'   '+field+' = '+x[field]+'   ('+x.count+' blocks)'});
 bars('hist',vals,0,'range',i=>(i==59?'≥ 2950':i*50+' – '+(i*50+49))+' µs   /   '+vals[i]+' blocks');
}
el('foot').textContent='KEY '+r.keys+' 回　最大 '+r.key+' µs　SCAN 最大 '+r.scan+' µs　描画 '+r.draws+' 回　USB 開始時 '+['OFF','WAIT','LINK'][r.link]+(r.full?'　時系列は先頭 1441 区間のみ':'');
el('foot').textContent+='　起動から '+(r.uptime/1e6).toFixed(1)+' 秒';
el('field').onchange=el('source').onchange=window.onresize=draw;draw();
</script></html>"""

def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('files',nargs='*',type=Path)
    ap.add_argument('--previous',action='store_true')
    ap.add_argument('--usb',action='store_true',help='read a stopped snapshot over USB')
    ap.add_argument('--watch',type=int,metavar='SECONDS',help='observe a running USB test')
    ap.add_argument('--port',help='sysfs port when two Brains are attached')
    ap.add_argument('-o','--output',default='build/perf-report',help='report filename prefix')
    opt=ap.parse_args()
    if opt.usb or opt.watch is not None:
        check(not opt.files and not opt.previous,'USB と SD の解析は別々に実行してください')
        with open(find_device(opt.port),'rb+',buffering=0) as dev:
            if opt.watch is not None:
                check(1<=opt.watch<=7200,'1〜7200 秒で指定してください')
                watch(dev,opt.watch,Path(opt.output))
                return
            data=download(dev)
        base=Path(opt.output)
        base.parent.mkdir(exist_ok=True,parents=True)
        Path(str(base)+'-usb.bin').write_bytes(data)
        results=[decode(data)]
    else:
        check(1<=len(opt.files)<=2,'PERF.BIN を1つか2つ指定してください')
        if all(p.suffix.lower()=='.csv' for p in opt.files):
            freqs=[from_clock(p) for p in opt.files]
            for path,hz in zip(opt.files,freqs): print(path,rate(hz))
            if len(freqs)==2:
                drift=freqs[1]/freqs[0]-1
                print(f'Jetson 基準の推定差 B/A {drift*1e6:+.1f} ppm   10分換算 {600000*drift:+.1f} ms')
            return
        results=[decode(p.read_bytes(),opt.previous) for p in opt.files]
    for i,r in enumerate(results):
        prefix=opt.output+('' if not i else '-2')
        print(summary(r))
        export(r,Path(prefix))
        print(prefix+'.html',prefix+'.csv',prefix+'-cases.csv',prefix+'-voices.csv')
    if len(results)==2 and all(r['hz'] for r in results):
        drift=results[1]['hz']/results[0]['hz']-1
        print(f'本体内の比率差 B/A {drift*1e6:+.1f} ppm   10分換算 {600000*drift:+.1f} ms（各本体の時計基準）')

if __name__=='__main__':
    try: main()
    except (ValueError,OSError) as exc: raise SystemExit(str(exc)) from None

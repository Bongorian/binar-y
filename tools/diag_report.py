"""Summarize Jetson USB captures without conflating manual stops and completion."""
import argparse
import csv
import json
from pathlib import Path
import sys
from trace import decode


def summarize(path):
    rows = [json.loads(line) for line in path.read_text().splitlines() if line.endswith('}')]
    if not rows:
        raise ValueError(f'Empty capture {path}')
    end = rows[-1]
    mode = end['mode']
    live = [r for r in rows if r['phase'] == 'DMA' and r['mode'] == mode and r['playing']]
    events = []
    ring = path.with_suffix('.bin')
    if ring.exists():
        events = decode(ring.read_bytes())
    event = events[-1].get('event') if events else ''
    state = end['phase']
    if state == 'DONE':
        state = 'STOPPED' if event == 'OUTPUT_END' else 'UNVERIFIED'
        if event == 'DONE' and len(events)>1 and events[-2].get('mode') == mode:
            if events[-2].get('event') in ('PLAY_END','MUTE_END','HP_READY'):
                state = 'COMPLETED'
    # Only count adjacent samples of the playing transport, never its reset on stop.
    loops = sum(a['row'] == a['rows'] and b['row'] == 1 and a['rows']>1
                for a,b in zip(live,live[1:]))
    blocks = end['blocks']
    return dict(capture=path.stem, version=end['version'], mode=mode, state=state,
                hp=end['level'], codec=f"{end.get('codec',0):08X}",
                rows_seen=len({r['row'] for r in live}), loops=loops,
                audio_s=round(blocks*128/44100,3), periods=end['periods'], blocks=blocks,
                mean_us=round(end['synth_us']/blocks,1) if blocks else '',
                peak_us=end['max_us'], late=end['late'], depth=end['depth'],
                low_water=end['low_water'], max_voices=end['max_voices'],
                paint_ms=round(end['paint_us']/1000,2), paints=end['paint_count'],
                pcm_peak=end['pcm_peak'], dma_fault=end['dma_fault'],
                draw_peak_us=end['frame_us'], gap_peak_us=end.get('frame_gap',''),
                gaps_over_50ms=end.get('slow_frames',''), scan_peak_us=end.get('scan_peak',''),
                scans=end.get('scan_count',''), start_retries=end.get('retries',''))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('captures',nargs='+',type=Path)
    writer = None
    for path in parser.parse_args().captures:
        result = summarize(path)
        if writer is None:
            writer = csv.DictWriter(sys.stdout,fieldnames=result)
            writer.writeheader()
        writer.writerow(result)

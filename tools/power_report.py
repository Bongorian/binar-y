"""Summarize a v28+ USB performance log without inferring charge from voltage."""
import argparse
import json
from statistics import median


def summarize(rows):
    play = [r for r in rows if r['phase']=='DMA']
    if not play:
        raise ValueError('No DMA records')
    power = [r.get('power', r) for r in play]
    t = [p['host_s'] for p in power]
    if any(a>b for a,b in zip(t,t[1:])) or any(
            a['samples']>b['samples'] for a,b in zip(power,power[1:])):
        raise ValueError('Out-of-order samples or device restart')
    v = [p['batt_field_mV_unverified'] for p in power]
    window = min(15,(t[-1]-t[0])/3)
    extra = {}
    if len(power)>1 and all('eco_us' in r for r in power):
        def deltas(field):
            return sum((b[field]-a[field])&0xffffffff for a,b in zip(power,power[1:]))
        span=deltas('eco_us')
        if not span:raise ValueError('No device time elapsed')
        extra.update(rest_fraction_percent=round(100*deltas('rest_us')/span,2),
                     rest_count=deltas('rests'),max_rest_us_since_boot=power[-1]['rest_max'],
                     eco_states=sorted({r['eco_state'] for r in power}),
                     charge_flow_observed=sum(r['state']=='watch' and r['chrgsts'] and
                          not r['pwd_battchrg'] and not r['droop'] and r['vbusvalid'] for r in power))
    if all('ext_seq' in r for r in power):
        fresh = {r['ext_seq']: r for r in power
                 if r['ext_seq'] and r['ext_age_us'] < 2000000}
        extra.update(passive_samples=len(fresh), passive_failures_since_boot=power[-1]['ext_failed'],
                     initial_ctrl2=power[0]['initial_ctrl2'])
        if fresh:
            for name in ('adc0','adc6'):
                raw = [r[name] for r in fresh.values()]
                extra[name+'_raw_min_median_max'] = [min(raw),median(raw),max(raw)]
    by_pwm = {}
    for width in sorted({r['width'] for r in power}):
        codes = [r['batt_field_mV_unverified'] for r in power if r['width']==width]
        by_pwm[width] = dict(polls=len(codes), min_mV=min(codes), median_mV=median(codes),
                             max_mV=max(codes))
    return dict(**extra, field_by_pwm_unverified=by_pwm, observed_seconds=round(t[-1]-t[0],2), polls=len(play),
                ended=rows[-1]['phase'], max_voices=max(r['max_voices'] for r in play),
                dma_fault=max(r['dma_fault'] for r in rows),
                late=max(r['late'] for r in rows), max_us=max(r['max_us'] for r in play),
                die_C_max_polled=max((p['last_die_C'] for p in power if p['last_die_C'] is not None), default=None),
                die_C_peak_since_boot=power[-1]['peak_die_C'],
                sensor_errors_since_boot=power[-1]['sensor_errors'],
                observed_states=sorted({p['state'] for p in power}),
                vbus_drops=sum(not p['vbusvalid'] or p['droop'] for p in power),
                below_stop_threshold_polls=sum(not p['chrgsts'] for p in power),
                worst_poll_gap_s=round(max((b-a for a,b in zip(t,t[1:])),default=0),3),
                stop_threshold_mA=sorted({p['stop_threshold_mA'] for p in power}),
                charge_setting_mA=sorted({p['charge_setting_mA'] for p in power}),
                shared_limit_mA=sorted({p['shared_limit_mA'] for p in power}),
                pwm_widths=sorted({p['width'] for p in power}),
                median_window_s=round(window,2),
                start_field_mV_unverified=median(x for x,y in zip(v,t) if y<=t[0]+window),
                end_field_mV_unverified=median(x for x,y in zip(v,t) if y>=t[-1]-window),
                min_field_mV_unverified=min(v), max_field_mV_unverified=max(v))


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('jsonl',type=argparse.FileType())
    args=parser.parse_args()
    print(json.dumps(summarize([json.loads(line) for line in args.jsonl]),indent=2))

"""Repeated USB polls must not weight the ADC readings twice."""
from pathlib import Path
import sys
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from power_report import summarize

def row(n):
    return dict(phase='DMA',max_voices=8,dma_fault=0,late=0,max_us=1000,
                power=dict(host_s=n,samples=n,last_die_C=45,peak_die_C=46,
                           sensor_errors=0,state='watch',vbusvalid=True,droop=False,
                           chrgsts=True,charge_setting_mA=100,stop_threshold_mA=50,
                           shared_limit_mA=480,width=255 if n<2 else 127,
                           batt_field_mV_unverified=3840+8*n,ext_seq=n//2,
                           ext_age_us=100,initial_ctrl2='0x0',ext_failed=0,
                           adc0=n//2,adc6=60+n//2))
rows=[row(n) for n in range(5)]
s=summarize(rows)
assert s['passive_samples']==2 and s['adc6_raw_min_median_max']==[61,61.5,62]
assert s['field_by_pwm_unverified'][127]['median_mV']==3864
assert s['start_field_mV_unverified']==3844 and s['end_field_mV_unverified']==3868
rows[-1]['power']['samples']=1
try:
    summarize(rows)
except ValueError:
    pass
else:
    raise AssertionError('reset not detected')
print('ADC sampling, voltage windows and reset detection OK')
rows=[row(n) for n in range(5)]
for n,r in enumerate(rows):
    r['power'].update(eco_us=(0xfffffff0+100*n)&0xffffffff,
                      rest_us=(0xfffffff0+50*n)&0xffffffff,
                      eco_state=1,rest_max=250,rests=n,
                      pwd_battchrg=n==3)
s=summarize(rows)
assert s['charge_flow_observed']==4 and s['rest_fraction_percent']==50 and s['rest_count']==4
print('ECO time wrap and charger status OK')

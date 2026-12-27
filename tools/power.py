"""Read-only i.MX28 power snapshots over binar-y's diagnostic USB endpoint."""
import argparse
import json
import struct
import time
from perf import find_device, packet


def current_ma(field):
    return sum(ma for bit, ma in enumerate((10, 20, 50, 100, 200, 400))
               if field & (1 << bit))


def snapshot(dev):
    data = struct.unpack('<16I', packet(dev, 0x56, 0, 64))
    if data[0] != 0x31575042:
        raise ValueError('Unexpected power packet')
    _, timer, sts, batt, charge, *_ = data
    names = ('sts', 'battmonitor', 'charge', '5vctrl', 'dcdc4p2', 'lradc_conversion')
    thermal = {}
    if data[8] == 0x32575042:
        states = ('idle','watch','external_stop','current_low','usb_loss','hot',
                  'sensor_error','timeout','voltage_limit','bad_config','write_failed')
        def deg(word):
            return (word if word < 2**31 else word-2**32)/1000 if data[12] else None
        thermal = dict(state=states[data[9]], last_die_C=deg(data[10]), peak_die_C=deg(data[11]),
                       samples=data[12], sensor_errors=data[13], monitored_s=data[14],
                       ch8=data[15]&65535, ch9=data[15]>>16)
    return dict(**thermal, host_s=time.time(), device_us=timer,
                registers={k: f'{v:08X}' for k, v in zip(names, data[2:8])},
                vbusvalid=bool(sts & 2), droop=bool(sts & 16),
                vdd5v_gt_vddio=bool(sts & 32), chrgsts=bool(sts & 2048),
                pwd_battchrg=bool(charge & 65536), current_bits=charge & 63,
                charge_setting_mA=current_ma(charge),
                stop_threshold_mA=current_ma((charge >> 8) & 15),
                shared_limit_mA=current_ma(data[5] >> 12),
                batt_field_mV_unverified=((batt >> 16) & 1023) * 8)


def details(dev):
    data = struct.unpack('<16I',packet(dev, 0x58, 0, 64))
    if data[0] != 0x31504d41:
        raise ValueError('Unexpected ADC packet')
    return dict(pwm_ctrl=hex(data[1]), width=data[2]>>16, period=data[3]&65535,
                adc_mux=hex(data[4]), thresholds=[hex(i) for i in data[5:7]],
                delays=[hex(i) for i in data[7:11]], codec=hex(data[11]),
                last_spk_map1_84=data[12]>>8, last_spk_avol=data[12]&255)


def eco(dev):
    v=struct.unpack('<16I',packet(dev,0x5b,0,64))
    if v[0]!=0x314f4345:raise ValueError('Expected v32 ECO')
    return dict(eco_state=v[1],rests=v[2],rest_us=v[3],rest_max=v[4],
                wake_regs=[hex(x) for x in v[5:12]],eco_us=v[12],raw_irq=[hex(x) for x in (v[13],v[11],v[14],v[15])])


def candidates(dev):
    """Request a passive sample for the next gap, read the previous result."""
    d = struct.unpack('<16I', packet(dev, 0x59, 0, 64))
    if d[0] != 0x31434441:
        raise ValueError('Expected v29 ADC telemetry')
    return dict(ext_seq=d[1], adc0=d[2]&4095 if d[1] else None,
                adc6=d[2]>>16 if d[1] else None, ext_failed=d[3],
                ctrl2=hex(d[4]), adc_status=hex(d[5]), initial_ctrl2=hex(d[6]),
                ext_age_us=((d[8]-d[7])&0xffffffff) if d[1] else None)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--port')
    parser.add_argument('--eco',action='store_true')
    parser.add_argument('--candidates', action='store_true', help='v29 passive LRADC0/6, use --count 3 or more')
    parser.add_argument('--details', action='store_true')
    parser.add_argument('--count', type=int, default=1)
    opt = parser.parse_args()
    if not 1 <= opt.count <= 3600:
        parser.error('count must be 1..3600')
    try:
        with open(find_device(opt.port), 'rb+', buffering=0) as dev:
            for i in range(opt.count):
                if i:
                    time.sleep(1)
                row = snapshot(dev)
                if opt.details:
                    row.update(details(dev))
                if opt.eco:row.update(eco(dev))
                if opt.candidates:
                    row.update(candidates(dev))
                print(json.dumps(row), flush=True)
    except (ValueError, OSError) as exc:
        parser.exit(1, f'USB (v27 LOG DONE): {exc}\n')

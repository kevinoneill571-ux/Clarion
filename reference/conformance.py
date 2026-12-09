"""Run the reference model through every test in both BBE calibration procedures and
the published specifications.  Prints measured vs. manual figure and PASS/FAIL.

Run: python3 -I reference/conformance.py [samplerate]
"""
import math
import os
import sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from model import Processor, DEFAULTS, MODEL_822, MODEL_462  # noqa: E402
from constants import dbu_to_peak, REF_DBU_AT_FS  # noqa: E402

FS = float(sys.argv[1]) if len(sys.argv) > 1 else 48000.0


def run_tone(params, freq, dbu, secs=0.8, meas=0.25):
    p = dict(DEFAULTS); p.update(params); p['link'] = 1
    pr = Processor(FS, nch=1)
    pr.start(p)
    n = int(secs * FS); m0 = n - int(meas * FS)
    a = dbu_to_peak(dbu)
    acc = 0.0; cnt = 0
    w = 2 * math.pi * freq / FS
    for i in range(n):
        y = pr.tick([a * math.sin(w * i)])[0]
        if i >= m0:
            acc += y * y; cnt += 1
    rms = math.sqrt(acc / cnt)
    out_dbu = REF_DBU_AT_FS + 20 * math.log10(rms * math.sqrt(2)) if rms > 0 else -999
    ch = pr.ch[0]
    tp1 = ch.e822.tp1 if pr.model == MODEL_822 else ch.e462.tp1
    return out_dbu, tp1, pr.leds()[0]


rows = []


def check(name, got, want, tol, unit='dBu'):
    ok = abs(got - want) <= tol
    rows.append((name, got, want, tol, unit, ok))


m822 = {'model': 0}
m462 = {'model': 1}
# ---------------- 822 calibration procedure
min822 = dict(m822, def822A=0.0, lo822A=0.5)
check('822 unity 500 Hz (def min)', run_tone(min822, 500, -10)[0], -11.0, 0.27)   # 0.218 V +/-30 mV
check('822 unity 5 kHz (def min)', run_tone(min822, 5000, -10)[0], -11.0, 0.27)
check('822 lo contour centre 50 Hz', run_tone(min822, 50, -10)[0], -11.0, 1.0)
check('822 lo contour min 50 Hz', run_tone(dict(min822, lo822A=0.0), 50, -10)[0], -25.0, 1.0)
check('822 lo contour max 50 Hz', run_tone(dict(min822, lo822A=1.0), 50, -10)[0], -4.0, 1.0)
check('822 TP1 5 kHz -10 dBu', run_tone(min822, 5000, -10)[1], -0.150, 0.025, 'V')
check('822 TP1 500 Hz -10 dBu', run_tone(min822, 500, -10)[1], 0.425, 0.025, 'V')
check('822 TP1 no signal', run_tone(min822, 500, -200)[1], 0.0, 0.025, 'V')
led = run_tone(min822, 500, 24.0, secs=0.3)[2]
check('822 CLIP LED on at +24 dBu', 1.0 if led & 32 else 0.0, 1.0, 0, 'bool')
led = run_tone(min822, 500, 23.0, secs=0.3)[2]
check('822 CLIP LED off at +23 dBu', 1.0 if led & 32 else 0.0, 0.0, 0, 'bool')
check('822 bypass passes input', run_tone(dict(min822, in822A=0, def822A=1.0, lo822A=1.0), 500, -10)[0], -10.0, 0.01)
check('822 THD-free level: 1 kHz +4 dBu (def min)', run_tone(min822, 1000, 4)[0], 3.0, 0.3)
# ---------------- 462 calibration procedure
min462 = dict(m462, proc462A=0.0, lo462A=0.5)
check('462 unity 5 kHz (proc min)', run_tone(min462, 5000, -10)[0], -10.5, 0.1)
check('462 unity 500 Hz (proc min)', run_tone(min462, 500, -10)[0], -10.5, 0.5)
check('462 lo contour max 50 Hz', run_tone(dict(min462, lo462A=1.0), 50, -10)[0], 1.0, 1.0)
check('462 lo contour min 50 Hz', run_tone(dict(min462, lo462A=0.0), 50, -10)[0], -22.5, 1.0)
check('462 lo contour centre 50 Hz', run_tone(min462, 50, -10)[0], -8.5, 1.0)
check('462 TP1 500 Hz -10 dBu', run_tone(min462, 500, -10)[1], -1.700, 0.050, 'V')
check('462 TP1 500 Hz -35 dBu', run_tone(min462, 500, -35)[1], -0.675, 0.050, 'V')
check('462 TP1 no signal', run_tone(min462, 500, -200)[1], 0.0, 0.025, 'V')
check('462 max process 5 kHz -10 dBu', run_tone(dict(min462, proc462A=1.0), 5000, -10)[0], 1.0, 1.0)
check('462 bypass 500 Hz', run_tone(dict(min462, in462A=0, proc462A=1.0, lo462A=1.0), 500, -10)[0], -10.0, 0.5)
for dbu, bit, name in ((-20, 4, '-20'), (-10, 8, '-12'), (-5, 16, '-6'), (0, 32, '0')):
    led = run_tone(min462, 5000, dbu, secs=0.4)[2]
    check(f'462 meter LED {name} lit at {dbu} dBu (5 kHz)', 1.0 if led & bit else 0.0, 1.0, 0, 'bool')
led = run_tone(min462, 5000, -30, secs=0.4)[2]
check('462 meter all off at -30 dBu', 1.0 if led & 60 else 0.0, 0.0, 0, 'bool')
led = run_tone(min462, 500, 15, secs=0.3)[2]
check('462 CLIP LED on at +15 dBu in', 1.0 if led & 64 else 0.0, 1.0, 0, 'bool')
led = run_tone(min462, 500, 14, secs=0.3)[2]
check('462 CLIP LED off at +14 dBu in', 1.0 if led & 64 else 0.0, 0.0, 0, 'bool')
# spec: max process +10 dB boost at 5 kHz, -10 dBu input (re process min)
b = run_tone(dict(min462, proc462A=1.0), 5000, -10)[0] - run_tone(min462, 5000, -10)[0]
check('462 spec: max process boost at 5 kHz', b, 10.0, 1.5, 'dB')
# spec: sensitivity -45 dBu for maximum process (>= 90 % of the dB boost at -10 dBu)
b45 = run_tone(dict(min462, proc462A=1.0), 5000, -45, secs=1.2)[0] - run_tone(min462, 5000, -45, secs=1.2)[0]
check('462 spec: boost at -45 dBu vs -10 dBu', b45 / b, 1.0, 0.1, 'ratio')
# spec: bypass flat 20 Hz - 20 kHz +/-0.5 dB
for f in (20, 20000):
    check(f'462 bypass flat {f} Hz', run_tone(dict(min462, in462A=0), f, -10, secs=0.6)[0], -10.0, 0.5)

width = max(len(r[0]) for r in rows)
fails = 0
for name, got, want, tol, unit, ok in rows:
    fails += not ok
    print(f'{name:{width}s}  got {got:9.3f}  want {want:8.3f} +/-{tol:<5g} {unit:5s} {"PASS" if ok else "FAIL"}')
print(f'\n{len(rows) - fails}/{len(rows)} manual figures met at {FS:g} Hz')
sys.exit(1 if fails else 0)

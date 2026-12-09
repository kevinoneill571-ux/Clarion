"""Generate the golden reference set from the reference model.

For every case it writes, under refs/<case>/:
  in.wav    32-bit float input (stereo)
  out.wav   32-bit float output from model.py (what the plugin must reproduce, bit for bit)
  led.bin   int32 LED/state words every LED_PERIOD samples: [ledL, ledR, model]
  case.txt  sample rate, length, and the parameter events (sample index + all 14 values)
plus refs/manifest.json with a SHA-256 of every file.

Run: python3 -I reference/gen_refs.py [--quick]
"""
import hashlib
import json
import math
import os
import struct
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from model import Processor, PARAMS, DEFAULTS, f32  # noqa: E402
from constants import dbu_to_peak  # noqa: E402

ROOT = os.path.join(HERE, '..', 'refs')
LED_PERIOD = 256
QUICK = '--quick' in sys.argv


# ------------------------------------------------------------------ signals (float32)
class Lcg:
    def __init__(self, seed):
        self.s = seed & 0xFFFFFFFF

    def next(self):   # uniform in [-1, 1)
        self.s = (1664525 * self.s + 1013904223) & 0xFFFFFFFF
        return self.s / 2147483648.0 - 1.0


def sig_sine(n, fs, f, dbu, phase=0.0):
    a = dbu_to_peak(dbu)
    w = 2 * math.pi * f / fs
    return [f32(a * math.sin(w * i + phase)) for i in range(n)]


def sig_noise(n, fs, dbu, seed=1, pink=True):
    r = Lcg(seed)
    a = dbu_to_peak(dbu)
    b = [0.0] * 3
    out = []
    for _ in range(n):
        w = r.next()
        if pink:   # Paul Kellet's economy pink filter
            b[0] = 0.99765 * b[0] + w * 0.0990460
            b[1] = 0.96300 * b[1] + w * 0.2965164
            b[2] = 0.57000 * b[2] + w * 1.0526913
            w = (b[0] + b[1] + b[2] + w * 0.1848) * 0.25
        out.append(f32(a * w))
    return out


def sig_sweep(n, fs, dbu, f0=20.0, f1=20000.0):
    a = dbu_to_peak(dbu)
    T = n / fs
    k = math.log(f1 / f0)
    return [f32(a * math.sin(2 * math.pi * f0 * T / k * (math.exp(k * i / n) - 1.0))) for i in range(n)]


def sig_impulse(n, fs, dbu):
    s = [0.0] * n
    s[n // 8] = f32(dbu_to_peak(dbu))
    return s


def sig_bursts(n, fs, f, dbus):
    seg = n // len(dbus)
    out = []
    w = 2 * math.pi * f / fs
    for k, d in enumerate(dbus):
        a = dbu_to_peak(d)
        out += [f32(a * math.sin(w * (k * seg + i))) for i in range(seg)]
    return out + [0.0] * (n - len(out))


def sig_mix(*sigs):
    return [f32(sum(v)) for v in zip(*sigs)]


def sig_drums(n, fs, seed=7):
    """Kick + hat pattern: transients and a changing spectral balance for the detectors."""
    r = Lcg(seed)
    out = [0.0] * n
    step = int(fs * 0.125)
    for k, start in enumerate(range(0, n, step)):
        if k % 2 == 0:
            for i in range(min(int(0.12 * fs), n - start)):
                t = i / fs
                out[start + i] += 0.5 * math.exp(-t * 25) * math.sin(2 * math.pi * (55 + 90 * math.exp(-t * 40)) * t)
        for i in range(min(int(0.03 * fs), n - start)):
            out[start + i] += 0.08 * math.exp(-i / fs * 150) * r.next()
    return [f32(v) for v in out]


# ------------------------------------------------------------------ cases
def P(**kw):
    p = dict(DEFAULTS)
    p.update(kw)
    return p


cases = []


def add(name, fs, left, right, events):
    cases.append(dict(name=name, fs=fs, L=left, R=right, events=events))


def static_case(name, fs, sigL, sigR, p):
    add(name, fs, sigL, sigR, [(0, p)])


def run_case(c):
    fs, n = c['fs'], len(c['L'])
    pr = Processor(fs, nch=2)
    ev = sorted(c['events'], key=lambda e: e[0])
    out = [[0.0] * n, [0.0] * n]
    leds = []
    ei = 0
    for i in range(n):
        while ei < len(ev) and ev[ei][0] == i:
            if i == 0 and ei == 0:
                pr.start(ev[ei][1])
            else:
                pr.set_params(ev[ei][1])
            ei += 1
        y = pr.tick([c['L'][i], c['R'][i]])
        out[0][i] = f32(y[0])
        out[1][i] = f32(y[1])
        if (i + 1) % LED_PERIOD == 0:
            leds += pr.leds()
    return out, leds


def wav_bytes(L, R, fs):
    n = len(L)
    data = b''.join(struct.pack('<ff', a, b) for a, b in zip(L, R))
    fmt = struct.pack('<HHIIHH', 3, 2, int(fs), int(fs) * 8, 8, 32)
    return (b'RIFF' + struct.pack('<I', 4 + 8 + len(fmt) + 8 + len(data)) + b'WAVE' +
            b'fmt ' + struct.pack('<I', len(fmt)) + fmt + b'data' + struct.pack('<I', len(data)) + data)


def build():
    rates = [48000.0] if QUICK else [44100.0, 48000.0, 88200.0, 96000.0]
    dur = 0.25
    for fs in rates:
        n = int(dur * fs)
        tag = f'{int(fs)}'
        music = sig_mix(sig_noise(n, fs, -10, seed=3), sig_drums(n, fs))
        noise = sig_noise(n, fs, -10, seed=11)
        sweep = sig_sweep(n, fs, -10)
        # 1) the full knob grid for both models on broadband material (L) and a sweep (R)
        grid = [0.0, 0.25, 0.5, 0.75, 1.0] if fs == 48000.0 else [0.0, 0.5, 1.0]
        for m, lo, kn, inn in (('822', 'lo822A', 'def822A', 'in822A'), ('462', 'lo462A', 'proc462A', 'in462A')):
            for a in grid:
                for b in grid:
                    static_case(f'{tag}_{m}_grid_lo{a:g}_k{b:g}', fs, music, sweep,
                                P(model=0 if m == '822' else 1, **{lo: a, kn: b}))
            static_case(f'{tag}_{m}_bypass', fs, music, sweep,
                        P(model=0 if m == '822' else 1, **{inn: 0, lo: 1.0, kn: 1.0}))
        if fs != 48000.0:
            continue
        # 2) tones at every calibration frequency and level, both models, three knob settings
        for m in (0, 1):
            for f in (50, 500, 1000, 5000, 12000):
                for d in (-45, -20, -10, 4, 18, 26):
                    s = sig_sine(n, fs, f, d)
                    pk = 'def822A' if m == 0 else 'proc462A'
                    static_case(f'{tag}_m{m}_tone{f}_{d}dBu', fs, s, sig_sine(n, fs, f, d, 1.0),
                                P(model=m, **{pk: 1.0}))
        # 3) special signals
        for m in (0, 1):
            static_case(f'{tag}_m{m}_silence', fs, [0.0] * n, [0.0] * n, P(model=m))
            static_case(f'{tag}_m{m}_impulse', fs, sig_impulse(n, fs, 24), sig_impulse(n, fs, -20), P(model=m))
            static_case(f'{tag}_m{m}_bursts', fs, sig_bursts(n, fs, 3000, [-60, -10, 10, -40, 24]),
                        sig_bursts(n, fs, 300, [-60, -10, 10, -40, 24]), P(model=m))
            static_case(f'{tag}_m{m}_hot', fs, sig_noise(n, fs, 26, seed=5, pink=False),
                        sig_sine(n, fs, 100, 30), P(model=m))
            static_case(f'{tag}_m{m}_dc', fs, [f32(0.25)] * n, [f32(-0.5)] * n, P(model=m))
        # 4) unlinked stereo with different settings per channel
        for m in (0, 1):
            static_case(f'{tag}_m{m}_unlinked', fs, music, noise,
                        P(model=m, link=0, lo822A=0.1, def822A=0.9, lo822B=0.8, def822B=0.2, in822B=1,
                          lo462A=0.9, proc462A=0.2, lo462B=0.2, proc462B=1.0))
            static_case(f'{tag}_m{m}_unlinked_bypassB', fs, music, noise,
                        P(model=m, link=0, in822B=0, in462B=0))
            static_case(f'{tag}_m{m}_linked_ignoresB', fs, music, noise,
                        P(model=m, link=1, lo822B=0.0, def822B=0.0, in822B=0, lo462B=0.0, proc462B=0.0, in462B=0))
        # 5) automation: knob sweeps, bypass toggles, model switches (incl. mid-fade), link toggles
        step = 512
        for m in (0, 1):
            lo, kn, inn = (('lo822A', 'def822A', 'in822A') if m == 0 else ('lo462A', 'proc462A', 'in462A'))
            ev = [(i, P(model=m, **{lo: i / n, kn: 1.0 - i / n})) for i in range(0, n, step)]
            add(f'{tag}_m{m}_auto_knobs', fs, music, sweep, ev)
            ev = [(0, P(model=m))] + [(i, P(model=m, **{inn: (i // step) % 2})) for i in range(step, n, step)]
            add(f'{tag}_m{m}_auto_bypass', fs, music, sweep, ev)
            ev = [(0, P(model=m))] + [(i, P(model=m, **{kn: 1.0 if (i // 97) % 2 else 0.0})) for i in range(97, n, 97)]
            add(f'{tag}_m{m}_auto_jumps', fs, music, noise, ev)
        ev = [(0, P(model=0))] + [(i, P(model=(i // 4096) % 2)) for i in range(4096, n, 4096)]
        add(f'{tag}_auto_modeswitch', fs, music, sweep, ev)
        ev = [(0, P(model=0)), (1000, P(model=1)), (1100, P(model=0)), (1150, P(model=1)),
              (5000, P(model=0)), (5240, P(model=1)), (5241, P(model=0))]
        add(f'{tag}_auto_modeswitch_midfade', fs, music, noise, ev)
        ev = [(0, P(model=1, link=0, lo462B=0.0, proc462B=1.0))] + \
             [(i, P(model=1, link=(i // 2048) % 2, lo462B=0.0, proc462B=1.0)) for i in range(2048, n, 2048)]
        add(f'{tag}_auto_link', fs, music, music, ev)
        ev = [(0, P(model=1, in462A=0))] + [(3000, P(model=0, in822A=0)), (6000, P(model=1, in462A=1)),
                                            (6100, P(model=0, in822A=1))]
        add(f'{tag}_auto_modeswitch_bypass', fs, music, sweep, ev)


def main():
    t0 = time.time()
    build()
    os.makedirs(ROOT, exist_ok=True)
    manifest = {'led_period': LED_PERIOD, 'params': PARAMS, 'cases': []}
    for k, c in enumerate(cases):
        out, leds = run_case(c)
        d = os.path.join(ROOT, c['name'])
        os.makedirs(d, exist_ok=True)
        files = {
            'in.wav': wav_bytes(c['L'], c['R'], c['fs']),
            'out.wav': wav_bytes(out[0], out[1], c['fs']),
            'led.bin': struct.pack(f'<{len(leds)}i', *leds),
        }
        lines = [f'fs {c["fs"]!r}', f'n {len(c["L"])}', f'led_period {LED_PERIOD}']
        for idx, p in sorted(c['events'], key=lambda e: e[0]):
            lines.append('event ' + str(idx) + ' ' + ' '.join(repr(float(p[k2])) for k2 in PARAMS))
        files['case.txt'] = ('\n'.join(lines) + '\n').encode()
        entry = {'name': c['name'], 'fs': c['fs'], 'n': len(c['L']), 'sha256': {}}
        for fn, data in files.items():
            with open(os.path.join(d, fn), 'wb') as fh:
                fh.write(data)
            entry['sha256'][fn] = hashlib.sha256(data).hexdigest()
        manifest['cases'].append(entry)
        if k % 25 == 0:
            print(f'[{k + 1}/{len(cases)}] {c["name"]}  ({time.time() - t0:.0f}s)', flush=True)
    with open(os.path.join(ROOT, 'manifest.json'), 'w') as fh:
        json.dump(manifest, fh, indent=1)
    with open(os.path.join(ROOT, 'cases.txt'), 'w') as fh:
        fh.write('\n'.join(c['name'] for c in cases) + '\n')
    print(f'{len(cases)} cases written to refs/ in {time.time() - t0:.0f}s')


if __name__ == '__main__':
    main()

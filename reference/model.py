"""Clarion reference model: the golden implementation.

Pure Python, IEEE double, one sample at a time.  Source/ClarionCore.h mirrors this
file operation for operation (same order, same libm calls, no FMA), so the C++
core reproduces these outputs bit for bit.  If you change one, change the other.
"""
import math
import struct
from constants import *            # noqa: F401,F403
from fitted_constants import *     # noqa: F401,F403

MODEL_822, MODEL_462 = 0, 1


def f32(x):
    return struct.unpack('<f', struct.pack('<f', x))[0]


def softclip(x, lim):
    knee = 0.8 * lim
    a = abs(x)
    if a <= knee:
        return x
    r = 0.2 * lim
    y = knee + r * math.tanh((a - knee) / r)
    return y if x > 0.0 else -y


class OnePole:
    """First-order section, bilinear with the corner pre-warped, transposed DF-II."""
    __slots__ = ('b0', 'b1', 'a1', 'z')

    def __init__(self):
        self.b0 = 1.0; self.b1 = 0.0; self.a1 = 0.0; self.z = 0.0

    def set(self, kind, fc, fs):
        k = math.tan(math.pi * fc / fs)
        a = (k - 1.0) / (k + 1.0)
        if kind == 'lp':
            self.b0 = k / (1.0 + k); self.b1 = self.b0
        elif kind == 'hp':
            self.b0 = 1.0 / (1.0 + k); self.b1 = -self.b0
        else:  # allpass
            self.b0 = a; self.b1 = 1.0
        self.a1 = a

    def reset(self):
        self.z = 0.0

    def tick(self, x):
        y = self.b0 * x + self.z
        z = self.b1 * x - self.a1 * y
        if abs(z) < DENORM:
            z = 0.0
        self.z = z
        return y


class Smoother:
    __slots__ = ('v', 't', 'k')

    def __init__(self, v, fs):
        self.v = v; self.t = v
        self.k = 1.0 - math.exp(-1.0 / (SMOOTH_TAU * fs))

    def tick(self):
        """Advance one sample; returns True while the value is still moving."""
        if self.v == self.t:
            return False
        self.v = self.v + self.k * (self.t - self.v)
        if abs(self.t - self.v) < 1e-9:
            self.v = self.t
        return True


def lo462_gain_fc(knob):
    """VR3 wiper position -> (DC gain, corner) of the 462 lo-contour network."""
    w = knob / (knob + W462_TAPER_R * (1.0 - knob)) if knob > 0.0 else 0.0
    ra = (1.0 - w) * R462_LO_POT
    rb = w * R462_LO_POT
    rp = rb * R462_LO_OUT / (rb + R462_LO_OUT)
    rl = ra + rp
    g = (R462_SUM_FB / R462_LO_OUT) * (rp / (R462_LO_SERIES + rl))
    rpar = R462_LO_SERIES * rl / (R462_LO_SERIES + rl)
    fc = 1.0 / (TWO_PI * C462_LO * rpar)
    return g, fc


def lo822_gain(knob):
    """Lo-contour pot law of the 822 (rational fit through the three calibration points)."""
    return (LO822_A + LO822_B * knob) / (1.0 + LO822_C * knob)


class Engine462:
    def __init__(self, fs):
        self.fs = fs
        self.hp_in = OnePole(); self.hp_in.set('hp', F462_IN_HP, fs)
        self.mid_hp = OnePole(); self.mid_hp.set('hp', F462_MID_HP, fs)
        self.mid_lp = OnePole(); self.mid_lp.set('lp', F462_MID_LP, fs)
        self.lo_lp = OnePole()
        self.hi_hp = OnePole(); self.hi_hp.set('hp', F462_HI_HP, fs)
        self.sc_hp = OnePole(); self.sc_hp.set('hp', F462_SC_HP, fs)
        self.log_lp = OnePole(); self.log_lp.set('lp', F462_LOG_LP, fs)
        self.out_hp = OnePole(); self.out_hp.set('hp', F462_OUT_HP, fs)
        self.a_rms = 1.0 - math.exp(-1.0 / (TAU_462_RMS * fs))
        self.lim = dbu_to_peak(CLIP_462_DBU)
        self.ms = 0.0
        self.lo_g = 0.0
        self.tp1 = 0.0

    def reset(self):
        for f in (self.hp_in, self.mid_hp, self.mid_lp, self.lo_lp, self.hi_hp,
                  self.sc_hp, self.log_lp, self.out_hp):
            f.reset()
        self.ms = 0.0
        self.tp1 = 0.0

    def set_lo(self, knob):
        g, fc = lo462_gain_fc(knob)
        self.lo_g = g
        self.lo_lp.set('lp', fc, self.fs)

    def tick(self, x, proc):
        xc = softclip(x, self.lim)
        v = self.hp_in.tick(xc)
        m = G462_MID * self.mid_lp.tick(self.mid_hp.tick(v))
        lo = -self.lo_g * self.lo_lp.tick(v)
        h = self.hi_hp.tick(v)
        sc = G462_SC * self.sc_hp.tick(v)
        ms = self.ms + self.a_rms * (sc * sc - self.ms)
        if ms < DENORM:
            ms = 0.0
        self.ms = ms
        ldb = DB_PER_NEPER_POW * math.log(ms + DENORM)
        y = TP1_462_AT_M10 + TP1_462_SLOPE * (ldb - L462_SC_AT_M10)
        if y < TP1_462_MIN:
            y = TP1_462_MIN
        elif y > TP1_462_MAX:
            y = TP1_462_MAX
        yl = self.log_lp.tick(y)
        tp1 = yl if yl < 0.0 else 0.0
        self.tp1 = tp1
        s = math.tanh(-tp1 * G462_POT_DIV / V462_CLAMP)
        g = G462_HI0 * math.exp(B462_MAX_DB * proc * s * LN10_20)
        o = self.out_hp.tick(m + lo + SIGN_462_HI * g * h)
        return softclip(o, self.lim), xc


class Engine822:
    def __init__(self, fs):
        self.fs = fs
        self.hp_in = OnePole(); self.hp_in.set('hp', F822_IN_HP, fs)
        self.lpa = OnePole(); self.lpa.set('lp', F822_XO_LO, fs)
        self.lpb = OnePole(); self.lpb.set('lp', F822_XO_LO, fs)
        self.ap_lo = OnePole(); self.ap_lo.set('ap', F822_XO_HI, fs)
        self.hpa = OnePole(); self.hpa.set('hp', F822_XO_LO, fs)
        self.hpb = OnePole(); self.hpb.set('hp', F822_XO_LO, fs)
        self.mla = OnePole(); self.mla.set('lp', F822_XO_HI, fs)
        self.mlb = OnePole(); self.mlb.set('lp', F822_XO_HI, fs)
        self.hha = OnePole(); self.hha.set('hp', F822_XO_HI, fs)
        self.hhb = OnePole(); self.hhb.set('hp', F822_XO_HI, fs)
        self.tp1_lp = OnePole(); self.tp1_lp.set('lp', F822_TP1_LP, fs)
        self.a_rms = 1.0 - math.exp(-1.0 / (TAU_822_RMS * fs))
        self.lim = dbu_to_peak(CLIP_822_DBU)
        self.g_out = math.exp(G822_OUT_DB * LN10_20)
        self.ms_m = 0.0
        self.ms_h = 0.0
        self.lo_c = 1.0
        self.tp1 = 0.0

    def reset(self):
        for f in (self.hp_in, self.lpa, self.lpb, self.ap_lo, self.hpa, self.hpb,
                  self.mla, self.mlb, self.hha, self.hhb, self.tp1_lp):
            f.reset()
        self.ms_m = 0.0
        self.ms_h = 0.0
        self.tp1 = 0.0

    def set_lo(self, knob):
        self.lo_c = lo822_gain(knob)

    def tick(self, x, dfn):
        xc = softclip(x, self.lim)
        v = self.hp_in.tick(xc)
        low = self.ap_lo.tick(self.lpb.tick(self.lpa.tick(v)))
        r = -self.hpb.tick(self.hpa.tick(v))
        md = self.mlb.tick(self.mla.tick(r))
        hi = -self.hhb.tick(self.hha.tick(r))
        ms_m = self.ms_m + self.a_rms * (md * md - self.ms_m)
        if ms_m < DENORM:
            ms_m = 0.0
        ms_h = self.ms_h + self.a_rms * (hi * hi - self.ms_h)
        if ms_h < DENORM:
            ms_h = 0.0
        self.ms_m = ms_m
        self.ms_h = ms_h
        d = DB_PER_NEPER_POW * (math.log(ms_m + FLOOR_822_MID) - math.log(ms_h + FLOOR_822_HI))
        t = K822_TP1_V_PER_DB * (d - D822_NEUTRAL_DB)
        if t > TP1_822_LIMIT:
            t = TP1_822_LIMIT
        elif t < -TP1_822_LIMIT:
            t = -TP1_822_LIMIT
        tp1 = self.tp1_lp.tick(t)
        self.tp1 = tp1
        gdb = K822_VCA_DB_PER_V * dfn * tp1
        if gdb > G822_VCA_LIMIT_DB:
            gdb = G822_VCA_LIMIT_DB
        elif gdb < -G822_VCA_LIMIT_DB:
            gdb = -G822_VCA_LIMIT_DB
        g = math.exp(gdb * LN10_20)
        o = self.g_out * (self.lo_c * low + md + g * hi)
        return softclip(o, self.lim), xc


# Parameter ids (shared with the plugin and the C++ harness)
PARAMS = ['model', 'link',
          'lo822A', 'def822A', 'in822A', 'lo822B', 'def822B', 'in822B',
          'lo462A', 'proc462A', 'in462A', 'lo462B', 'proc462B', 'in462B']
DEFAULTS = {'model': 0, 'link': 1,
            'lo822A': 0.5, 'def822A': 0.5, 'in822A': 1, 'lo822B': 0.5, 'def822B': 0.5, 'in822B': 1,
            'lo462A': 0.5, 'proc462A': 0.5, 'in462A': 1, 'lo462B': 0.5, 'proc462B': 0.5, 'in462B': 1}


class Channel:
    """One channel: both engines, their knobs, FUNCTION bypass and the LEDs."""

    def __init__(self, fs):
        self.fs = fs
        self.e822 = Engine822(fs)
        self.e462 = Engine462(fs)
        self.lo822 = Smoother(0.5, fs); self.def822 = Smoother(0.5, fs)
        self.lo462 = Smoother(0.5, fs); self.proc462 = Smoother(0.5, fs)
        self.e822.set_lo(0.5); self.e462.set_lo(0.5)
        self.wet = [1.0, 1.0]             # FUNCTION crossfade position per model
        self.wet_t = [1.0, 1.0]
        self.bp_step = 1.0 / max(1.0, round(BYPASS_FADE * fs))
        self.clip_hold = 0
        self.hold_n = int(round(CLIP_HOLD * fs))
        self.env = 0.0
        self.rel = math.exp(-1.0 / (METER_RELEASE * fs))
        self.lim822_led = dbu_to_peak(CLIPLED_822_DBU)
        self.lim462_led = dbu_to_peak(CLIPLED_462_DBU)
        self.meter_thr = [dbu_to_peak(d) for d in METER_462_DBU]
        self.last_model = 0

    def reset_model(self, model):
        """Called when a model becomes audible: clear its state, snap its knobs."""
        if model == MODEL_822:
            self.e822.reset()
            self.lo822.v = self.lo822.t
            self.def822.v = self.def822.t
            self.e822.set_lo(self.lo822.v)
        else:
            self.e462.reset()
            self.lo462.v = self.lo462.t
            self.proc462.v = self.proc462.t
            self.e462.set_lo(self.lo462.v)
        self.wet[model] = self.wet_t[model]
        self.clip_hold = 0
        self.env = 0.0

    def set_targets(self, lo822, def822, in822, lo462, proc462, in462):
        self.lo822.t = lo822; self.def822.t = def822
        self.lo462.t = lo462; self.proc462.t = proc462
        self.wet_t[0] = 1.0 if in822 else 0.0
        self.wet_t[1] = 1.0 if in462 else 0.0

    def tick(self, x, model):
        """x: input sample. Returns the output sample (before the model fade)."""
        self.last_model = model
        if model == MODEL_822:
            if self.lo822.tick():
                self.e822.set_lo(self.lo822.v)
            self.def822.tick()
            w, xc = self.e822.tick(x, self.def822.v)
            o = w
            if abs(w) >= self.lim822_led:
                self.clip_hold = self.hold_n
        else:
            if self.lo462.tick():
                self.e462.set_lo(self.lo462.v)
            self.proc462.tick()
            w, xc = self.e462.tick(x, self.proc462.v)
            o = w
            if abs(x) >= self.lim462_led:
                self.clip_hold = self.hold_n
        # FUNCTION (hard-wire bypass) crossfade
        p = self.wet[model]
        t = self.wet_t[model]
        if p != t:
            if t > p:
                p = p + self.bp_step
                if p > t:
                    p = t
            else:
                p = p - self.bp_step
                if p < t:
                    p = t
            self.wet[model] = p
        if p == 1.0:
            y = o
        elif p == 0.0:
            y = x
        else:
            y = x + p * (o - x)
        if model == MODEL_462:
            a = abs(y)
            e = self.env * self.rel
            self.env = a if a > e else e
        if self.clip_hold > 0:
            self.clip_hold -= 1
        return y

    def leds(self, model):
        """LED bitmask.
        822: bit0 IN(green) bit1 OUT(amber) bit2 red '-' bit3 amber '0' bit4 green '+' bit5 CLIP
        462: bit0 IN(green) bit1 OUT(yellow) bit2..5 meter -20,-12,-6,0  bit6 CLIP
        """
        bits = 0
        if self.wet_t[model] > 0.5:
            bits |= 1
        else:
            bits |= 2
        if model == MODEL_822:
            t = self.e822.tp1
            if t < -LED822_THRESH:
                bits |= 4
            elif t > LED822_THRESH:
                bits |= 16
            else:
                bits |= 8
            if self.clip_hold > 0:
                bits |= 32
        else:
            for i in range(4):
                if self.env >= self.meter_thr[i]:
                    bits |= 4 << i
            if self.clip_hold > 0:
                bits |= 64
        return bits


class Processor:
    """Stereo processor: model select (822 XOR 462), link, per-channel controls."""

    def __init__(self, fs, nch=2):
        self.fs = fs
        self.nch = nch
        self.ch = [Channel(fs) for _ in range(nch)]
        self.model = MODEL_822        # model currently audible
        self.req_model = MODEL_822    # model asked for by the parameter
        self.fade_n = int(max(1, round(MODE_FADE * fs)))
        self.fade_pos = self.fade_n   # gain = fade_pos / fade_n
        self.fading_out = False
        self.p = dict(DEFAULTS)
        self.set_params(self.p)

    def start(self, p):
        """Load a parameter set with no ramps or fades (plugin prepare / state load)."""
        self.set_params(p)
        self.model = self.req_model
        self.fade_pos = self.fade_n
        self.fading_out = False
        for c in self.ch:
            for m in (MODEL_822, MODEL_462):
                c.reset_model(m)
            c.wet = list(c.wet_t)

    def set_params(self, p):
        # Plugin parameters are 32-bit floats in every host: quantise exactly as the plugin sees them.
        p = {k: f32(float(v)) for k, v in p.items()}
        self.p = dict(p)
        link = p['link'] >= 0.5
        for c in range(self.nch):
            s = 'A' if (c == 0 or link) else 'B'
            self.ch[c].set_targets(p['lo822' + s], p['def822' + s], p['in822' + s] >= 0.5,
                                   p['lo462' + s], p['proc462' + s], p['in462' + s] >= 0.5)
        self.req_model = MODEL_462 if p['model'] >= 0.5 else MODEL_822

    def tick(self, xs):
        """xs: list of input samples (one per channel). Returns list of outputs."""
        if self.req_model != self.model and not self.fading_out:
            self.fading_out = True
        if self.fading_out:
            self.fade_pos -= 1
            if self.fade_pos <= 0:
                self.fade_pos = 0
                self.fading_out = False
                self.model = self.req_model
                for c in self.ch:
                    c.reset_model(self.model)
        elif self.fade_pos < self.fade_n:
            self.fade_pos += 1
        g = self.fade_pos / self.fade_n
        out = []
        for c in range(self.nch):
            y = self.ch[c].tick(xs[c], self.model)
            out.append(y * g if self.fade_pos != self.fade_n else y)
        return out

    def leds(self):
        return [self.ch[c].leds(self.model) for c in range(self.nch)] + [self.model]

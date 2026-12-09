// Clarion DSP core: header-only, no dependencies.
//
// This is a line-for-line mirror of reference/model.py (the golden model).  The
// order of every floating-point operation matches, the same libm functions are
// called, and the build disables FMA contraction (-ffp-contract=off), so on the
// same machine the outputs are bit-identical to the reference files.
#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include "ClarionConstants.h"

namespace clarion {

constexpr double kPi = 3.141592653589793;   // == Python math.pi
enum Model { kModel822 = 0, kModel462 = 1 };

// Parameter order shared with reference/model.py PARAMS and the test harness.
enum Param {
    pModel, pLink,
    pLo822A, pDef822A, pIn822A, pLo822B, pDef822B, pIn822B,
    pLo462A, pProc462A, pIn462A, pLo462B, pProc462B, pIn462B,
    kNumParams
};
inline const char* const kParamIds[kNumParams] = {
    "model", "link",
    "lo822A", "def822A", "in822A", "lo822B", "def822B", "in822B",
    "lo462A", "proc462A", "in462A", "lo462B", "proc462B", "in462B"};
inline constexpr double kDefaults[kNumParams] = {0, 1, 0.5, 0.5, 1, 0.5, 0.5, 1,
                                                 0.5, 0.5, 1, 0.5, 0.5, 1};

inline double dbuToPeak(double dbu) { return std::pow(10.0, (dbu - k::REF_DBU_AT_FS) / 20.0); }
inline double pyRound(double x) { return std::nearbyint(x); }   // Python round(): half-to-even

inline double softclip(double x, double lim) {
    double knee = 0.8 * lim;
    double a = std::fabs(x);
    if (a <= knee) return x;
    double r = 0.2 * lim;
    double y = knee + r * std::tanh((a - knee) / r);
    return x > 0.0 ? y : -y;
}

struct OnePole {
    enum Kind { LP, HP, AP };
    double b0 = 1.0, b1 = 0.0, a1 = 0.0, z = 0.0;
    void set(Kind kind, double fc, double fs) {
        double k = std::tan(kPi * fc / fs);
        double a = (k - 1.0) / (k + 1.0);
        if (kind == LP) { b0 = k / (1.0 + k); b1 = b0; }
        else if (kind == HP) { b0 = 1.0 / (1.0 + k); b1 = -b0; }
        else { b0 = a; b1 = 1.0; }
        a1 = a;
    }
    void reset() { z = 0.0; }
    double tick(double x) {
        double y = b0 * x + z;
        double zz = b1 * x - a1 * y;
        if (std::fabs(zz) < k::DENORM) zz = 0.0;
        z = zz;
        return y;
    }
};

struct Smoother {
    double v = 0.0, t = 0.0, k = 0.0;
    void init(double val, double fs) { v = t = val; k = 1.0 - std::exp(-1.0 / (k::SMOOTH_TAU * fs)); }
    bool tick() {
        if (v == t) return false;
        v = v + k * (t - v);
        if (std::fabs(t - v) < 1e-9) v = t;
        return true;
    }
};

inline void lo462GainFc(double knob, double& g, double& fc) {
    double w = knob > 0.0 ? knob / (knob + k::W462_TAPER_R * (1.0 - knob)) : 0.0;
    double ra = (1.0 - w) * k::R462_LO_POT;
    double rb = w * k::R462_LO_POT;
    double rp = rb * k::R462_LO_OUT / (rb + k::R462_LO_OUT);
    double rl = ra + rp;
    g = (k::R462_SUM_FB / k::R462_LO_OUT) * (rp / (k::R462_LO_SERIES + rl));
    double rpar = k::R462_LO_SERIES * rl / (k::R462_LO_SERIES + rl);
    fc = 1.0 / (k::TWO_PI * k::C462_LO * rpar);
}

inline double lo822Gain(double knob) {
    return (k::LO822_A + k::LO822_B * knob) / (1.0 + k::LO822_C * knob);
}

class Engine462 {
public:
    void init(double sampleRate) {
        fs = sampleRate;
        hpIn.set(OnePole::HP, k::F462_IN_HP, fs);
        midHp.set(OnePole::HP, k::F462_MID_HP, fs);
        midLp.set(OnePole::LP, k::F462_MID_LP, fs);
        hiHp.set(OnePole::HP, k::F462_HI_HP, fs);
        scHp.set(OnePole::HP, k::F462_SC_HP, fs);
        logLp.set(OnePole::LP, k::F462_LOG_LP, fs);
        outHp.set(OnePole::HP, k::F462_OUT_HP, fs);
        aRms = 1.0 - std::exp(-1.0 / (k::TAU_462_RMS * fs));
        lim = dbuToPeak(k::CLIP_462_DBU);
        ms = 0.0; tp1 = 0.0;
    }
    void reset() {
        for (OnePole* f : {&hpIn, &midHp, &midLp, &loLp, &hiHp, &scHp, &logLp, &outHp}) f->reset();
        ms = 0.0; tp1 = 0.0;
    }
    void setLo(double knob) {
        double fc;
        lo462GainFc(knob, loG, fc);
        loLp.set(OnePole::LP, fc, fs);
    }
    double tick(double x, double proc) {
        double xc = softclip(x, lim);
        double v = hpIn.tick(xc);
        double m = k::G462_MID * midLp.tick(midHp.tick(v));
        double lo = -loG * loLp.tick(v);
        double h = hiHp.tick(v);
        double sc = k::G462_SC * scHp.tick(v);
        double m2 = ms + aRms * (sc * sc - ms);
        if (m2 < k::DENORM) m2 = 0.0;
        ms = m2;
        double ldb = k::DB_PER_NEPER_POW * std::log(m2 + k::DENORM);
        double y = k::TP1_462_AT_M10 + k::TP1_462_SLOPE * (ldb - k::L462_SC_AT_M10);
        if (y < k::TP1_462_MIN) y = k::TP1_462_MIN;
        else if (y > k::TP1_462_MAX) y = k::TP1_462_MAX;
        double yl = logLp.tick(y);
        double t = yl < 0.0 ? yl : 0.0;
        tp1 = t;
        double s = std::tanh(-t * k::G462_POT_DIV / k::V462_CLAMP);
        double g = k::G462_HI0 * std::exp(k::B462_MAX_DB * proc * s * k::LN10_20);
        double o = outHp.tick(m + lo + k::SIGN_462_HI * g * h);
        return softclip(o, lim);
    }
    double tp1 = 0.0;

private:
    double fs = 48000.0;
    OnePole hpIn, midHp, midLp, loLp, hiHp, scHp, logLp, outHp;
    double aRms = 0.0, lim = 1.0, ms = 0.0, loG = 0.0;
};

class Engine822 {
public:
    void init(double sampleRate) {
        fs = sampleRate;
        hpIn.set(OnePole::HP, k::F822_IN_HP, fs);
        lpa.set(OnePole::LP, k::F822_XO_LO, fs);
        lpb.set(OnePole::LP, k::F822_XO_LO, fs);
        apLo.set(OnePole::AP, k::F822_XO_HI, fs);
        hpa.set(OnePole::HP, k::F822_XO_LO, fs);
        hpb.set(OnePole::HP, k::F822_XO_LO, fs);
        mla.set(OnePole::LP, k::F822_XO_HI, fs);
        mlb.set(OnePole::LP, k::F822_XO_HI, fs);
        hha.set(OnePole::HP, k::F822_XO_HI, fs);
        hhb.set(OnePole::HP, k::F822_XO_HI, fs);
        tp1Lp.set(OnePole::LP, k::F822_TP1_LP, fs);
        aRms = 1.0 - std::exp(-1.0 / (k::TAU_822_RMS * fs));
        lim = dbuToPeak(k::CLIP_822_DBU);
        gOut = std::exp(k::G822_OUT_DB * k::LN10_20);
        msM = msH = 0.0; tp1 = 0.0;
    }
    void reset() {
        for (OnePole* f : {&hpIn, &lpa, &lpb, &apLo, &hpa, &hpb, &mla, &mlb, &hha, &hhb, &tp1Lp}) f->reset();
        msM = msH = 0.0; tp1 = 0.0;
    }
    void setLo(double knob) { loC = lo822Gain(knob); }
    double tick(double x, double dfn) {
        double xc = softclip(x, lim);
        double v = hpIn.tick(xc);
        double low = apLo.tick(lpb.tick(lpa.tick(v)));
        double r = -hpb.tick(hpa.tick(v));
        double md = mlb.tick(mla.tick(r));
        double hi = -hhb.tick(hha.tick(r));
        double m2 = msM + aRms * (md * md - msM);
        if (m2 < k::DENORM) m2 = 0.0;
        double h2 = msH + aRms * (hi * hi - msH);
        if (h2 < k::DENORM) h2 = 0.0;
        msM = m2; msH = h2;
        double d = k::DB_PER_NEPER_POW * (std::log(m2 + k::FLOOR_822_MID) - std::log(h2 + k::FLOOR_822_HI));
        double t = k::K822_TP1_V_PER_DB * (d - k::D822_NEUTRAL_DB);
        if (t > k::TP1_822_LIMIT) t = k::TP1_822_LIMIT;
        else if (t < -k::TP1_822_LIMIT) t = -k::TP1_822_LIMIT;
        double tp = tp1Lp.tick(t);
        tp1 = tp;
        double gdb = k::K822_VCA_DB_PER_V * dfn * tp;
        if (gdb > k::G822_VCA_LIMIT_DB) gdb = k::G822_VCA_LIMIT_DB;
        else if (gdb < -k::G822_VCA_LIMIT_DB) gdb = -k::G822_VCA_LIMIT_DB;
        double g = std::exp(gdb * k::LN10_20);
        double o = gOut * (loC * low + md + g * hi);
        return softclip(o, lim);
    }
    double tp1 = 0.0;

private:
    double fs = 48000.0;
    OnePole hpIn, lpa, lpb, apLo, hpa, hpb, mla, mlb, hha, hhb, tp1Lp;
    double aRms = 0.0, lim = 1.0, gOut = 1.0, msM = 0.0, msH = 0.0, loC = 1.0;
};

class Channel {
public:
    void init(double sampleRate) {
        fs = sampleRate;
        e822.init(fs); e462.init(fs);
        lo822.init(0.5, fs); def822.init(0.5, fs); lo462.init(0.5, fs); proc462.init(0.5, fs);
        e822.setLo(0.5); e462.setLo(0.5);
        wet = {1.0, 1.0}; wetT = {1.0, 1.0};
        double n = pyRound(k::BYPASS_FADE * fs);
        bpStep = 1.0 / (n > 1.0 ? n : 1.0);
        clipHold = 0;
        holdN = (int) pyRound(k::CLIP_HOLD * fs);
        env = 0.0;
        rel = std::exp(-1.0 / (k::METER_RELEASE * fs));
        lim822Led = dbuToPeak(k::CLIPLED_822_DBU);
        lim462Led = dbuToPeak(k::CLIPLED_462_DBU);
        for (int i = 0; i < 4; ++i) meterThr[i] = dbuToPeak(k::METER_462_DBU[i]);
    }
    void resetModel(int model) {
        if (model == kModel822) {
            e822.reset(); lo822.v = lo822.t; def822.v = def822.t; e822.setLo(lo822.v);
        } else {
            e462.reset(); lo462.v = lo462.t; proc462.v = proc462.t; e462.setLo(lo462.v);
        }
        wet[model] = wetT[model];
        clipHold = 0;
        env = 0.0;
    }
    void setTargets(double l822, double d822, bool i822, double l462, double p462, bool i462) {
        lo822.t = l822; def822.t = d822; lo462.t = l462; proc462.t = p462;
        wetT[0] = i822 ? 1.0 : 0.0;
        wetT[1] = i462 ? 1.0 : 0.0;
    }
    double tick(double x, int model) {
        double o;
        if (model == kModel822) {
            if (lo822.tick()) e822.setLo(lo822.v);
            def822.tick();
            o = e822.tick(x, def822.v);
            if (std::fabs(o) >= lim822Led) clipHold = holdN;
        } else {
            if (lo462.tick()) e462.setLo(lo462.v);
            proc462.tick();
            o = e462.tick(x, proc462.v);
            if (std::fabs(x) >= lim462Led) clipHold = holdN;
        }
        double p = wet[model], t = wetT[model];
        if (p != t) {
            if (t > p) { p = p + bpStep; if (p > t) p = t; }
            else { p = p - bpStep; if (p < t) p = t; }
            wet[model] = p;
        }
        double y;
        if (p == 1.0) y = o;
        else if (p == 0.0) y = x;
        else y = x + p * (o - x);
        if (model == kModel462) {
            double a = std::fabs(y);
            double e = env * rel;
            env = a > e ? a : e;
        }
        if (clipHold > 0) --clipHold;
        return y;
    }
    // 822: bit0 IN bit1 OUT bit2 red(-) bit3 amber(0) bit4 green(+) bit5 CLIP
    // 462: bit0 IN bit1 OUT bit2..5 meter -20,-12,-6,0 bit6 CLIP
    int leds(int model) const {
        int bits = wetT[model] > 0.5 ? 1 : 2;
        if (model == kModel822) {
            double t = e822.tp1;
            if (t < -k::LED822_THRESH) bits |= 4;
            else if (t > k::LED822_THRESH) bits |= 16;
            else bits |= 8;
            if (clipHold > 0) bits |= 32;
        } else {
            for (int i = 0; i < 4; ++i) if (env >= meterThr[i]) bits |= 4 << i;
            if (clipHold > 0) bits |= 64;
        }
        return bits;
    }
    double tp1(int model) const { return model == kModel822 ? e822.tp1 : e462.tp1; }
    std::array<double, 2> wet{}, wetT{};

private:
    double fs = 48000.0;
    Engine822 e822; Engine462 e462;
    Smoother lo822, def822, lo462, proc462;
    double bpStep = 1.0, env = 0.0, rel = 0.0, lim822Led = 1.0, lim462Led = 1.0;
    double meterThr[4] = {};
    int clipHold = 0, holdN = 0;
};

// Stereo (or mono) processor: model select, 822 XOR 462, never both audible.
class Processor {
public:
    static constexpr int kMaxCh = 2;
    void init(double sampleRate, int numChannels) {
        fs = sampleRate;
        nch = numChannels < 1 ? 1 : (numChannels > kMaxCh ? kMaxCh : numChannels);
        for (auto& c : ch) c.init(fs);
        model = reqModel = kModel822;
        double n = pyRound(k::MODE_FADE * fs);
        fadeN = (int) (n > 1.0 ? n : 1.0);
        fadePos = fadeN;
        fadingOut = false;
        setParams(kDefaults);
    }
    void start(const double* p) {
        setParams(p);
        model = reqModel; fadePos = fadeN; fadingOut = false;
        for (auto& c : ch) {
            c.resetModel(kModel822); c.resetModel(kModel462);
            c.wet = c.wetT;
        }
    }
    void setParams(const double* pin) {
        // Plugin parameters are 32-bit floats in every host: quantise exactly as the plugin sees them.
        double p[kNumParams];
        for (int i = 0; i < kNumParams; ++i) p[i] = (double) (float) pin[i];
        bool link = p[pLink] >= 0.5;
        for (int c = 0; c < kMaxCh; ++c) {
            int o = (c == 0 || link) ? 0 : 3;
            ch[c].setTargets(p[pLo822A + o], p[pDef822A + o], p[pIn822A + o] >= 0.5,
                             p[pLo462A + o], p[pProc462A + o], p[pIn462A + o] >= 0.5);
        }
        reqModel = p[pModel] >= 0.5 ? kModel462 : kModel822;
    }
    void tick(const double* in, double* out) {
        if (reqModel != model && !fadingOut) fadingOut = true;
        if (fadingOut) {
            if (--fadePos <= 0) {
                fadePos = 0; fadingOut = false; model = reqModel;
                for (auto& c : ch) c.resetModel(model);
            }
        } else if (fadePos < fadeN) {
            ++fadePos;
        }
        double g = (double) fadePos / (double) fadeN;
        for (int c = 0; c < nch; ++c) {
            double y = ch[c].tick(in[c], model);
            out[c] = fadePos != fadeN ? y * g : y;
        }
    }
    int leds(int c) const { return ch[c].leds(model); }
    double tp1(int c) const { return ch[c].tp1(model); }
    int audibleModel() const { return model; }
    int numChannels() const { return nch; }

private:
    double fs = 48000.0;
    int nch = 2, model = kModel822, reqModel = kModel822, fadeN = 1, fadePos = 1;
    bool fadingOut = false;
    Channel ch[kMaxCh];
};

}  // namespace clarion

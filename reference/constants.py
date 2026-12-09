"""Primary constants for the Clarion reference model.

Every number here is either a component value read off the BBE schematics, a
figure from the manuals (calibration procedure / specifications), or a fitted
value produced by fit.py (those live in fitted_constants.py).

fit.py also writes Source/ClarionConstants.h from these values so the C++ core
uses bit-identical doubles.
"""
import math

TWO_PI = 2.0 * math.pi

# ---------------------------------------------------------------- level alignment
# SMPTE RP155: a full-scale sine (peak 1.0) is +24 dBu.  dBu -> FS peak:
REF_DBU_AT_FS = 24.0

def dbu_to_peak(dbu):
    return 10.0 ** ((dbu - REF_DBU_AT_FS) / 20.0)

LN10_20 = math.log(10.0) / 20.0      # x dB -> exp(x * LN10_20)
DB_PER_NEPER_POW = 10.0 / math.log(10.0)  # 10*log10(p) = DB_PER_NEPER_POW * ln(p)

# ---------------------------------------------------------------- shared timing
SMOOTH_TAU = 0.020        # knob smoothing (s)
MODE_FADE = 0.005         # fade out old model, fade in new model (s), never overlapping
BYPASS_FADE = 0.005       # FUNCTION in/out crossfade (s)
CLIP_HOLD = 0.100         # clip LED hold (s)
METER_RELEASE = 0.300     # 462 LED bar release (s)
DENORM = 1e-30

# ---------------------------------------------------------------- BBE 462 (schematic 462BBEL.SCH rev A)
# Input: R16 1k + R17 47k, C11 2.2uF NP  -> high-pass
F462_IN_HP = 1.0 / (TWO_PI * (1e3 + 47e3) * 2.2e-6)
# Mid band: C17 0.033uF + R26 22k into IC op-amp, feedback R27 33k || C18 0.0022uF,
# then R32 133k into the 100k output summer (U3A)
F462_MID_HP = 1.0 / (TWO_PI * 22e3 * 0.033e-6)
F462_MID_LP = 1.0 / (TWO_PI * 33e3 * 0.0022e-6)
G462_MID = (33e3 / 22e3) * (100e3 / 133e3)
# Lo contour: R31 10k, C20 0.22uF, VR3 B50K, R33 12k into the 100k summer
R462_LO_SERIES = 10e3
C462_LO = 0.22e-6
R462_LO_POT = 50e3
R462_LO_OUT = 12e3
R462_SUM_FB = 100e3
# High band: C19 0.0047uF into R30 22k || R41 10k (IC pin 8 is a virtual ground)
F462_HI_HP = 1.0 / (TWO_PI * (22e3 * 10e3 / (22e3 + 10e3)) * 0.0047e-6)
SIGN_462_HI = -1.0
# Detector side chain: R29 22k / R28 100k gain, C29 0.22uF into R45 22k || R44 10k
G462_SC = 100e3 / 22e3
F462_SC_HP = 1.0 / (TWO_PI * (22e3 * 10e3 / (22e3 + 10e3)) * 0.22e-6)
# Log-detector output filter: R39 100k, C22A 0.47uF
F462_LOG_LP = 1.0 / (TWO_PI * 100e3 * 0.47e-6)
# Output coupling: C30 1uF, R48 47k
F462_OUT_HP = 1.0 / (TWO_PI * 47e3 * 1.0e-6)
# TP1 calibration (manual p.12): 500 Hz @ -10 dBu -> -1.700 V, @ -35 dBu -> -0.675 V
TP1_462_AT_M10 = -1.700
TP1_462_AT_M35 = -0.675
TP1_462_SLOPE = (TP1_462_AT_M10 - TP1_462_AT_M35) / 25.0   # V per dB (negative)
TP1_462_MIN, TP1_462_MAX = -5.0, 0.5   # unipolar detector output range before LP
# TP1 -> R40 33k -> VR4 B50K (PROCESS) with D15 clamp at the pot top
G462_POT_DIV = 50e3 / (33e3 + 50e3)
TAU_462_RMS = 0.025
# Clip points: +18 dBu max output (spec), CLIP LED lights at +15 dBu input, off at +14
CLIP_462_DBU = 18.0
CLIPLED_462_DBU = 14.5
METER_462_DBU = (-21.0, -13.0, -7.0, -1.0)   # LEDs "-20 -12 -6 0" (lit just below the mark)

# ---------------------------------------------------------------- BBE 822 (manual, "How it works")
# 3 sub-bands: low crossed over at 150 Hz, mid crossed over at 1200 Hz, high to 20 kHz;
# low delayed ~2.5 ms, mid ~0.5 ms, high through the VCA.
F822_XO_LO = 150.0
F822_XO_HI = 1200.0
# Input: C1L 4.7uF NP into R1L 15k
F822_IN_HP = 1.0 / (TWO_PI * 15e3 * 4.7e-6)
# TP1 filter: R12L/R13L 10k with C10L/C12L 1.0uF
F822_TP1_LP = 1.0 / (TWO_PI * 10e3 * 1.0e-6)
TAU_822_RMS = 0.035
# Unity calibration: -10 dBu in -> -11.0 dBu out at 500 Hz and 5 kHz
G822_OUT_DB = -1.0
# TP1 calibration (822 manual): 5 kHz @ -10 dBu -> -0.150 V, 500 Hz @ -10 dBu -> +0.425 V
TP1_822_AT_5K = -0.150
TP1_822_AT_500 = 0.425
TP1_822_LIMIT = 1.2
# Lo contour calibration at 50 Hz, -10 dBu in: centre -11, min -25, max -4 dBu out
LO822_TARGET_DB = (-15.0, -1.0, 6.0)   # (min, centre, max) relative to the input
# Definition: VCA dB per volt of (definition * TP1).  Not given in the manual (assumption).
K822_VCA_DB_PER_V = 28.0
G822_VCA_LIMIT_DB = 15.0
# Hi-contour LED stack comparator thresholds on TP1 (V)
LED822_THRESH = 0.05
CLIP_822_DBU = 24.0
CLIPLED_822_DBU = 22.5   # output; lit at +24 dBu in, off at +23 dBu in (calibration)
FLOOR_822_HI = 1e-10     # detector floors; the mid floor is chosen so TP1 = 0 V with no signal

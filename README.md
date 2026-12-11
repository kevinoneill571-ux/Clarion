# Clarion: 822 / 462 harmonic phase realigner (VST3 / AU)

A circuit-level model of two 1980s–90s rack "sonic maximizer" units, built from their user manuals,
schematics and factory calibration procedures. One plugin, two models:

| Model | What it is | Front panel (per channel) |
|---|---|---|
| **822** | Three-band phase aligner with a mid-vs-high detector driving a VCA | Lo Contour, Definition, Hi Contour LEDs (− 0 +), Clip, Function in/out |
| **462** | Single-detector harmonic maximizer | Output LED bar (Clip 0 −6 −12 −20), Lo Contour, Process, Function on/off |

**Only one model is ever active.** The model selector is a single two-way parameter, so 822 and 462
can't run at the same time. When you switch, the old model fades out over 5 ms, its state is cleared, and
then the new model fades in over 5 ms. The two are never audible together. Each model keeps its own knob
settings, so switching back restores them.

Both channels have their own controls, like the hardware. **Link A+B** (on by default) makes channel B
follow channel A. Mono and stereo tracks are both supported.

![822](docs/ui-822.png)
![462](docs/ui-462.png)

## Level alignment

0 dBFS (sine peak) = **+24 dBu**, the SMPTE RP155 alignment. Every level in the manuals maps onto that:
the 822 clips at +24 dBu (0 dBFS), the 462 at +18 dBu (−6 dBFS), and the 462 detector reaches full process
at −45 dBu (−69 dBFS).

## How each model was built

### 462 (from the schematic, sheet 462BBEL.SCH rev A)
The 462 schematic is clean enough to read component values, so its filters come straight from the parts:

| Block | Parts | Result |
|---|---|---|
| Input coupling | R16 1k + R17 47k, C11 2.2 µF | 1.5 Hz high-pass |
| Mid band (IC op-amp) | C17 33 nF + R26 22k in, R27 33k ‖ C18 2.2 nF feedback, R32 133k into the 100k summer | band-pass 219 Hz – 2.19 kHz, gain ×1.128 |
| Lo Contour | R31 10k, C20 0.22 µF, VR3 50k pot, R33 12k into the summer | pot-dependent low-pass, solved as a circuit at every knob position |
| High band | C19 4.7 nF into R30 22k ‖ R41 10k (IC VCA input is a virtual ground) | 4.93 kHz high-pass, inverted, through the VCA |
| Detector side chain | R29/R28 ×4.55, C29 0.22 µF into R45 ‖ R44 | 105 Hz high-pass into an RMS log detector |
| Detector output | R39 100k, C22A 0.47 µF; TP1 → R40 33k → VR4 (Process) with D15 clamp | 3.4 Hz smoothing, then a soft clamp |
| Output coupling | C30 1 µF, R48 47k | 3.4 Hz high-pass |

### 822 (from the manual's block description)
The 822 schematic scan is too blurry to read values. The model follows the manual's own description
instead:

- three sub-bands crossed over at **150 Hz** and **1.2 kHz**, built as phase-complementary
  (Linkwitz–Riley 2nd-order) splits;
- the low band is delayed about 2.1 ms by group delay (manual: "about 2.5 ms"), and the mid band about 0.3 ms
  (manual: "about 0.5 ms");
- two RMS detectors compare the mid band with the high band, and their difference (TP1) drives the high-band
  VCA through the Definition pot.

With Definition at minimum the three bands sum to an exact all-pass: a flat response with phase
compensation only, as the manual says.

### Fitted to the calibration procedures
The remaining unknowns are set from the factory calibration figures by `reference/fit.py`:

- the VR2 high-band trim (it came out at 1.014, essentially unity, which is a good sign the schematic reading is right);
- the Lo Contour pot laws;
- the TP1 detector scaling and offset;
- the 462 maximum-process gain.

`reference/conformance.py` then runs the actual sample-by-sample model through **every test in both
calibration procedures and the published specs**. All 33 figures pass at 44.1, 48, 88.2 and 96 kHz:

```
822 unity 500 Hz / 5 kHz        -11.0 dBu   (manual -11.0 ±0.27)
822 lo contour min/ctr/max      -25.0 / -11.0 / -4.0 dBu  (manual -25 / -11 / -4 ±1)
822 TP1 500 Hz / 5 kHz          +0.425 / -0.159 V  (manual +0.425 / -0.150 ±0.025)
822 clip LED                    on at +24 dBu, off at +23 dBu
462 unity 5 kHz / 500 Hz        -10.53 / -10.08 dBu (manual -10.5 ±0.5)
462 lo contour max/min/ctr      +1.8 / -22.4 / -8.5 dBu (manual +1 / -22.5 / -8.5 ±1)
462 TP1 -10 / -35 dBu           -1.700 / -0.675 V (manual exactly)
462 max process 5 kHz           +0.26 dBu, +10.8 dB boost (manual +1 ±1 dBu; spec +10 dB)
462 sensitivity                 95 % of full process at -45 dBu (spec: -45 dBu)
462 LED bar, clip LED           all thresholds as in the LED and clip tests
bypass                          bit-identical to the input
```

### What is assumed (not in either manual)
- **822 Definition range.** 28 dB of high-band VCA gain per volt of TP1, limited to ±15 dB. The manuals
  give no figure for how far Definition can push the VCA.
- **Detector time constants.** RMS averaging of 25 ms (462) and 35 ms (822). The capacitors are on the
  schematics, but the time constants depend on the unpublished internals of the custom IC.
- **Clipping.** A soft limit (tanh above 80 % of the rail) at the published clip points.
- **Above-audio parts are left out:** the 462 summer's 22 pF (72 kHz pole) and the 822's 500 pF input filter
  (145 kHz).

So, in plain terms: the 462 is a measured-parts model, the 822 is a manual-described model, and both are
tuned to every number BBE published. Neither has been compared against a recording of a real unit. If you
can capture one, `fit.py` is where those measurements would go.

## Bit-exact reference set

`reference/model.py` is the golden model: pure Python, IEEE double, one sample at a time.
`Source/ClarionCore.h` mirrors it operation for operation: same order, same libm calls, FMA contraction off.
The two produce **identical bits**.

```bash
python3 -I reference/fit.py          # constants -> reference/fitted_constants.py + Source/ClarionConstants.h
python3 -I reference/conformance.py  # every manual figure (pass a sample rate to test others)
python3 -I reference/gen_refs.py     # writes refs/ (198 cases, ~45 MB) + refs/manifest.json with SHA-256s
./build/refcheck refs                # C++ core vs refs: every output sample and every LED word, bit for bit
./build/plugin_refcheck_artefacts/Release/plugin_refcheck ~/Library/Audio/Plug-Ins/VST3/Clarion.vst3 refs
                                     # the installed VST3, hosted like a DAW, vs refs, bit for bit
```

The 198 cases walk every code path:

- both models over the whole knob grid (5×5 at 48 kHz, 3×3 at 44.1/88.2/96 kHz);
- Function bypass;
- tones at every calibration frequency (50 Hz – 12 kHz) and level (−45 to +26 dBu), including into clipping;
- silence, impulses, DC, level bursts across the detector range, pink noise with drums, and sweeps;
- unlinked stereo with different settings per channel, linked stereo that ignores channel B's knobs;
- knob automation, rapid jumps, bypass toggling, model switching (including mid-fade), link toggling, and
  switching combined with bypass.

The checkers process each case in random block sizes (1–2048 samples) to prove the result doesn't depend
on the host's buffer size. Each case folder holds `in.wav` and `out.wav` (32-bit float, listenable),
`led.bin` and `case.txt`.

Two notes on bit-exactness:

- **Knob values are 32-bit floats**, because that's what every plugin host carries. The model quantises
  them the same way.
- **Results are bit-exact on the machine that generated `refs/`.** `exp`, `log`, `tan` and `tanh` come
  from the system maths library, so another OS or CPU can differ in the last bit. Regenerate `refs/` there
  and the checks hold again.

## Build

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DJUCE_DIR=/path/to/JUCE   # or omit JUCE_DIR to fetch JUCE 8.0.4
cmake --build build --target Clarion_VST3 Clarion_AU refcheck plugin_refcheck ui_snapshot
```

The 822's three-band split comes from [KobDSP](https://github.com/kevinoneill571-ux/KobDSP), a header-only
DSP library shared by these plug-ins. CMake uses a `KobDSP` checkout next to this folder if there is one (or
`-DKOBDSP_DIR=/path/to/KobDSP`), and otherwise downloads it.

The VST3 and AU are copied to `~/Library/Audio/Plug-Ins` automatically. In Ableton Live, rescan plugins
and Clarion appears under the VST3 or Audio Units folder for "Clarion".

## Trademarks

BBE, Sonic Maximizer and the BBE logo are trademarks of BBE Sound, Inc. Clarion is an independent model
built from publicly distributed user manuals. It is not affiliated with or endorsed by BBE Sound.
"822" and "462" refer to the hardware model numbers being modelled.

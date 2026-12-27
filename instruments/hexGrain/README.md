# hexGrain 0.4.1 — harmonic, registral and amplitude fields

**0.4.1 — patch organization only.** Readability revision: the visible grain and hexagram panel is unchanged. The sample controls, harmonic/registral/amplitude controls, cast buttons, file loader, and hexagram readouts are organized in named subpatches. Repeated parameter clamps and GUI updates use shared `hexGrain-param*` abstractions; all command ranges, defaults, local sample buffer, and signal paths remain intact.

The existing public message API and musical/DSP design are retained. All local buses are instance-scoped; no shared global controls are introduced. Static/model checks passed; live Pd GUI, DSP and CPU testing are still pending.

This is a separate revision of the CPU-optimized 0.3.0 instrument.
It retains six dedicated line engines and adds an amplitude hexagram,
three independent built-in yarrow casters, and a master volume. It is Pure Data Vanilla
only; no compilation, graphics libraries, or externals.

## Run it

1. Extract the entire folder to a new location. Do not merge files with earlier versions.
2. Open `hexGrain-ui~-help.pd` and enable DSP in Pd.
3. The help patch loads the original demo automatically by absolute path.
   Look for `hexGrain-loaded: source 132300 44100` in the Pd console.
   Use Reload demo or the file chooser if necessary.
4. Click **Cast** above any of the three hexagrams. Each button triggers its
   own instance of the physical-process castYarrow abstraction. Alternatively
   click one of the explicit example casting messages below the panel.
   Interrupt a transition with a new casting and watch the row indicators
   continue from the current values. No separate package is required.
5. Use the shared playback position slider, jitter, grain size and stereo
   spread controls. Set Density to 4–8 grains per line. Set Master pitch
   to a fractional semitone offset (-36 to +36). Master volume is an
   overall linear gain of 0–1, default 1. The help patch routes stereo to DAC with 0.5 gain.

Use [hexGrain-ui~] in your own compositions. Keep all abstractions together
or add the new folder to your Pd search path. The UI has one control inlet
and two audio outlets. All internal processing is hidden behind the
graph-on-parent panel. Its waveform is the single actual source table.

## Six sustained granulators

There are six complete variable-density (four to eight grains) instruments, one for each line of the
harmonic hexagram. This is not an eight-voice engine that hockets randomly
among six pitches. Each line engine has its own central pitch and register
field. Every grain in a line's train belongs to that line.

The six engines share one mono source file, one position control, grain
duration, jitter range, stereo spread amount, density, and master pitch. Every individual grain
has its own independent jitter realization, octave choice, and random stereo
position, latched at its onset. Pitch and octave remain constant within the
grain; future grains adopt the current field.

Each train contains D evenly staggered Hann-windowed grains (D=4..8).
The master phasor runs at 1000 / grain_size_ms Hz. For line i (0..5)
and voice j (0..D-1), phase = wrap(master + i/(6D) + j/D). All 6D grain
onsets are evenly interleaved. At D=4, 24 voices run; at D=8, 48 run.
The other allocated voices have their entire DSP graph disabled using
switch~, rather than simply multiplying their output by zero. The
instrument briefly fades down (20 ms), switches density after 25 ms,
then fades back up (20 ms) so the phase-offset reconfiguration does
not produce a hard discontinuity.

Stereo gain remains equal-power, with independent uniformly random
positions within [-spread,+spread]. Each line is normalized by 2/D,
the sum of the six lines by 1/6. This keeps nominal overlap gain
unchanged for every density. Native Pd sqrt~ replaces the former
two per-sample panning expressions, preserving the same gain law.

## CPU optimization

In v0.2.0 every grain continuously recalculated pitch exponentiation
and the legal jitter/read range at the audio sample rate. Now a
single event-driven controller for each complete line recalculates
those quantities only when the harmonic fraction or shared control
value changes. It computes the lower register's raw read span once;
the upper raw span is twice that span. Both registers have centrally
computed, clipped sample bounds and random-jitter center/radius.
Register probabilities become simple thresholds once per line update.

The individual audio-rate grain readers only choose an octave and
combine the shared geometry constants with uniform random noise.
They latch their selected read span and position at a falling phase
edge, retaining the baseline Hann window and legacy-compatible
sample-read onset handling. No voice performs audio-rate exponentiation
or recalculates its legal jitter bounds.

The 5 ms harmonic field update rate remains the same, but at steady
pitch the geometry is not recomputed. At 44.1 kHz and density 8 the
former 48 pow evaluations per sample (~2.12 million per second) are
replaced by at most about 1,200 line-level pow evaluations per second
during a changing harmonic trajectory (plus shared parameter edits).
These are operation-count estimates, not measured CPU benchmarks.

The playhead now describes a shared actual location within the sample, not
a ratio of each voice's differently sized legal start interval. Each reader
clamps its nominal center to the latest safe start if its requested span
would run past the end. Random jitter remains constrained to the legal
start range. Loading is still read -resize with no patch-level maximum.
As in 0.1.0, a long grain/high pitch with a very short loaded sample can
have its read span clipped, limiting its actual transposition.

## Three independent fields

Each hexagram is six states read from bottom to top:

| State | Line | Initial fraction | Final fraction |
|---|---|---:|---:|
| 0 | stable broken | 1 | 1 |
| 1 | stable solid | 0 | 0 |
| 2 | changing broken x | 0 | 1 |
| 3 | changing solid o | 1 | 0 |

For all three fields, when a new casting occurs:

1. Cancel any running transition/mutation and capture the actual current
   six fractions.
2. Transition each fraction from its currently held value to the new
   casting's initial fraction.
3. Mutate each changing line from that initial fraction toward its final
   fraction. Stable lines simply remain at their destinations.

Interruption of either stage starts a fresh transition from the actual
current values; no return to zero or snap to the new initial chord.
Transitions and mutations are independent per hexagram. Set times in ms,
0–3600000; default transition 5000 and mutation 10000 for each. Curvature
is independent for each field, range -8..8, default linear (0). Negative
is fast initially, positive slow initially. The duration and curve settings
are captured at the start of each casting and used in both stages.
A zero duration intentionally makes that stage immediate.

### Harmonic field

The pitch fraction q slides between each corresponding pair of pitches.
Line i, indexed from zero, has a central transposition of 2*i + q semitones.

| Line | Solid | Broken |
|---|---|---|
| 1 | C (0) | C# (1) |
| 2 | D (2) | D# (3) |
| 3 | E (4) | F (5) |
| 4 | F# (6) | G (7) |
| 5 | G# (8) | A (9) |
| 6 | A# (10) | B (11) |

C means the source sample's original playback pitch, not a detected
absolute tuning. The harmonic display shows the current central
transposition, before octave displacement. Its state glyph and pitch
label describe the incoming casting, while the slider and number indicate
the actual continuously evolving field.

### Registral field

Each line has two possible octave displacements:

| Line | Solid / lower | Broken / upper |
|---|---:|---:|
| 1 | -2 | -1 |
| 2 | -1 | 0 |
| 3 | 0 | +1 |
| 4 | -2 | -1 |
| 5 | -1 | 0 |
| 6 | 0 | +1 |

For register fraction r, each new grain in that line independently
chooses the upper octave with probability r, otherwise the lower.
Stable endpoints use their respective octave with certainty. Changing
lines gradually redistribute grains between octaves instead of glissing
through intervening pitches. During a transition between registral
castings, the probability itself morphs from the current value to the
entry value. Its display reads percent chance of the upper octave.

Thus the total transposition of a grain is
    masterpitch + 2*i + q + 12*(i mod 3 - 2 + upper_choice)
The central pitches remain six distinct pitch classes even while their
octave populations redistribute. A stable all-solid initial field
spans nearly three octaves. All three fields initially have six solid lines. Master pitch defaults to 0
semitones and adds the same transposition to every line and register.
Its changes are adopted at the next grain onset. The hexagram numbers
continue to describe their relative central pitches.

The three fields update every 5 ms; each graphical indicator updates at
about 30 fps, also with DSP off.

### Amplitude field

The third hexagram independently shapes the gain of each complete line's
eight-grain (or reduced-density) stereo stream. It uses the same evolving
fraction q as the harmonic and registral fields, with inverted mapping:

| State | Meaning | Initial gain | Final gain |
|---|---|---|---|
| 0 | stable broken | minimum | minimum |
| 1 | stable solid | maximum | maximum |
| 2 | changing broken | maximum | minimum |
| 3 | changing solid | minimum | maximum |

Gain = maximum + (minimum - maximum) * q. The minimum and maximum
controls accept 0..1 (defaults 0.2 and 1). Internally the two bounds are
sorted, so the lower number is always the quieter endpoint even if the
entered settings are reversed. Set minimum gain to 0 to allow a line
to become silent. The hexagram row shows the target line state and
current linear gain (not decibels). The line's amplitude is applied to
the summed stereo grain train via a short 15 ms signal ramp, so changes
at control-rate ticks do not create clicks. This keeps the work at six
line envelopes, not 48 independent signal envelopes.

The master volume follows the sum of the six line outputs and is ramped
over 20 ms. Volume 0 is silence; 1 leaves the normalized mix unchanged.
The original help patch still uses an additional 0.5 audition gain.
Muting a line via its amplitude field preserves its running DSP and
pitch/phase evolution; it is not an additional voice-disable control.

### Built-in yarrow casting

Each field now has a separate [castYarrow] instance, with its own
pseudorandom stream. The Cast buttons trigger the actual simulated
50-stalk procedure: separate one, split the remaining 49, remove one
from the right, count each heap in fours, and repeat three times per
line. A complete hexagram requires 18 operations. The random cuts are
balanced across the four possible remainders, preserving the conventional
6/7/8/9 outcome probabilities of 1/16, 5/16, 7/16, 3/16. The bundled
abstractions are copied unchanged from the separate castYarrow project.
The three castings are independent and manual; the built-in casters do
not schedule automatic recast intervals. External control from _hex
remains available.

## Messages

Shared controls:

    open
    read demo.wav
    size 100
    position 0.5
    jitter 100
    spread 1
    density 4
    density 8
    masterpitch -12
    masterpitch 0
    mastervolume 0.8

Harmonic controls:

    hex 1365
    lines 1 2 0 3 0 1
    transition 5000
    trajtime 10000
    trajcurve 0
    castharm

Registral controls:

    reghex 2730
    reglines 2 1 3 0 2 3
    regtransition 15000
    regtrajtime 30000
    regtrajcurve 0
    castreg

Amplitude controls:

    amphex 1365
    amplines 1 2 0 3 0 1
    amptransition 10000
    amptrajtime 30000
    amptrajcurve 0
    ampmin 0.2
    ampmax 1
    castamp

Each packed input is a 12-bit integer 0–4095, bottom pair least
significant. Each six-state list starts at the bottom. The corresponding
numeric states are clipped/truncated to 0..3; wrong-length lists are
ignored. You can also connect three external [castYarrow] objects via [hex $1(,
[reghex $1(, and [amphex $1( messages directly to this instrument.

For arbitrary paths containing spaces use the Open file button or one
Pd symbol. For the standalone DSP engine [hexGrainTrain~ arrayname],
the first two outlets are sound, third outlet carries:
    harmonic lines <6 states>
    harmonic values <6 fractions>
    registral lines <6 states>
    registral values <6 fractions>
    amplitude lines <6 states>
    amplitude values <6 fractions>
The values are bottom-up 0..1 fractions, not absolute pitches.
Use the same source <frames> <sample-rate> input as 0.1.0 if loading the
buffer outside the UI.

## Source layout

- hexGrain-ui~: visible three-field GOP panel and shared loading/control.
- hexGrainTrain~: master clock and six complete line engines.
- hexGrainLine~: one train of up to eight active phase-offset voices.
- hexDensity: fades and broadcasts density.
- hexLineGeometry / hexGeometry / hexBounds: once-per-line control-rate
  geometry and jitter-limit calculation.
- hexGrainVoice~: jittered grain reader with independent stereo position.
- hexGrainRead~: inexpensive octave selection, independent jitter and
  latched read span.
- hexMorphField: generic interruptible transition + mutation engine.
- hexDecode / hexDigit / hexState: four-state decoder.
- hexEndpoints / hexMorphValue: endpoint mapping and segment interpolation.
- hexLine / regHexLine / ampHexLine: three kinds of GOP row.
- hexAmpMap / hexLineAmplitude: shared gain mapping and one amplitude ramp per line.
- castYarrow / yarrowLine / yarrowRound / yarrowCount: bundled physical-process casters.
- grainFile-loader: unchanged from the working 0.1.0 loader, retaining
  absolute demo path tracing, resizable buffer and mute-on-load behavior.

## Validation

Run `python3 check_patches.py` from the folder. Static patch graph checks,
all 4096 packed castings, density 4–8 phase interleaving, 30,000 interrupted
transition/mutation simulations, pitched read-index checks and 50,000
control-rate geometry equivalence/master transposition checks were run,
plus 30,000 amplitude/master gain checks and exhaustive yarrow cut enumeration. The script checks a mathematical model and the serialized
Pd patch topology; it is not a substitute for auditioning or rendering the
actual patch. Pd is not installed in the build environment so please
test it on your Mac. For CPU comparison, first load the same sound file
and use density 8, master pitch 0, and the same grain controls as v0.3.0;
then reduce density to 4 and compare Pd’s CPU load. Report any console
errors or DSP overload.

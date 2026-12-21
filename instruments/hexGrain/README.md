# hexGrain 0.2.0 — six dedicated granular pitch streams

This is a new, separate version of the tested 0.1.0 eight-grain instrument,
with both harmonic and registral hexagrams visible. It is Pure Data Vanilla
only; no compilation, graphics libraries, or externals.

## Run it

1. Extract the entire folder to a new location. Do not merge files with v0.1.0.
2. Open `hexGrain-ui~-help.pd` and enable DSP in Pd.
3. The help patch loads the original demo automatically by absolute path.
   Look for `hexGrain-loaded: source 132300 44100` in the Pd console.
   Use Reload demo or the file chooser if necessary.
4. Click different example casting messages for the harmonic and registral
   fields. Interrupt a transition with a new casting and watch the row
   indicators continue from the current values.
5. Use the shared playback position slider, jitter, grain size and stereo
   spread controls. The help patch routes stereo to DAC with 0.5 gain.

Use [hexGrain-ui~] in your own compositions. Keep all abstractions together
or add the new folder to your Pd search path. The UI has one control inlet
and two audio outlets. All internal processing is hidden behind the
graph-on-parent panel. Its waveform is the single actual source table.

## Six sustained granulators

There are six complete eight-grain instruments, one for each line of the
harmonic hexagram. This is not an eight-voice engine that hockets randomly
among six pitches. Each line engine has its own central pitch and register
field. Every grain in a line's train belongs to that line.

The six engines share one mono source file, one position control, grain
duration, jitter range, and stereo spread amount. Every individual grain
has its own independent jitter realization, octave choice, and random stereo
position, latched at its onset. Pitch and octave remain constant within the
grain; future grains adopt the current field.

Each train contains eight evenly staggered Hann-windowed grains. The master
phasor runs at 1000 / grain_size_ms Hz. For line i (0..5) and voice j
(0..7), the phase is wrap(master + i/48 + j/8), so all 48 grain onsets are
interleaved, while each line has eight overlapping grains at its assigned
pitch. Stereo gain is equal-power, with independent random position within
[-spread,+spread]. Each line's output is normalized by 1/4, and the sum of
six lines by 1/6, preventing clipping from fully correlated input. (The
result may be quieter than the original single train, depending on source.)

The playhead now describes a shared actual location within the sample, not
a ratio of each voice's differently sized legal start interval. Each reader
clamps its nominal center to the latest safe start if its requested span
would run past the end. Random jitter remains constrained to the legal
start range. Loading is still read -resize with no patch-level maximum.
As in 0.1.0, a long grain/high pitch with a very short loaded sample can
have its read span clipped, limiting its actual transposition.

## Two independent fields

Each hexagram is six states read from bottom to top:

| State | Line | Initial fraction | Final fraction |
|---|---|---:|---:|
| 0 | stable broken | 1 | 1 |
| 1 | stable solid | 0 | 0 |
| 2 | changing broken x | 0 | 1 |
| 3 | changing solid o | 1 | 0 |

For both fields, when a new casting occurs:

1. Cancel any running transition/mutation and capture the actual current
   six fractions.
2. Transition each fraction from its currently held value to the new
   casting's initial fraction.
3. Mutate each changing line from that initial fraction toward its final
   fraction. Stable lines simply remain at their destinations.

Interruption of either stage starts a fresh transition from the actual
current values; no return to zero or snap to the new initial chord.
Transitions and mutations are independent per hexagram. Set times in ms,
0–3600000; default transition 5000 and mutation 10000 for both. Curvature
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
    2*i + q + 12*(i mod 3 - 2 + upper_choice)
The central pitches remain six distinct pitch classes even while their
octave populations redistribute. A stable all-solid initial field
spans nearly three octaves. Both fields initially have six solid lines.

The two fields update every 5 ms; each graphical indicator updates at
about 30 fps, also with DSP off.

## Messages

Shared controls:

    open
    read demo.wav
    size 100
    position 0.5
    jitter 100
    spread 1

Harmonic controls:

    hex 1365
    lines 1 2 0 3 0 1
    transition 5000
    trajtime 10000
    trajcurve 0

Registral controls:

    reghex 2730
    reglines 2 1 3 0 2 3
    regtransition 15000
    regtrajtime 30000
    regtrajcurve 0

Each packed input is a 12-bit integer 0–4095, bottom pair least
significant. Each six-state list starts at the bottom. The corresponding
numeric states are clipped/truncated to 0..3; wrong-length lists are
ignored. You can connect two independent [castYarrow] objects (from the
separate castYarrow package) via [hex $1( and [reghex $1( messages directly to
this instrument.

For arbitrary paths containing spaces use the Open file button or one
Pd symbol. For the standalone DSP engine [hexGrainTrain~ arrayname],
the first two outlets are sound, third outlet carries:
    harmonic lines <6 states>
    harmonic values <6 fractions>
    registral lines <6 states>
    registral values <6 fractions>
The values are bottom-up 0..1 fractions, not absolute pitches.
Use the same source <frames> <sample-rate> input as 0.1.0 if loading the
buffer outside the UI.

## Source layout

- hexGrain-ui~: visible two-field GOP panel and shared loading/control.
- hexGrainTrain~: master clock and six complete line engines.
- hexGrainLine~: one train of eight phase-offset voices.
- hexGrainVoice~: jittered grain reader with independent stereo position.
- hexGrainRead~: dedicated pitch, probabilistic octave and latched read span.
- hexMorphField: generic interruptible transition + mutation engine.
- hexDecode / hexDigit / hexState: four-state decoder.
- hexEndpoints / hexMorphValue: endpoint mapping and segment interpolation.
- hexLine / regHexLine: harmonic and registral GOP rows.
- grainStart~: common position and bounded independent jitter.
- grainFile-loader: unchanged from the working 0.1.0 loader, retaining
  absolute demo path tracing, resizable buffer and mute-on-load behavior.

## Validation

Run `python3 check_patches.py` from the folder. Static patch graph checks,
all 4096 packed castings, 48-voice phase interleaving, 30,000 interrupted
transition/mutation simulations and 30,000 register and pitched read-index
checks were run. The script checks a mathematical model and the serialized
Pd patch topology; it is not a substitute for auditioning or rendering the
actual patch. Pd is not installed in the build environment so please
test it on your Mac and report any error console messages or DSP overload.

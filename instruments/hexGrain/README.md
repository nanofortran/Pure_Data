# hexGrain~ 0.1.0 — eight-grain hexagram instrument

A new branch of the tested grainVoice baseline. Pure Data Vanilla only;
no compilation, package installation, or external graphics libraries.
The original mono granulator is unchanged.

## Run it

1. Unzip the archive; keep all the included patches and demo.wav together.
2. Open `hexGrain-ui~-help.pd` in Pure Data.
3. The demo is loaded from the help patch folder using pdcontrol.
   If necessary click Reload demo or Open file. The Pd console prints
   the demo path, soundfiler read arguments, and a successful
   hexGrain-loaded: source <frames> <sample-rate> message.
   Enable DSP in Pd's Audio menu to hear the demo. The help patch
   attenuates each channel to 0.2 before DAC.
4. Click a casting message underneath the panel. Try
   `lines 1 2 0 3 0 1` to see an ascending changing broken line and a
   descending changing solid line at the same time.
5. Use Open file to choose your own sample. The grain position slider
   scrubs the center of the legal read-start range.

From the extracted folder, you can also run:

    pd -path . hexGrain-ui~-help.pd

Create [hexGrain-ui~] in your own patch. One message inlet, two audio
outlets (left and right). All internal processing is behind the
graph-on-parent panel. The waveform and six row abstractions belong
to this instance; multiple instruments are independent.

## Panel

- Grain size (ms): 10 to 2000. Default 100.
- Jitter (ms): random read-start offset of up to +/- this value on
  each grain, restricted to the legal buffer interval. Default 0.
- Grain position: 0 to 1. Linked to the waveform position slider.
- Stereo spread: 0 to 1. Default 0.
- Mutation (ms): duration of the next casting's pitch trajectories.
  Default 10000, range 0 to 3600000.
- Curvature: shape of the next casting's trajectories. Default 0
  (linear), range -8 to 8. Negative = fast initial movement;
  positive = slow initial movement.
- Hexagram: six native canvas graphics, read bottom to top.
  x marks a changing broken line, o marks a changing solid line.
- Pitch: stable note name or changing pair (for example C>C#).
  These are reference names: C means the original playback pitch,
  not a detected absolute pitch in the recording.
- Trajectory: the marker travels from the lower member of the pitch
  pair (left) to the upper member (right), or vice versa.
- Semitones: current fractional transposition for each line,
  rounded to hundredths in the display. The trajectory and number
  indicators are display-only; clicking them does not control pitch.

The visual field works without DSP. The harmonic field updates at
5 ms intervals during mutations and the graphical pitch status is
sampled at approximately 30 frames per second. No remote graphics
process is necessary.

## Messages

Send messages to the left inlet of [hexGrain-ui~]:

    open
    read demo.wav
    size 100
    position 0.5
    jitter 100
    spread 1
    trajtime 10000
    trajcurve 0
    lines 1 2 0 3 0 1
    hex 1365

Use the Open button for paths containing spaces, or provide a single
Pd symbol. The loader uses soundfiler read -resize, with no
patch-imposed buffer size cap. Actual file size is limited by Pd
and system memory. Stereo input files are read as mono (first
channel), then spatialized by the grains. The loader fades out before
loading and fades in on success.

## Hexagram encoding for _hex

The first state corresponds to the bottom line. State codes:

| state | binary | line | start | end |
| --- | --- | --- | --- | --- |
| 0 | 00 | stable broken | upper pitch | upper pitch |
| 1 | 01 | stable solid | lower pitch | lower pitch |
| 2 | 10 | changing broken | lower pitch | upper pitch |
| 3 | 11 | changing solid | upper pitch | lower pitch |

| bottom-up line | solid (lower) | broken (upper) |
| --- | --- | --- |
| 1 | C (0) | C# (1) |
| 2 | D (2) | D# (3) |
| 3 | E (4) | F (5) |
| 4 | F# (6) | G (7) |
| 5 | G# (8) | A (9) |
| 6 | A# (10) | B (11) |

`lines` takes six numeric states. Individual values are clipped to
0–3 and truncated to integers; lists of the wrong length are ignored.
`hex` takes a packed integer 0–4095 where the bottom pair is the
least significant pair: state_i = floor(hex / 4^i) mod 4, i=0...5.

Examples:
- hex 0: all stable broken.
- hex 1365: all stable solid.
- hex 2730: all changing broken (rising).
- hex 4095: all changing solid (falling).

The default field is all stable solid. A new casting restarts
the trajectories immediately from their respective initial pitches;
duration and curvature are captured at that cast and apply to all
changing lines. Existing grains retain the pitch chosen at onset.
Trajectories remain at their destination after completion.

## DSP and stereo spread

The eight copies of hexGrainVoice~ share a phase-locked phasor,
staggered by voice_index/8 and wrapped to 0–1. Each onset independently
chooses one of the six currently displayed pitches with equal
probability. The grain retains that pitch throughout its duration;
changing lines modify the pitch field for future grains, rather than
glissing individual already-sounding grains.

For transposition p (semitones), playback multiplier = 2^(p/12).
The selected ratio modifies the read span, not the phasor duration or
Hann envelope. As in the baseline, a span too large for the loaded
file is clamped to protect the interpolation window, so a very short
file combined with long, high-pitched grains can limit the actual
transposition. Size changes may temporarily alter active grain
playback speed because the shared phasor changes immediately.

Each grain also chooses a fresh position uniformly within
[-spread,+spread] and holds it until its next onset. For the held
position v, left gain = sqrt((1-v)/2), right gain = sqrt((1+v)/2).
At spread 0 the two channels are identical (centered mono at
equal-power gain); at spread 1 the full stereo range is available.
This is an independent random distribution, not a fixed placement
of the eight voices. Each channel is normalized by 1/4, as in the
mono baseline.

The tested grainStart~ abstraction is copied unchanged from the baseline.
The grainFile-loader abstraction retains its tested load/fade logic and
adds a console print of the outgoing soundfiler message. The reader's legacy-compatible
tabread4~ onset inlet still receives a control float, not a signal.

## Source organization

- hexGrain-ui~.pd — panel, file loading and scoped control buses.
- hexGrainTrain~.pd — standalone engine (argument = mono sample array,
  one message input, stereo signal outputs, third outlet for status
  messages `lines ...` and `pitches ...` in bottom-up order).
- hexField.pd — casting, pitch table, trajectory and status.
- hexDigit.pd / hexState.pd / hexPitch.pd — small control helpers.
- hexLine.pd — reusable graph-on-parent row of the hexagram.
- hexGrainVoice~.pd — phase offset and independent stereo spread.
- hexGrainRead~.pd — Hann-windowed sample reader, pitch and jitter.
- grainFile-loader.pd / grainStart~.pd — baseline helpers (loader includes diagnostics).

## Validation

`python3 check_patches.py` checks patch graph connections, known signal
and message ports, separator serialization, all 4096 hexagram encodings,
mutation endpoints/directions/curvature, overlap gain, stereo power,
and 30,000 random pitched sample-index and jitter bounds cases.
No installed Pd runtime was available in the build environment, so the
actual audio output, fonts, graph-on-parent rendering and native GUI
updates still need testing in your local Pd installation.

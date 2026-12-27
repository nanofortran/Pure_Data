# windFlow~ 0.1.1 — ADSR, 64 independent grain clocks, autonomous drift, hexatonic trajectories and DSP sleep

**0.1.1 — patch organization only.** Readability revision: command dispatch, strike/envelope settings, sample loader, grain settings, hexatonics, density/sleep, per-strike variation and autonomous drift are named subpatches. The voice has dedicated density/sleep, duration and pan-drift control sections. Local `$0-clean-...` buses link control sections synchronously; the oscillator/voice bank, switch~, stereo mix and diagnostic signal outputs retain explicit connections.

The existing public message API and musical/DSP design are retained. All local buses are instance-scoped; no shared global controls are introduced. Static/model checks passed; live Pd GUI, DSP and CPU testing are still pending.

A continuous audio-rate granular sampler with a wind-actuated ADSR gesture
envelope. Separate from windGrain~ (which starts grains on bangs).
Pure Data Vanilla only; no compilation or external libraries.

## Try the instrument

Extract the ZIP and keep all nine Pd files in the same directory. From there:

    pd -path . windFlow~-help.pd

The help patch loads an original synthetic demo.wav. Enable DSP, then click
bang or strike. Audition opens the envelope independently of wind strikes.
Click open to choose a sound file, or send read followed by a filename.
In your own patch, [windFlow~] begins silent and unloaded. The first two
outlets are stereo audio; the third is the gesture envelope (0–1); the
fourth is the independent normalized scan cursor; the fifth is the normalized
changing-line pitch trajectory progress (0–1); the sixth is a control
outlet reporting whether the grain engine is awake (0 or 1). The sample is loaded
into an instance-specific mono buffer (first channel of a multichannel file).

## Signal architecture

Each of the 64 cloned voices owns its own audio-rate [phasor~], running
at 1000 / voice_duration_ms Hz. Each voice chooses its duration
independently at each strike, according to the strike's selected base size
and the sizespread setting; sizedrift then slowly changes that duration
around its strike-selected value. Its phasor drives both sample indexing and a
Hann (Hanning) grain window:

    window = 0.5 - 0.5 * cos(2 * pi * phase)

Per-channel summed Hann weights normalize the combined signal, with a
floor of 1 so low overlap preserves individual grain fades. No message-rate
grain triggers are used. Inactive clone heads are DSP-disabled.
When voices wake, initial phases are staggered by voice index / density;
their different frequencies then naturally drift apart.

A separate shared audio-rate phasor scans the source independently of
each grain clock. A strike selects a new scan position, scan rate, common
base grain size, direction and other gesture parameters according to the
variation settings, then each head independently chooses its own grain
size. In hex mode, the selected line and its trajectory determine each
head's playback pitch. Already-running grain clocks are not reset on a
strike; the scan cursor is reset to the selected position. Read heads adopt
new read spans and start positions at their next grain boundaries.
Changing size or sizespread changes their local clock frequencies
immediately. Autonomous duration drift updates clocks in 100 ms steps.
Read span updates at the next grain boundary, so changes in clock frequency
can briefly shift pitch of grains already underway. Keep duration drift slow
relative to grain length for the most stable hexatonic pitches.

The entire continuous stereo texture is shaped by ONE strike-actuated ADSR.
Successive strikes retrigger from the current envelope amplitude (sampled
at DSP block resolution). They do not layer separate ADSR gestures.
### Automatic DSP sleep

By default, each cloned grain head has its own [switch~]. When the gesture
ends, all heads stop doing their DSP calculations. A new strike wakes only
the number of heads selected by density, before opening the envelope.
The shared scan cursor and pitch trajectory clock continue running even
when the heads are asleep. The local grain phasors sleep along with their
voices. On wake, each voice begins at its staggered initial phase and
refreshes its sample-and-hold read parameters.

| Message | Meaning |
|---|---|
| sleep 1 | Automatically disable grain-head DSP after the ADSR (default) |
| sleep 0 | Keep density-selected grain heads running continuously, even at silence |

The engine requests sleep 20 ms after the scheduled ADSR end, allowing
the signal ramp to finish. Individual heads fade their gains over 100 ms
and switch DSP off 120 ms after their gain is requested to reach zero.
Retriggering cancels pending sleep and voice-off timers. Audition 1 holds
the voices awake; audition 0 and stop close the envelope over 30 ms and
then request sleep after the same 20 ms guard. The sixth outlet reports
the engine awake command 1 / asleep command 0 (as a float); the first five
outlets are unchanged. The autonomous modulators stop when the engine
sleeps, and restart from zero deviation when it wakes.
This switches only the individual grain voices, not Pd's global DSP.

## Density

| Message | Meaning |
|---|---|
| density 1 | Base count of one read head (centered with pandrift 0) |
| density 16 | Base count of 16 read heads (default) |
| density 64 | Maximum base count |
| voices 32 | Alias for density |

Density is a base count, rounded to an integer from 1 to 64. With
autonomous density drift, the effective density can be fractional; e.g.,
16.4 means 16 full-weight heads plus a seventeenth head at 0.4 gain.
The count is limited to 64. Each head independently fades toward its
target weight over 100 ms and switches DSP off 120 ms after the target
weight becomes zero. This replaces the earlier whole-cloud density fade,
so drift does not repeatedly dip the entire sound. Already-running heads
keep their phases. Window normalization also includes these weights.

With sizedrift and sizespread zero, density 64 and size 120 yield about
533 grain onsets/sec. With independent durations the total onset rate
is the sum of the running clocks' frequencies. Start with 8–16 heads and
increase as desired; 64 heads uses more CPU. There is no limiter.

## Gesture ADSR

All controls go into the one message inlet.

| Message | Meaning | Default / range |
|---|---|---|
| bang | Start a new gesture at full velocity | |
| strike 0.8 | Start a gesture at normalized amplitude 0.8 | 0–1 |
| bare float | Same as strike | 0–1 |
| eventtime 1600 | Total event duration in ms | 1600; 1–3600000 (one hour) |
| duration 1600 | Alias for eventtime | |
| sustain 25 | Sustain *duration*, percent of total event duration | 25; 0–100 |
| sustainlevel 0.55 | Sustained amplitude as a fraction of strike velocity | 0.55; 0–1 |
| attack 120 | Relative attack time weight | 120; 0–60000 |
| decay 180 | Relative decay time weight | 180; 0–60000 |
| release 1200 | Relative release time weight | 1200; 0–60000 |
| audition 1 | Open amplitude envelope over 30 ms; keep open | 0 or 1 |
| audition 0 | Close amplitude envelope over 30 ms | |
| stop | Fade the gesture to silence over 30 ms | |

Strike velocity sets the peak amplitude. Sustain level is multiplied by
that velocity. A zero strike doesn't trigger. For total event time T and
sustain percent S:

    sustain_ms = T * S/100
    remainder  = T - sustain_ms
    actual_attack  = remainder * attack / (attack + decay + release)
    actual_decay   = remainder * decay / (attack + decay + release)
    actual_release = remainder * release / (attack + decay + release)

Thus changing sustain does not change total time; attack/decay/release
share the remaining time in proportion to their weights. If all three
weights are zero, the residual is split equally. Sustain at 100% gives
instantaneous A/D/R transitions; zero weights produce zero-time stages
and may click. For exact programmed proportions set strikerelease 0;
that variation otherwise randomizes the release *weight*. Set striketime 0
(default) to ensure the event lasts exactly the specified time.

Example: eventtime 2000, sustain 40, attack 120, decay 180, release 1200,
strikerelease 0 gives A=96 ms, D=144 ms, S=800 ms, R=960 ms.

### Selectable curves

| Message | Shape of each A/D/R stage |
|---|---|
| curve linear | Linear ramp (default) |
| curve exponential | Normalized exponential |
| curvature 3 | Exponential curvature (-8 to +8); 0 = linear |
| curve cosine | Smooth raised-cosine transition |
| curve custom | Interpolated user-defined curve |
| curvepoints 0.05 0.2 0.65 0.9 | Interior normalized custom curve control points |

Curves shape the progress of each A/D/R segment, not the final amplitude,
so sustain amplitude is identical for all curve choices. A positive
exponential curvature starts slowly and accelerates; negative curvature
starts quickly and decelerates. Raised cosine has flat slopes at both ends.
Custom points are uniformly spaced in normalized time; endpoints 0 and 1 and
interpolation guard points are added automatically. Values are output-clipped
to 0–1. Nonmonotonic interior points deliberately create ripples in the
stage trajectory. Change curvepoints while silent to avoid a sudden amplitude
change. Curve selection and curvature take effect at the next gesture or
audition. Every stage uses the same selected curve; grain Hann windows
remain independent and unchanged.

## Grain stream

| Message | Function | Default / range |
|---|---|---|
| size 120 | Base grain duration in ms | 120; 10–2000 |
| sizespread 0.3 | Independent per-voice duration variation, as a fraction of selected event size | 0.3; 0–0.95 |
| position 0.5 | Base normalized source start position | 0.5; 0–1 |
| pitch 0 | Base playback pitch offset / harmonic root in semitones | 0; -36 to +36 |
| rate 1 | Signed playback ratio within each grain | 1; magnitude 0.125–8 |
| direction 1 | Base grain direction (negative reverses) | +/-1 |
| scan 0.08 | Source cursor velocity in normalized file lengths/sec | 0.08; -4 to +4 |
| spray 0.12 | Per-grain position jitter | 0.12; 0–1 |
| pitchspread 2 | Per-grain pitch jitter in semitones (free-pitch mode only) | 2; 0–12 |
| spread 0.8 | Stereo width (0 mono; 1 widest) | 0.8; 0–1 |
| level 0.65 | Master output gain | 0.65; 0–1 |
| read filename.wav | Load a sample and close the envelope | |
| open | Choose file | |

### Independent durations

For example, send size 120, strikesize 0, sizespread 0.3 to give each
voice an independent duration in the 84–156 ms range. Each voice chooses
a new base duration at every strike; sizedrift modifies it throughout the
gesture. Set sizedrift 0 for the earlier fixed-per-gesture behavior.
Set both sizespread and sizedrift to zero to give all voices equal periods. Duration is
limited to 10–2000 ms. strikesize controls the common base variation
between strikes; sizespread controls the variation between voices within
a strike. Thus the two variations can be used together or separately.

The local duration is used both to set the phasor frequency and to compute
the sample span latched when a grain starts. This makes the pitch
transposition independent of grain length at steady state.

Rate magnitude sets pitch: pitch 0 = |rate| 1; pitch -12 = |rate| 0.5;
pitch 12 = |rate| 2. Rate -1 plays each grain backwards at its original
speed. Rate zero is ignored. Scan is independent from individual grain
direction and pitch: scan 0.1 traverses the legal start range in ten
seconds, scan -0.1 traverses backwards, scan 0 holds position when scandrift
is disabled. The cursor
wraps at either end. Its current phase is on outlet 4.

## Autonomous variation

These processes evolve during a long ADSR rather than waiting for another
netChimes strike. All time values are milliseconds. Each walker chooses
an independent uniformly random target between -range and +range and
moves linearly toward it over the requested time. This is not a periodic
LFO. A control-rate [line] interpolates at 100 ms intervals; scan speed,
stereo gains and density gains have additional audio-rate smoothing.

| Range message | Time message | Meaning |
|---|---|---|
| sizedrift 0.2 | sizedrifttime 15000 | Each voice's duration varies by +/-20% about its strike-selected base, independently |
| scandrift 0.04 | scandrifttime 30000 | Shared scan speed varies by +/-0.04 file lengths/sec about the selected event speed |
| densitydrift 3 | densitydrifttime 45000 | Effective voice count wanders +/-3 heads around base density |
| pandrift 0.5 | pandrifttime 20000 | Independent stereo movement +/-0.5 pan units around each voice's initial position |

Defaults are as shown. Range limits: sizedrift 0–0.95, scandrift 0–4,
densitydrift 0–63, pandrift 0–1. All four target times are limited to
1000–3600000 ms (one second to one hour). Time edits apply to the next
target; changing a range immediately rescales the current deviation.
Final duration, scan velocity, density and pan are bounded to
10–2000 ms, -4 to +4 file lengths/sec, 1–64 voices, and -1 to +1,
respectively.

The deterministic starting pan positions are distributed across the stereo
field (voice 0 is centered). Each currently active voice has its own size
and pan walkers. Global scan and density walkers are shared. The existing
spread control still sets overall stereo width. Harmonic pitch assignment
and pitch trajectories are unchanged; slow duration modulation may introduce
small temporary pitch deviations inside a grain because sample spans latch
at the grain boundary.

Set any range to 0 to disable the corresponding process. Use autonomy 0 to
disable all four at once, and autonomy 1 to restart them with their configured
ranges and times. This leaves the per-strike and per-grain variation intact.
Sleep stops the walkers and removes their offsets; when the engine wakes
they begin new independent glides from zero. With sleep 0, they remain active
even when the envelope is at zero.

### Example: five-minute evolving drone

Send these as individual messages (or as a comma-separated Pd message):

    eventtime 300000
    attack 20
    decay 15
    sustain 50
    sustainlevel 0.7
    release 40
    strikerelease 0
    striketime 0
    density 24
    densitydrift 8
    densitydrifttime 45000
    size 200
    sizespread 0.3
    sizedrift 0.25
    sizedrifttime 20000
    scan 0.01
    strikescan 0
    scandrift 0.03
    scandrifttime 60000
    pandrift 0.5
    pandrifttime 30000
    autonomy 1
    bang

This produces a 40-second attack, 30-second decay, 150-second sustain and
80-second release. Scan can reverse direction, and effective density can
wander between 16 and 32. The internal evolution continues throughout
the gesture. All grain-head DSP is suspended automatically afterward
when sleep 1 is set.

## Six-line harmonic fields

Hex mode is enabled by default. Two independent hexatonic scale lists
contain six semitone offsets from the source sample's original pitch.
They are editable at runtime and their elements correspond to hexagram
lines in bottom-to-top order. Defaults are examples, not prescribed scales:

    scale1 0 2 4 6 8 10
    scale2 0 2 3 5 7 9

Scale 1 is the **broken/yin** field; scale 2 is the **solid/yang** field.
The fields are not automatically transposed copies. Each head has a fixed
line assignment: zero-based head number modulo 6. With effective density 6 or
higher every line is represented; 64 heads distribute 11/11/11/11/10/10.

The four line states (two-bit encoding, bottom line in the least significant
pair) have the following pitch behavior. Let g be the independently shaped
0–1 pitch trajectory and r the root transpose:

| State | Bits | Pitch in semitones |
|---|---|---|
| Stable broken / yin | 00 | r + scale1[line] |
| Stable solid / yang | 01 | r + scale2[line] |
| Changing broken | 10 | r + scale1[line] - 1 + g |
| Changing solid | 11 | r + scale2[line] - g |

A changing yin moves upward one semitone to its own scale-one pitch; a
changing yang moves downward one semitone from its scale-two pitch. This
one-semitone distance is independent of differences between the two scales.

| Message | Function | Default |
|---|---|---|
| hex 1252 | Packed 12-bit hexagram, 0–4095; enables hex mode | 1252 |
| lines 0 1 2 3 0 1 | Equivalent readable six states bottom-to-top | |
| hexmode 1 | Use the two hexatonic fields | on |
| hexmode 0 | Return to free randomized pitch behavior | |
| root -12 | Transpose both scales, in semitones; alias for pitch | 0 |
| scale1 ... | Six yin semitone offsets | 0 2 4 6 8 10 |
| scale2 ... | Six yang semitone offsets | 0 2 3 5 7 9 |
| trajtime 1200 | Independent pitch trajectory duration, ms | 1200; 0–120000 |
| trajduration 1200 | Alias for trajtime | |
| trajectoryduration 1200 | Alias for trajtime | |
| trajcurve 0 | Normalized exponential pitch curve | 0; -8 to +8 |
| trajectorycurve 0 | Alias for trajcurve | |
| trajdelay 0 | Delay pitch motion after strike, ms | 0; 0–120000 |

A new hex/lines message stages the hexagram for the next strike and
enables hex mode. Each strike initializes trajectory progress to 0,
waits trajdelay milliseconds, then advances from 0 to 1 over trajtime
milliseconds and remains at 1. This clock is distinct from the ADSR:
a shorter trajectory reaches its destination during the gesture;
a longer trajectory may still be underway at the end of the audible event.
Positive trajcurve values start slowly and accelerate; negative values
start quickly and decelerate; zero is linear. Duration, delay, and curve
are read at the next strike. The fifth audio outlet exposes this progress.

The changing pitch is sampled when each head begins its next grain.
Within one grain the playback span is held constant; this produces an
evolving cloud of overlapping transpositions, rather than a continuous
glissando inside each individual grain. Pitchspread and strikepitch are
bypassed in hex mode so they cannot break the two harmonic fields. Grain
size, position, scan, reversal and amplitude remain independently controllable.

The scale offsets are ratios relative to the source recording, not
absolute MIDI note numbers. A pitched source yields a recognizable
harmonic scale; a noise-like source yields related spectral transpositions.
Both lists must contain exactly six numeric intervals. Change scales at
will; the next grain boundary samples the new values. Packed code examples:
0 = all stable yin, 1365 = all stable yang, 2730 = all changing yin,
4095 = all changing yang.

## Variation on each attack

A positive strike or bang randomly chooses gesture parameters before the
ADSR starts. Subsequent grain-level spray operates around the selected position;
pitchspread operates around the selected pitch only in free-pitch mode. Base controls also immediately update
the current parameter when edited.

| Message | Variation | Default |
|---|---|---|
| strikepos 0.5 | +/- normalized source position | 0.5 |
| strikepitch 12 | +/- semitone range (free-pitch mode only) | 12 |
| strikesize 0.25 | +/- fraction of base grain size | 0.25 |
| strikerelease 0.35 | +/- fraction of base release weight | 0.35 |
| striketime 0.2 | +/- fraction of total event time | 0 (disabled) |
| strikescan 0.12 | +/- scan speed in normalized lengths/sec | 0.12 |
| reversechance 0.25 | Probability of flipping base grain direction | 0.25 |

Set the above values to zero for deterministic strike parameters. For
example, position 0.5 and strikepos 0.5 select a point anywhere in the
legal start range; in free-pitch mode, pitch 0 and strikepitch 12 select rates from 0.5 to 2
in magnitude before grain-level pitchspread. Scan 0.08 and strikescan 0.12
permit forward or backward source travel.

## netChimes

Connect your selected [wsjson data:7] strike value to a bang or normalize
its intensity to 0–1 and connect to windFlow~. Other sensor outputs may
control density, eventtime, sustain percentile, sustain level, scan speed,
pitch, position and other parameters. No message schema is hardcoded.

## Source / limitations / verification

- windFlow~.pd: controls, sample loading, shared scan clock and stereo.
- windFlow-voice~.pd: clone wrapper, local phasor, duration and pan drift, fractional density fades and DSP switching.
- windFlow-drift.pd: reusable bipolar random-target glide generator with range, time and enable inlets.
- windFlow-head~.pd: audio-rate interpolated read head and Hann (Hanning) window.
- windFlow-adsr~.pd: event timing, curve controls and gesture ramp scheduler.
- windFlow-curve~.pd: normalized curve shaping.
- windFlow-hex~.pd: scales, 12-bit hex code and independent trajectory clock.
- windFlow-hexpitch~.pd: fixed per-voice line mapping to pitch trajectories.
- windFlow~-help.pd: example controls and meters.
- demo.wav: original synthetic 6-second mono 44.1 kHz test material.
- test_patch.py: connection and numerical checks.

Sample memory is capped at 16,777,216 frames. Very short samples can restrict
the playback span (reducing the achieved pitch). After reloading a sample,
wait one grain period for all heads to acquire fresh geometry (up to the longest selected voice duration). Multiple
instances are independent, but high densities are more CPU intensive.

Static and mathematical checks cover all 64 density settings, normalized
window sums under independent phases, independent duration bounds and
frequency-to-read-span consistency, interpolation bounds in both directions, scan wrap, ADSR
duration conservation, normalized curve endpoints, all 4096 possible
hexagram codes and signed semitone pitch trajectory endpoints. An activity
model checks wake/sleep timing, retrigger cancellation, audition, bypass and
density masks. Drift model checks cover random glide bounds, dynamic density
weights, bipolar scan and duration limits, equal-power pan and delayed
voice-off cancellation. A Pd executable was
not available in the development environment, so loadability, real-time DSP
performance, audio behavior and retrigger behavior still require verification
in Pd on your machine.

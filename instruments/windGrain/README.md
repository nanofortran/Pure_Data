# windGrain~ 0.1.1

**0.1.1 — patch organization only.** Readability revision: named command router, clock and trigger, sample loader, grain-event and master-level subpatches. Instance-local control buses connect the sections; the grain voice bank, stereo gain and signal outputs remain explicit.

The existing public message API and musical/DSP design are retained. All local buses are instance-scoped; no shared global controls are introduced. Static/model checks passed; live Pd GUI, DSP and CPU testing are still pending.

A stereo, 16-voice granular sampler implemented as Pure Data Vanilla
abstractions. Built to complement wsjson and netChimes. No externals,
compilation, or extra libraries are needed. Intended for recent Pd Vanilla
(e.g. 0.55). Each instance has its own sample buffer and parameters.

## Start

Extract the ZIP. Keep the two instrument .pd files in the same folder.
From that directory:

    pd -path . windGrain~-help.pd

The help patch loads the included original synthetic test sound (demo.wav)
but does not turn on DSP or start playing automatically. Click DSP ON
(the 'pd dsp 1' message), then click bang or enable the cloud toggle.
Listen at a moderate monitoring level. Click open to choose your own WAV,
or send read /absolute/path/to/sound.wav. If a path includes spaces, use
the open file dialog (or one symbol with escaped spaces).

For your own patches, add the instrument folder to Pd's search path or
put the two instrument .pd files beside your patch. Create [windGrain~],
connect its two audio outlets to a mixer or [dac~], and send read or open.
The abstraction starts silent and unloaded; only the help patch loads demo.wav.

## Messages

All controls go into the one inlet.

| Message | Meaning | Default / range |
|---|---|---|
| bang | Trigger one grain at full normalized velocity | |
| strike 0.8 | Trigger one grain with velocity 0.8 | 0–1, zero silent |
| bare float | Same as strike | 0–1 |
| run 1 | Start continuous grain cloud | off by default |
| run 0 | Stop creating cloud grains (existing grains finish) | |
| stop | Stop the cloud and cancel all current grains | |
| read filename.wav | Load a sample | initially unloaded |
| open | Show file chooser | |
| density 12 | Grain attempts per second in cloud mode | 12; 0.1–100 |
| size 160 | Grain length in milliseconds | 160; 10–2000 |
| position 0.5 | Sample position, normalized across valid starting positions | 0.5; 0–1 |
| spray 0.25 | Position jitter, up to +/- this fraction | 0.25; 0–1 |
| pitch 0 | Pitch offset, in semitones | 0; -36 to +36 |
| pitchspread 5 | Uniform random pitch variation +/- this many semitones | 5; 0–12 |
| pan 0.5 | Stereo center position | 0.5; 0 left, 1 right |
| spread 0.85 | Full stereo pan spread around the center | 0.85; 0–1 |
| level 0.65 | Master output level, smoothed over 30 ms | 0.65; 0–1 |

Set spray, pitchspread and spread to zero for deterministic grains.
The effective pitch offset includes randomized pitchspread. Pitch 0
plays at the file's original rate, independently of the Pd DSP sample rate.
A grain that would be longer than the sample permits is shortened.

## Using netChimes data

Use [wsjson data:7] as you already do. Connect the appropriate data outlet
to a [bang] message or scale its strike intensity to 0–1 and connect it to
the windGrain~ inlet. The exact outlet depends on your sensor protocol.

If the data is a normalized wind activity value in 0–1 and you want a
continuous cloud, try:

    [wind activity]
           |
    [* 28]
           |
    [+ 2]
           |
    [density $1(
           |
    [windGrain~]
          /  \
       audio audio

Also send run 1 to start the cloud. This creates grains at 2–30 per second,
even when wind activity is zero. For silence at zero wind, use [> 0] or a
threshold to control run separately, or use strike-only mode instead.

Environmental variables can control any parameter. For example, a
normalized light value can set position and humidity can set grain size
after scaling. The instrument does not assume any particular sensor format.

## Design

The engine uses [clone] to distribute messages among 16 independent voices.
Each voice calculates a safe interpolation range, traverses it with [vline~]
and reads the sample using [tabread4~]. A Hann window gives smooth starts
and ends for normal grains; equal-power panning produces stereo audio.

Triggers are distributed round-robin. A selected busy voice ignores the
new trigger rather than abruptly cutting off the current grain. When density
times grain duration substantially exceeds 16, some events are therefore
dropped. For example, 12 grains/sec and 160 ms have an average overlap
of about two voices. For cloud mode, density is a fixed time spacing; the
grain's position, pitch, and pan are independently randomized.

Each voice is attenuated by 1/8 before the master level, so one grain may
sound quiet; use the output mixer to adjust gain. A very dense cloud or
an over-normalized source could still clip downstream. There is no limiter.

Sample playback is mono (first channel if a multichannel WAV is used),
forward only, with stereo placement per grain. A file is read into memory
(up to 16,777,216 frames; about 6 minutes at 44.1 kHz). For live input or
very long recordings, a rolling buffer will be a future version.
Loading or stop interrupts currently playing grains and can cause an
abrupt transition; use run 0 and wait for existing grains before loading
a different sample for a smooth transition.

## Files

- windGrain~.pd — main instrument, sample loading, control and scheduling
- windGrain-voice~.pd — polyphonic grain voice (internal)
- windGrain~-help.pd — playable example, controls, and level meters
- demo.wav — original synthetic test sound, 6 seconds, mono, 44.1 kHz
- test_patch.py — structural and numerical sanity checks for this release

Test status: static Pd connection-index and grain-bound calculations were
checked in the development environment. A Pd runtime was not available
there at the time, so actual DSP/audio playback and patch loading remain
to be tested in Pd on your machine.

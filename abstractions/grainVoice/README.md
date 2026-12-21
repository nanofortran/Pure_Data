# grainVoice~ — single voice, version 0.1

This is intentionally a new, minimal Pure Data Vanilla patch, separate from
windFlow~. No compilation or externals are required.

Open grainVoice~-help.pd from Pd (or run `pd -path . grainVoice~-help.pd`
from the extracted folder). It loads a small original demo WAV. Click
DSP on and Listen to hear one repeating grain; use Open to choose another
audio file. The help patch attenuates the output to 0.2.

The grain voice reads from the table named in its creation argument:
[grainVoice~ arrayname]. The voice itself has one message inlet and one
mono audio outlet.

Messages:
- size 100 — grain duration in milliseconds (10–2000).
- position 0.5 — normalized center of the legal read-start range (0–1).
- jitter 100 — random start offset of up to +/-100 ms per grain (default 0).
- source 132300 44100 — source frame count and source sample rate. The help
  patch derives these from soundfiler after loading the audio file.

One [phasor~] drives two branches. Its frequency in Hz is 1000 / size_ms.
For the sample read, its phase is scaled by grain length (in samples),
offset by the start index, then fed to [tabread4~]. The sample span is
limited to available frames with interpolation guard samples. The envelope
branch computes 0.5 - 0.5 * cos(2*pi*phase) using [cos~], [*~ -0.5] and
[+~ 0.5]. Multiplying the two branches gives a Hann (Hanning) windowed grain.

With jitter 0, this version repeats the same segment, always reading forward at the source
sample's original speed unless the requested grain exceeds the available
sample length. Grain start position and read span now latch at grain boundaries.
Position edits can be made during playback; size edits may temporarily
change pitch because the master phasor changes frequency immediately. This is only the single-voice
foundation, without ADSR, random variation, pitch, multiple voices, or DSP sleep.

Static and mathematical checks were run; no installed Pd runtime was
available here for auditioning or measuring the actual audio.

## Next step — eight-grain train

Open grainTrain~-help.pd to hear the new [grainTrain~ arrayname].
It has exactly the same messages and mono outlet as the single voice.
All eight voices share one master [phasor~]. Inside each cloned voice,
the zero-based index is divided by 8, added to the master phase and
wrapped with [wrap~] into [0, 1):

    phase_i = wrap(master_phase + i/8), i = 0...7

The wrapped phase drives both the original interpolating sample reader
and the Hann window. Both grainVoice~ and grainTrain~ now use the same
grainRead~.pd DSP core; the original single-voice interface is unchanged.

For size 100, each grain is 100 ms long and a new grain starts every
12.5 ms (80 onsets/second). The eight grains overlap; this isn't eight
non-overlapping notes. With jitter 0 all read the same selected part of the
source with the same duration. Jitter adds independent start offsets as described below.

Eight uniformly staggered Hann windows sum to 4 at any phase. The
summed audio is multiplied by 0.25 to keep the nominal overlap gain
consistent with the single voice. The help patch additionally attenuates
the output for listening.

Keep every included .pd abstraction in the same directory. The previous
grainVoice~-help.pd still works. Both examples are Pure Data Vanilla.

## Graph-on-parent interface

Open grainTrain-ui~-help.pd for the clean presentation patch. It loads the
demo WAV and routes the mono output to both audio channels at 0.2 gain.
Enable DSP in Pd's normal Audio menu.

The only visible panel contains:

- Open file: choose a new recording via openpanel.
- Grain size (ms): editable number box, 10–2000 ms.
- Grain position: editable normalized center position, 0–1.
- Jitter (ms): editable bipolar random start-offset range (defaults to 0).
- Waveform: the current source buffer, with the graph scaled to the file.
- A horizontal position slider: the same value as Grain position.
  Moving either control updates the other without feeding back messages.

To use this in your own patch, create [grainTrain-ui~]. Its display is
graph-on-parent (the Pd equivalent of a Max bpatcher). It has one message
inlet and one mono signal outlet. Right-click the panel in edit mode and
choose Open to inspect the abstraction. It starts silent and unloaded.

The file loader is in a separate grainFile-loader.pd abstraction,
outside the grain DSP. It fades the output down for 25 ms before reading
the new file, forwards the actual frame count and source sample rate to
the grain train after a successful load, resets the slider to zero and
fades the output back up. Loading failure leaves the output muted.
The previous 16,777,216-frame limit has been removed. [soundfiler] receives
read -resize with no patch-imposed maximum; the loaded array resizes to
the actual file length, subject to available memory, file format and Pd
array limits. The waveform graph shows the
same actual mono array read by all voices (first channel of stereo).
Very long files may take longer to draw. Use the slider below the waveform
to move the read position; clicking a Pd array itself can edit it.

Programmatic control of [grainTrain-ui~]:

    open
    read demo.wav
    size 120
    position 0.5
    jitter 100

For a path containing spaces, use Open file or pass the filename as a
single Pd symbol. The position slider spans the legal range of starting
indices, so 1 is the latest position that fits the current grain length.
It is not the instantaneous within-grain read phase.

Each of the eight grain readers latches its start and its read span when
its wrapped phasor begins a grain. This prevents moving the slider from
jumping all sounding grains to a new sample position at once. Changing
grain size updates the master frequency immediately; the previously
latched read spans catch up at each voice's next grain boundary, so a
live size edit may briefly shift pitch. The single-voice and earlier
train examples use the same read core and remain available.

The UI and reader now use local $0-scoped control buses. The shared
audio-rate phasor and short DSP paths still use signal cords, intentionally
avoiding a block-delay mismatch between the read ramp and Hann window.

### Per-grain position jitter

Set jitter in milliseconds to create an independent bipolar start-position
variation for each grain. For example, jitter 100 selects a uniformly
random position up to 100 ms before or after the slider-selected center.
At 44.1 kHz this is a radius of 4410 source samples. Actual bounds
are intersected with the legal start range so no grain reads beyond the
file. Near a file boundary the available random interval is asymmetric;
there is no wrapping into unrelated audio.

Every voice has its own [noise~] inside grainStart~. The candidate
offset is continuously available as a signal but the existing
[samphold~] samples it only when that voice's wrapped phasor starts
a new grain. The chosen start and span remain fixed throughout that
grain. A file load also refreshes the held geometry. Jitter does not
change grain frequency, duration, pitch, or phase spacing.

The jitter field and jitter message are equivalent. Jitter starts at
zero so the working baseline remains unchanged. A new file load resets
the position slider to zero but retains the jitter setting. Try 10–30 ms
for subtle variations or 100–500 ms for more noticeable changes, depending
on the source and grain length.

### Long recordings

The reader now supports Pd versions with the older control-rate
[tabread4~] onset inlet as well as versions with a signal-rate onset inlet.
The onset is sent as a float: [bang~] and [snapshot~] capture each voice's
held read start at DSP block boundaries, and [change] suppresses redundant
onset messages. A small local correction signal (held start minus the
last control onset) is added to the grain ramp so the read location remains
correct when the grain start changes inside a block.

The native onset addition avoids the usual single-precision loss when a
short ramp is added to a very large sample index. Extremely large position
jumps can still temporarily reduce local precision until the next onset
update. The start itself is limited by the position's float precision.
Pd64 offers higher precision throughout. The loader still uses read -resize
with no patch-imposed file size cap; very old Pd releases have their own
default soundfiler limit.

The file is still entirely loaded into RAM. Raw float32 sample values require 4 bytes each (float64 values require
8). One hour of mono audio at 44.1 kHz represents about 635 MB
(606 MiB) of raw float32 sample data. Pd array words, graphics, and other
allocations can increase the actual memory requirement. Loading and drawing enormous sample arrays may pause
the GUI. Disk-backed/chunked buffering would be needed for practical
arbitrarily long recordings exceeding available RAM.

The Pd runtime is not installed in this development environment. File
syntax/connection structure and mathematical grain geometry were checked;
the visual appearance of the GOP panel and actual audio behavior still
need confirmation in Pd.

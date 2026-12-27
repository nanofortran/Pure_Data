# hexSample~ 0.1.0

A polyphonic, hexagram-controlled sample playback instrument for Pure Data
Vanilla (developed for Pd 0.55+ on macOS/Linux). No compiled externals or
additional packages. It is a sample player, not a granulator or time
stretcher. It works with hexSequencer 0.3.0 or any event generator.

## Quick start

Open **hexSample-help.pd** in Pd. The patch expects hexSequencer in its own
directory (a sibling in the _hex repo, or abstractions/hexSequencer in the
Pure_Data repo). The load-time declare directive handles both layouts without adding a global Pd search path. Close and reopen the help patch after updating an existing checkout.

1. Enabling DSP, then clicking RUN or STEP on the sequencer, starts sound.
   The help patch populates six synthetic diagnostic sound buffers on load,
   sets repeat 1 and a clock interval of 180 ms. It initially leaves DSP off
   and the sequencer stopped.
2. Click Load_1 … Load_6 on the sampler to replace individual buffers.
   The file's frame count and a 128-point waveform preview appear on the panel.
   WAV/AIFF and other PCM formats supported by the installed Pd soundfiler
   work; first two source channels retained. Mono remains mono. The header
   sample rate determines the native playback rate, independently of Pd's
   engine sample rate.
3. Set Slot_0_auto to 0 for hex selection or 1–6 to lock a sample; auto
   selection falls forward to the next loaded buffer if necessary.
4. Mode 0 = one-shot; mode 1 = gated by event duration. Try the mutation
   and curve controls and individual cast/auto controls.
5. Use Panic to stop and release all 16 voices. Stop the sequencer first if
   you do not want it to trigger further events. File replacement/demo
   regeneration immediately stops all current voices to prevent buffer
   resizing underneath an active reader. Load between performances.

For a standalone instrument, open **hexSample-standalone-help.pd** or place
an object named [hexSample~] in a patch after adding this directory to Pd's
search path.

## Ports and event messages

Three inlets, left to right:

1. Commands or MIDI pitch float (stored; does not play); bang also triggers.
2. Event duration in milliseconds (stored, clipped to 1–30000).
3. Event trigger bang.

Three outlets: left audio~, right audio~, status messages.

Send pitch first, duration second, then a trigger bang. Alternatively send the
single message

    note 60 250

to the left inlet. Connect either the three separate event outlets of
hexSequencer OR its atomic note outlet (10) to the sampler, not both.
The combined help uses sequencer outlets 1, 8 and 9. Existing sequencer
outlets 1–7 retain their original meaning.

The clock interval is unrelated to note duration. The module allocates a
free voice for each event; voices overlap independently. If all 16 are busy,
the event is dropped (status: dropped), rather than abruptly stealing a
sounding voice. Inactive voice DSP is disabled with switch~. Each new voice
latches its control parameters; edits/casts affect new notes only, with the
exception of global master volume which is smoothed live.

## Five independent sampler fields plus pitch and duration from the sequencer

The six available sample slots correspond to the lines of a hexagram,
bottom to top. As in _hex, each casting is produced by physical-process
yarrow simulation. Hexagrams are packed in 12 bits: bottom line is the least
significant two bits, states 0 stable broken, 1 stable solid, 2 changing
broken, 3 changing solid.

Each sampler field has a separate yarrow caster and independently
controllable Auto switch. Default auto = 1 (cast for every incoming event).
With auto disabled, subsequent events reuse that hexagram until manually
cast or explicitly set. Manual Cast does not change the Auto switch. Setting
an explicit packed hex value disables Auto for that field. Blue display
segments represent changing lines; dark segments represent stable lines.

Selection uses the initial polarities of a full hexagram, converted to a
six-bit integer N, then N modulo 6. The other fields each evaluate the line
corresponding to the selected slot, including a changing line's direction of
mutation. Selection is discrete; its changing bits do not cause switching
to another buffer during an event. Pitch and duration use the sequencer's own
separate tables, not the selection hex.

| State | Playback direction | Gain | Spatial position | Stereo width |
|---|---|---|---|---|
| 0 broken | Reverse | 0.15 | Left | Mono |
| 1 solid | Forward | 1.0 | Right | Full |
| 2 changing broken | Reverse → forward | 0.15 → 1 | Left → right | Mono → full |
| 3 changing solid | Forward → reverse | 1 → 0.15 | Right → left | Full → mono |

The direction, gain, pan and width fields each have independent mutation time
in milliseconds and curvature (power exponent). Gain, position and width
use an audio-rate phase ramp raised to the chosen exponent. Events shorter
than a trajectory truncate it naturally. Global spread scales position and
stereo width: 0 centers mono, 1 permits the full field. Mono pan is
equal-power. Stereo files use mid/side-controlled width, reducing side energy
as the image moves toward the field edge. Their center at width 1 retains
the original left/right channels. Master volume affects all voices.

## Playback geometry

With root MIDI 60 (adjustable), playback rate is:

    ratio = 2 ** ((MIDI - root) / 12)

Stable forward/reverse use a normalized audio-rate sample index over
the naturally transposed sample duration. Frame indices stay between
1 and frames - 2 to permit four-point interpolation (tabread4~).

For changing lines, direction changes smoothly through zero velocity.
With curvature c, elapsed path phase u from 0 to 1 and natural duration D,
the path duration T is min(direction_mutation_ms, 2*(c+1)*D).
Displacement as a fraction of the sample span is

    (T/D) * (1 - abs(1 - 2*u)**(c+1)) / (2*(c+1))

A changing solid begins forward, slows at the center of the trajectory and
returns toward the starting frame. A changing broken starts at the opposite
end. The duration cap prevents the path from crossing the opposite buffer
boundary. For a short mutation a changing note may traverse only part of a
buffer; increasing mutation time explores more of it. This deliberately
does not wrap or jump between edges.

A one-shot stable note releases at the natural sample end; a changing
one-shot releases at the end of the round trip. A gated note releases at
the earlier of sequence duration or path end. No looping or time stretching
is used in this version. Attack and release are limited to half of the
actual playback time each; a separate gain trajectory shapes the event.
Loading up to available RAM is supported by soundfiler -resize, with an
explicit maximum of one billion frames per array, subject to Pd and OS
limits. The GOP displays only a small preview to avoid plotting huge arrays.

## Public commands

| Message | Default / meaning |
|---|---|
| note 64 350 | Atomic MIDI pitch + duration; triggers a voice. |
| float / bang | Store pitch / trigger with stored parameters. |
| duration 250 | Store duration for a later bang. |
| load 1 /path/to/file.wav | Read file into slot 1 (1–6); stops current voices. |
| demo | Replace six buffers with short procedural diagnostic signals. |
| panic | Immediately free and silence all voices. |
| sample 0 | Auto selection; 1–6 locks a slot. |
| root 60 | Root MIDI of untransposed playback, shared by all slots. |
| mode 1 | 0 one-shot, 1 gated. |
| volume 0.25 | Master output gain 0–1, smoothed over 30 ms. |
| spread 1 | 0 centered mono, 1 full stereo image. |
| attack 3 / release 20 | Edge envelope times (ms), 0–10000. |
| dirmutation 700 / dircurve 1 | Direction turnaround time / symmetric curvature. |
| gainmutation 500 / gaincurve 1 | Gain transition and curvature. |
| panmutation 1000 / pancurve 1 | Spatial transition and curvature. |
| widthmutation 1000 / widthcurve 1 | Width transition and curvature. |

Mutation times are 1–30000 ms and curves 0.1–8. Curve 1 is linear for
gain/pan/width and linear velocity reversal for direction. Time and curve
changes apply at the next trigger.

| Field | Independently cast | Auto on/off | Explicit hex, disables auto |
|---|---|---|---|
| Selection | castselection | autoselection 0/1 | selectionhex 1365 |
| Direction | castdirection | autodirection 0/1 | directionhex 4095 |
| Gain | castgain | autogain 0/1 | gainhex 1365 |
| Pan | castpan | autopan 0/1 | panhex 2730 |
| Width | castwidth | autowidth 0/1 | widthhex 1365 |

For example, 0 means all stable broken, 1365 all stable solid,
2730 all changing broken, 4095 all changing solid.

Use lower master gain for loud samples/overlap; the instrument does not add
a limiter or automatic limiting that would change the compositional
dynamics. The diagnostic help uses relatively quiet synthetic buffers.

## Status outlet

    loaded <slot 1..6> <frames> <sample_rate> <source_channels>
    hex <field> <packed_value>
    voice <slot 1..6> <MIDI> <requested_ms> <actual_ms> <path_ms> <direction_state>
    active <voice_count>
    empty
    dropped
    error unknown_command ...

A failed or too-short file read has no playable slot (frame count < 4).
The user interface has no disk-backed dependency on the demo test sounds.

## Structure and validation

The public instrument GUI uses instance-local $0 sends/receives and
functional abstractions. Soundfiler, selection, field evaluation, allocation,
voice path setup, spatial processing, and envelope/lifetime are separate.
Audio-rate paths inside voice DSP remain direct cords. Each field has an
independent caster; no global buses couple separate instrument instances.

    python3 check_sampler.py
    python3 test_sampler_runtime.py --pd /path/to/pd

The checker validates patch connections, inlet/outlet signatures and
signal/control routing, plus an independent analytical model of playback
paths, all hex encodings, MIDI pitch, duration bounds and equal-power pan.
The runtime script is supplied for checking file-header rate, admitted
voices, voice completion, reverse path, actual stereo panning and exhaustion.
It requires a Pd executable and DSP support. A live Pd run, CPU measurement
and visual confirmation have not yet been performed by the developer.

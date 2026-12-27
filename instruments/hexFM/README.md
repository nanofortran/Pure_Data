# hexFM 0.4.1 — Pure Data Vanilla

**0.4.1 — patch organization only.** Readability revision: the visible GOP panel is unchanged. GUI-to-command and silent display adapters are shared through instance-local messages. Find named UI blocks below the panel, an organized allocation/timbre/gesture backend, and the six unchanged FM component paths inside `hexFM-components~`. The new component abstraction preserves the seven input signals and both summed outputs without wireless DSP buses.

The existing public message API and musical/DSP design are retained. All local buses are instance-scoped; no shared global controls are introduced. Static/model checks passed; live Pd GUI, DSP and CPU testing are still pending.

**0.4.0 adds three independent quaternary note-gesture fields: gain,
position and width.** Each admitted note gets its own three yarrow
consultations, initial/related endpoints, and changing-line trajectories.
The original six component envelopes are multiplied by an outer note
envelope and the gain trajectory. Stereo position and width continuously
move the six FM components as a group. See Note gestures below.

**0.3.1 clarifies and isolates per-event duration.** The sixth consultation
now uses a dedicated binary duration caster independent of the five
spectral hexagrams, so each new timbre record explicitly includes a fresh
duration. This applies to every admitted note in Recast mode (mode 2,
the third mode); repeats are still possible by chance. Fixed mode uses
the fixed value and Bank mode uses the duration stored in its selected
record. The original numeric size control is labeled Fixed_ms; the
read-only Last_ms box reports the exact duration latched by the most
recently started voice. Each allocated voice sends eventDuration
<voice index> <duration ms> through the status outlet after arming its
release timer. The bottom two rows display the most recent admitted note's initial and related spectral values, rather than stale fixed-template controls. Both endpoint lists also appear in the status outlet as eventInitial and eventRelated, each including the event duration as its sixth value. They are endpoint readouts, not continuous intermediate snapshots. The same value scales all spectral trajectories and
amplitude envelopes. Fixed envelope shapes may reach silence earlier
than the nominal event end. Seeds remain reproducible in this version,
but the isolated duration stream changes seeded cast sequences compared
with the previous version.

**0.3.0 preserves all four line states in the five spectral FM parameters.**
Each cast is a complete 12-bit quaternary hexagram, with an independently
timed and curved transition for each changing line. The six FM components
share five smoothly interpolated per-voice parameter signals. The sixth
consultation still determines note duration using initial binary polarity
(100–30000 ms). The existing binary amplitude envelopes, sequencer, and
three independent casting modes remain available. See Quaternary
trajectories below for controls and examples.

**0.2.1 extends the cast note duration to 30 seconds.** One binary yarrow cast maps linearly to 100–30000 ms in Fixed (manual cast), Bank, and Recast modes. Manual size is limited to the same range. The original 4600 ms preset, sequencer tempo, and envelope scaling are unchanged. Longer durations can exhaust the existing 64-voice pool at dense event rates; dropped notes are reported as before.

**0.2.0 introduces independent Fixed / Bank / Recast modes for timbre and envelopes.**
Each bank has 64 slots. A fresh yarrow consultation selects a slot for each
admitted note in Bank mode. Cast bank builds a complete replacement in
small, scheduled chunks while the active bank remains available. The
synthesis graph, 64-voice allocation, envelope scheduler, and bundled
hexSequencer 0.2.0 remain intact.

**0.1.2 updates the bundled hexSequencer to 0.2.0.** Four independently cast pitches per scale are selected by line state, not sequence position. **Cast pitches** (or castPitches) recasts both tables without changing the sequence. castA and castB recast one table at a time. The two rows show the actual MIDI pitch values. See README-sequencer.md for details. The FM synthesis and envelope fix are unchanged.

**0.1.1 fixes the six display envelopes.** The previous graph passed the
slice offset to the count inlet of Pd array get. The display now explicitly
reads six tabread indexes per component, matching the existing audio
scheduler. No synthesis, allocation, or casting behavior was changed.
Click dumpRamps in the help patch to print six labeled lists of the actual
breakpoint values cached by the graphs.

A port of Jason's Max hexFM2Instrument / hexFM2 / hexRamp design. This revision retains the full four-state representation for the five
spectral FM parameters. The bits2int abstraction remains the initial
polarity projection for duration, envelope breakpoints, and bank selection.

## Listen first

1. Unzip the entire archive and open **hexFM-help.pd** in Pd.
2. Turn on DSP using the help patch's DSP_on toggle (or the Pd DSP menu).
3. Click the **60** message to the right of hexFM to audition one note.
   It should sound for approximately 4.6 seconds.
4. Click **RUN** on the included hexSequencer, or **STEP** to advance it
   manually. Its MIDI-pitch outlet is wired directly to hexFM-ui~.
5. Adjust master volume in hexFM. The instrument begins in Fixed mode
   for both fields. Set either Mode box to 1 (Bank) or 2 (Recast) to hear
   variation. Try timbre Fixed / envelope Recast, then both in Bank mode.
6. Click Cast bank in either row to build that field's 64-slot bank.
   The Build_64 indicator tracks the new bank, and Slot shows the last
   selected zero-based slot (-1 if not in Bank mode).
7. Set the mutation duration, stagger, and curve controls in the instrument panel. Try Cast timbre in Fixed mode or switch to Bank/Recast to hear changing-line trajectories.
8. Stop the sequencer to let the current voices finish; Panic stops them
   immediately.

No sound files, external libraries, external MIDI device or compilation
are required. Keep all .pd files together. The included hexSequencer
patch and its dependencies are now version 0.3.0, including the
independently cast pitch tables. No audio file is rendered by the package;
Pd synthesizes the output in real time.

Version 0.3.0 adds independently cast MIDI note durations and event/bang outlets. The FM help continues using the original MIDI pitch outlet and the FM instrument continues determining its own duration. No FM synthesis behavior changed. The sequencer is also available as a separate, independent package. A synchronized copy remains here so the combined help patch is portable.

For a standalone pitch-table runtime check, run python3 test_sequencer_runtime.py --pd /path/to/pd. The new pitch lookup and both help patches have passed static checks; live Pd execution is not available in the build environment.

## Startup and controls

The startup preset is deliberately reproducible: it restores the saved
Max timbre and six saved breakpoint functions instead of randomizing
both immediately. The cast buttons perform the original yarrow casting
procedures. Use preset to restore the original timbre and component ramps. Gesture settings are independent and are preserved by preset. To hear the original spatial arrangement, send noteGain 1, notePosition 0.5, noteWidth 1 and noteAttack 0, noteRelease 0.

| Message | Meaning | Range/default |
|---|---|---|
| float or note 60 | Start a note, MIDI pitch | 0..127 |
| cast | Cast five fixed-template spectral hexagrams and one duration | — |
| castRamp (or ramps) | Cast the six fixed normalized temporal envelopes | — |
| phr 0.21 | Carrier harmonic multiplier | 0..2 / .21 |
| mod 106 | Modulator base frequency, Hz | 0..2000 / 106 |
| mhr 0.01 | Modulator harmonic multiplier | 0..2 / .01 |
| depth 18 | Base frequency deviation, Hz | 0..2000 / 18 |
| dhr 0.11 | Frequency deviation harmonic multiplier | 0..2 / .11 |
| size 4600 | Nominal event duration, ms | 100..30000 / 4600 |
| spread 0.8 | Stereo spread, live | 0..1 / .8 |
| volume 0.35 | Master volume, live | 0..1 / .35 |
| seed 42 | Seed timbre, ramps and note gesture streams | integer |
| timbreSeed 42 | Seed only timbre casting and selection streams | integer |
| rampSeed 42 | Seed only envelope casting and selection streams | integer |
| timbreMode 0 | Set timbre mode (0 Fixed, 1 Bank, 2 Recast) | 0..2 |
| rampMode 0 | Set envelope mode (0 Fixed, 1 Bank, 2 Recast) | 0..2 |
| castTimbreBank | Incrementally replace all 64 timbre slots | — |
| castRampBank | Incrementally replace all 64 envelope slots | — |
| dumpSelection | Report initial, related, raw quaternary and envelope values of the most recent note | — |
| mutationTime 60 | All changing lines' duration as percent of note | 0.1..100 |
| mutationStagger 40 | Spread starts bottom-to-top across this percent of note | 0..99.9 |
| mutationCurve 1 | Set all power curve exponents | 0.1..8 |
| mutationLine 3 10 50 2 | Set start %, duration %, curve of line 3 in every spectral and gesture field | 1..6 |
| mutationField mod 3 20 60 2 | Override one line of one field | phr/mod/mhr/depth/dhr/gain/position/width |
| mutationReset | Restore 60% duration, 40% stagger, linear curvature | — |
| dumpMutation | Emit 48 normalized start values, durations and exponents | — |
| preset | Restore saved Max settings and both modes to Fixed; keep banks | — |
| dumpRamps | Print/emit the 1-based envelope number and its six displayed ticks | — |
| panic | Immediately suspend and release all active voices | — |

## Independent timbre and envelope modes

The two fields are completely independent, allowing all nine combinations.
Each admitted note (including repeated pitches when the sequencer emits
them) chooses its timbre and envelope set before the allocator activates
a voice. If all 64 voices are occupied, the note is dropped before doing
any extra casting. Sounding notes retain the timbre, duration, and ramp
segments that were latched or scheduled at their own onset. Spread and
master volume remain live controls.

| Mode | Timbre | Envelope |
|---|---|---|
| 0 — Fixed | Uses the editable six-parameter template | Uses the fixed six-envelope template |
| 1 — Bank | One yarrow cast selects a cached 6-value entry | One independent yarrow cast selects a cached 36-value entry |
| 2 — Recast | Six new hexagram consultations per admitted note | 36 new hexagram consultations per admitted note |

In Bank mode each new selection uses the existing castYarrow and bits2int
binary projection, so there are 64 possible slot addresses (0–63).
The two selections are independent of one another, of the sequencer's
pitch casts, and of the MIDI pitch. Recurrences are possible and welcomed.
A timbre bank slot contains five packed quaternary hexagrams plus a mapped
duration; an envelope slot contains all six normalized envelopes.

The bank stores its cast values. An empty slot is filled by a full cast
when first selected, so Bank mode works immediately without waiting for an
initial bank build. The Cast bank button fills a complete replacement
bank using its own yarrow generator, one slot every 5 ms of Pd scheduling
time, with additional processing time as needed. A double-buffered storage
layout lets notes continue to read the current bank. When all 64 slots
are complete, the replacement becomes active at once. A second click
during a build cancels the pending callback and starts the replacement
again; the current bank remains available. The build count is progress
for the replacement operation, not a count of lazily populated slots.

The two bank commands do not change either mode, the other bank, or the
fixed templates. A manual Cast timbre or Cast ramps also leaves the modes
and banks unchanged. The top numeric timbre controls edit only the fixed template; after a fixed
cast they display the initial values. Manually editing one field replaces
only that field with a constant, leaving the other quaternary trajectories
intact. In Bank/Recast mode the duration and five spectral hexagrams are
selected by the cast. The six graphs display the last selected envelope
set, or preview the fixed set after Cast ramps/preset. Fixed notes reuse
their display without redrawing it every tick.

Seed N remains compatible with earlier versions, seeding timbre with N
and envelopes with N+1. Each field's fixed caster, index selector, lazy
slot caster, replacement bank caster and per-note recaster use separate
seed streams (N, N+100, N+200, N+300, N+400). The timbre caster
also seeds its dedicated duration stream with its local seed plus 7919. Seeds affect future casts
and selections but do not alter existing stored entries. For reproducible
full-bank contents, set the field seed before casting the bank and wait
for its ready message before reseeding. Two simultaneously rebuilding
banks perform incremental work within Pd's scheduler, not on separate
threads. Full Recast/Recast performs 42 complete yarrow consultations
per admitted note; at fast clock rates or on slower hardware, Bank mode
is recommended. Actual CPU and real-time behavior have not been measured.

Instantiate [hexFM-ui~] in other Pd patches. Its inlet accepts the messages
above; outlets 1 and 2 are stereo audio signals, outlet 3 reports
control messages:

    active <count>
    dropped
    eventDuration <voice index> <duration ms>
    eventInitial <phr mod mhr depth dhr size>
    eventRelated <phr mod mhr depth dhr size>
    ramp <1..6> <six displayed ticks>
    timbreSelection <mode> <slot> <initial phr mod mhr depth dhr> <size>
    timbreResolved <mode> <slot> <related phr mod mhr depth dhr> <size>
    timbreHex <mode> <slot> <Qphr Qmod Qmhr Qdepth Qdhr> <size>
    rampSelection <mode> <slot> <36 normalized ticks>
    timbreBankReady
    rampBankReady

The selection messages are output by dumpSelection after at least one
admitted note. Slot is -1 outside Bank mode. In timbreHex, a negative value is a manual constant encoded as -(value+1), not a hexagram. The bank-ready messages
occur once when an explicitly rebuilt bank has been fully committed.
The ramp messages are output by dumpRamps and describe the displayed
envelopes. If routing the status outlet back to the input, defer the
feedback via delay 0 so a synchronous note transaction is not reentered.

## FM synthesis

Each of the 64 polyphonic voices has six FM components. Each component
has one carrier oscillator, one modulator oscillator, and one amplitude
envelope. With all voices active, this is 384 carriers, 384 modulators
and 384 envelope generators. Inactive voices have their complete DSP
graph disabled by switch~.

For zero-based component n = 0..5, the original Max harmonic message
relationships are implemented as control-rate calculations:

    carrier[n] = base_frequency * (1 + phr*n)
    modulator[n] = mod * (1 + mhr*n)
    deviation[n] = depth * (1 + dhr*n)

    instantaneous_frequency = carrier[n] + deviation[n] * osc(modulator[n])
    component = osc(instantaneous_frequency) * envelope[n]

The external MIDI note is converted with mtof. The sequencer's two
whole-tone pitch fields govern the fundamental pitch, not the internal
six spectral frequencies. As in Max, the modulation frequency and depth
are in Hz, not automatically scaled by the MIDI frequency. The carrier,
modulator and deviation distributions can be harmonic or inharmonic.

## Yarrow and the quaternary representation

castYarrow, yarrowLine, yarrowRound and yarrowCount remain the physical
yarrow-stalk implementations. For each six-line cast, bottom line first:

    stable broken (yin)  = 0
    stable solid (yang)  = 1
    changing broken     = 2
    changing solid      = 3
    Q = sum(state[i] * 4^i)  for i = 0..5
    Initial = sum((state[i] % 2) * 2^i)
    Related = sum(((state[i] % 2) XOR (state[i] >= 2)) * 2^i)

Q is in 0..4095. Initial and Related are in 0..63. The five spectral
consultations retain Q, not simply their binary endpoints. Parameter
scaling preserves the Max mapping:

    phr = H1(t) / 100
    mod = H2(t) * 2
    mhr = H3(t) / 100
    depth = H4(t) * 2
    dhr = H5(t) / 100
    size_ms = 100 + 29900 * Initial6 / 63

The sixth cast uses its initial binary polarity only, from its dedicated duration caster. Duration is latched
before the note starts; it does not itself mutate. Bank addressing and
the six envelopes also retain the previous bits2int behavior.

## Quaternary trajectories

Let normalized note time t run from 0 to 1. For line i, start s_i and
duration d_i are fractions of the note, and c_i is a positive exponent:

    u_i(t) = clamp((t - s_i) / min(d_i, 1 - s_i), 0, 1)^c_i

    state 0 -> 0
    state 1 -> 1
    state 2 -> u_i(t)
    state 3 -> 1 - u_i(t)

    H(t) = sum(2^i * line_i(t))

A stable line is constant. Each changing line has its own start, duration
and curvature. The overall H(t) can be nonmonotonic if different changing
lines oppose each other. It always stays in 0..63. Q is never itself a
linear scalar or a 4096-position amplitude value.

For instance Q=865 encodes [1,0,2,1,3,0] bottom-up: the initial binary
value is 25 and related value 13. If changing line 3 (weight 4) rises
before line 5 (weight 16) falls, H can reach 29 in between. This is an
intentional intermediate state and not a clamped interpolation between
the two endpoint numbers.

### Timing and curvature controls

The three new visible global controls are Duration_pct, Stagger_pct,
and Curve. Defaults are 60%, 40%, and 1. A line at bottom-to-top position
i begins at (i/5) * stagger. The duration is clipped to the remaining
note interval, so all transitions conclude by the nominal note end.
The minimum positive duration is 0.1% and maximum start is 99.9%.
Curve 1 is linear; 0.1..1 moves faster at the beginning, and 1..8 starts
slowly and accelerates. These are power curves, not exponential time
constants.

All 48 trajectories (eight parameters x six lines) can be independently
overridden. Line indices are 1-based and counted bottom upward.

    mutationTime 70
    mutationStagger 30
    mutationCurve 2
    mutationLine 3 10 60 0.5
    mutationField mod 5 25 50 2
    mutationField depth 1 0 100 1
    dumpMutation

mutationLine applies one start/duration/curve triplet to that line in all
five spectral and three gesture parameters. mutationField targets just one named field.
A global command replaces its associated dimension across all 48 lines,
retaining the other two dimensions. For example mutationCurve 1 replaces
all independent exponents but leaves each start and duration alone.
mutationReset resets all 48 settings. Timing settings are latched at
note onset, not changed mid-note; a bank entry retains its Q values
regardless of changes to those timing settings. The next admitted note
uses the new settings. The fixed preset does not reset mutation controls.

dumpMutation emits mutationStart, mutationDuration and mutationCurve,
each with 48 numbers in field-major order phr/mod/mhr/depth/dhr/gain/position/width, six
bottom-up lines per field. Start and duration values are normalized
fractions; durations may be clipped to the end of the note during
scheduling.

### DSP implementation

For each changing line the scheduler generates 16 piecewise-linear
intervals, including the exact start and end times. It sorts the union
of all changing-line knot times for each parameter and evaluates the
sum H at every distinct knot. One vline~ per spectral or note-gesture parameter then
interpolates the complete trajectory sample-accurately. Curvature is a
piecewise-linear approximation of the specified mathematical power
curve; endpoints and transition times are preserved. Stable hexagrams
and manual constants skip curve construction. This uses eight trajectory
vline~ objects per active voice, shared among its six FM components,
rather than 48 independent signal-rate curve generators. Inactive
voices still suspend via switch~. CPU and live audio behavior have
not been measured yet.

The original FM equations apply continuously to these five changing
control signals. Each voice retains its own event duration, spectral
trajectories and amplitude envelope schedule. The existing six binary
envelopes are unchanged in this release; a later version can investigate
quaternary envelope morphing separately.

## Note gestures (0.4.0)

The three note-level fields are independent of the timbre and ramp modes.
Each is a complete packed 12-bit quaternary yarrow hexagram. A stable
line contributes its binary weight throughout the note. Changing lines
move between their initial and related polarities using the independently
configured start, duration and power curvature. The weighted sum is
normalized by 63. Thus gain, center and width all evolve within 0..1,
including nonmonotonic trajectories when opposing lines change.

* **Gain:** 0 = silence, 1 = full note amplitude. After the six component
  envelopes and stereo summing, multiply the entire voice by its gain
  trajectory and a separate attack/hold/release contour. The note
  attack/release defaults are 5%/20% of the nominal event time. If their
  sum exceeds 100%, scale both proportionally to fit. They may be zero.
  The six original envelopes can reach silence before the note ends.
* **Position:** 0 = left, .5 = center, 1 = right.
* **Width:** 0 = all six components colocated, 1 = widest available field.
  Position plus width move the original six component positions together.
  To keep every component within the stereo field and maintain a centered
  distribution about the requested note position, width is symmetric
  about that position and necessarily narrows toward either edge.

For note position P, note width W, master spread S and each original
component coordinate x in [0,1], the effective pan is

    center = .5 + S*(P-.5)
    radius = S*W*min(P,1-P)
    pan = center + (2*x-1)*radius
    left = sqrt(1-pan)
    right = sqrt(pan)

At spread 0 all components are equal-power centered. At spread 1,
position .5 and width 1, the legacy stereo arrangement is restored.
Master volume and active-voice normalizing gain remain unchanged.

### Messages

| Message | Effect |
|---|---|
| gainCast 1 / positionCast 1 / widthCast 1 | Independently enable fresh yarrow casts per admitted note (default all on); 0 selects the stored fixed value |
| castGain / castPosition / castWidth | Cast and store a quaternary hexagram for subsequent notes; disables auto for that field |
| gainHex 2730 / positionHex 2730 / widthHex 2730 | Set an explicit packed Q (0..4095), disable auto for that field; 2730 is all changing yin |
| noteGain 0.7 / notePosition 0.5 / noteWidth 1 | Set literal fixed values (0..1), disable auto for that field |
| gainTime 70 / positionTime 100 / widthTime 40 | Changing-line travel duration, percent of note (0.1..100) |
| gainStagger 20 / positionStagger 0 / widthStagger 40 | Bottom-to-top start-time spread (0..99.9%) |
| gainCurve 2 / positionCurve 0.5 / widthCurve 1 | Independent power curve (0.1..8); 1 linear |
| mutationField gain 3 20 60 2 | Override line 3 of gain alone (start %, duration %, curvature); position and width work identically |
| noteAttack 5 / noteRelease 20 | Additional outer envelope attack and release as percentages (0..100) |
| gestureSeed 42 | Seed all three gesture streams at offsets 1001, 2002, 3003; separate fixed-cast streams use +1 |
| gainSeed 42 / positionSeed 42 / widthSeed 42 | Seed one gesture field only |

Global mutationTime, mutationStagger, mutationCurve, mutationLine and
mutationReset apply to all eight fields, including gestures. Individual
controls change only their matching field/dimension; individual-line
overrides are replaced only where the corresponding global or field
dimension is later set. The gesture rows show their last allocated note's
initial and related endpoints independently of the fixed template. Those
endpoint boxes are readouts, not live values. The status outlet emits
gestureHex, gestureInitial and gestureRelated, each followed by gain,
position and width (in that order). Negative Q values are the established
literal encoding -(value+1). Timing and values latch on each note;
master spread and volume remain live. The outer attack/release are
additional to the existing six component envelopes, not replacements.

To audition an obvious moving note while retaining the six original
component envelopes, send these commands before a note:

    noteGain 1
    positionHex 2730
    noteWidth 0.6
    positionTime 80
    positionStagger 0
    positionCurve 1
    spread 1
    60

The position moves from left to right over 80% of the event. Restore
automatic casting with gainCast 1, positionCast 1, widthCast 1.

## hexRamp

[hexRamp] accepts a bang, cast, or seed N. It outputs one list of 36
numbers in 0..63: six consecutive sorted groups of six breakpoint
positions, one group for each FM component.

For each of six envelopes, hexRamp makes six complete yarrow castings
and converts them with bits2int. Sorting preserves duplicates. Thus each
new ramp field uses 36 hexagrams (216 individual yarrow lines), as in
the supplied Max hexRamp.

The amplitude sequence is the original:

    initial 0 / 0.8 / 0.75 / 0.5 / 0.25 / 0.125 / 0

The six sorted integers specify when those six target levels occur.
Each note scales a tick to milliseconds with:

    target_time_ms = tick * size_ms / 64

For each component, all six target/duration/delay triplets are scheduled
into vline~ on note onset. Duplicate timestamps correspond to an
instantaneous transition. The final target is always zero; because
the maximum tick is 63 the envelope has finished by the nominal event
duration at tick 64. The displayed graphs show 65 sampled points in
normalized time, with zero after the last breakpoint.

The initial preset's six sets are exactly the saved Max values:

    23 28 30 50 58 63
     7 23 26 35 47 53
    11 25 32 35 55 59
    26 39 45 60 60 62
     3  5 25 33 60 62
    13 28 47 51 57 60

## Voice lifecycle and stereo field

A first-free allocator uses an instance-local array of 64 busy flags.
Repeated MIDI pitches can occupy distinct voices. No hard stealing:
if all 64 are active, the event is dropped and reported at the status
outlet. When the scheduled duration + 5 ms has elapsed, the voice turns
off DSP and reports its instance number as free. Panic cancels outstanding
voice timers and clears the allocation array.

The original updated Max voice's pan numbers are 0 / .33 / .45 / .55 /
.66 / 1. In this port they are interpreted as *linear* stereo locations
rather than Max's default circular map. Spread 0 puts all components at
the center; spread 1 restores those six linear positions. Pan gains are
equal power and smoothed over 20 ms.

For protection against overload the six components of a voice are
normalized by 1/6. The voice bank's gain is then scaled by
1/sqrt(max(1, active_voice_count)), smoothed over 30 ms, multiplied by
master volume and clipped at +/-0.95 as a final safety guard. This is a
deliberate port choice; it does not reproduce Max's gain~ sliders or
separate effects-send routing. Severe overload can still produce clipping,
so lower master volume if audible distortion occurs.

## Files

- hexFM-help.pd — audible integrated sequencer / instrument demonstration.
- hexFM-note.pd — admitted-note transaction, latching timbre and scheduling ramps before allocation.
- hexFM-cast5Q.pd / hexFM-qScalar.pd — five packed spectral hexagrams and binary endpoint projections.
- hexFM-timbreValues.pd / hexFM-duration.pd — independent sixth duration consultation and mapping.
- hexFM-mutation.pd / hexFM-mutationWrite.pd — instance-local timing arrays and per-line controls.
- hexFM-trajectory.pd / hexFM-trajectory~.pd / hexFM-qPart.pd — merged line curves and audio-rate interpolators.
- hexFM-paramView.pd / hexFM-lastValues.pd / hexFM-lastRow.pd — initial and related readouts from the allocated voice packet.
- hexFM-fieldTimbre.pd / hexFM-fieldRamp.pd — independent mode dispatch and selected-value caches.
- hexFM-bankTimbre.pd / hexFM-bankRamp.pd — 64-slot double-buffered banks, lazy initialization and rebuild.
- hexFM-fixedTimbre.pd / hexFM-timbreValues.pd — fixed control readout and scaled yarrow-derived lists.
- hexFM-duration.pd — shared sixth-cast mapping to the 100–30000 ms event window.
- test_banks_runtime.py — headless bank integration test, awaiting actual Pd execution.
- hexFM-ui~.pd — graph-on-parent instrument, controls and stereo mix.
- hexFM-control.pd / hexFM-timbre.pd — parameter management and casting.
- hexFM-alloc.pd / hexFMVoice~.pd — allocation, release and DSP switching.
- hexFMComponent~.pd / hexFM-env~.pd — per-component FM and vline~ envelopes.
- hexRamp.pd / hexFM-cast6.pd / hexFM-sort6.pd — independent hexagram
  casting and six ascending breakpoint groups.
- bits2int.pd — reusable binary projection.
- hexFM-rampView.pd — normalized graphs of the six envelopes.
- hexSequencer.pd and its dependency patches — standalone sequencer 0.3.0, bundled for the combined demo.

## Verification

Run `python3 check_patches.py` to check Pd graph indexes, signal/control
ports, all 4096 quaternary-to-binary projections, 10,000 sorting, timing
and stereo-power trials, and the reference voice allocator.

For an actual local Pd integration and non-silence test:

    python3 test_runtime.py --pd /path/to/pd

On macOS, use the executable inside your installed Pd application's
Contents/Resources/bin/pd folder. The test starts a separate headless
Pd process and quits that process after checking binary conversion,
seeded ramp generation, all six displayed slices against preset and seeded
ramp data, voice exhaustion, release, sequencer-triggered
notes and a measurable audio signal. If Pd's headless audio clock is
unavailable, --control-only permits the control test to pass without
measuring a signal.

There is no Pd executable in the build environment. Static wiring and
reference calculation tests passed, but runtime/audio/GUI verification
remains to be done on an actual Pd installation. No CPU measurements
are claimed.

## Quaternary verification

    python3 check_trajectories.py

This checks all 4096 initial/related binary projections and simulates
the actual scheduling patch wiring for 701 note schedules, comparing
against an independent model. The simulation is narrowly scoped to
the control objects used in the scheduling graph; it does not run Pd
or DSP.

    python3 test_trajectory_runtime.py --pd /path/to/pd

This optional real-Pd test drives the mutation controls, verifies
per-line and per-field overrides and compares scheduled triplets with
the independent analytical curve. The expanded test_banks_runtime.py
also verifies initial, raw and related timbre diagnostics. Pd was not
available in the build workspace.

## Bank verification

The static graph / independent model check also exercises the new mode
selectors, cache reuse, double-buffer swap, rebuild restart, and all nine
mode combinations:

    python3 check_patches.py

To test the actual bank patches on macOS or Linux with Pd installed:

    python3 test_banks_runtime.py --pd /path/to/pd

It runs a separate headless Pd process, sends commands for Fixed, Bank,
and Recast modes, verifies seeded repeated slot selection, checks that
the old bank remains readable during rebuild, waits for each ready
message, and checks that replacing one bank leaves the other intact.
It exits the test process only. The existing test_runtime.py also checks
voice allocation and audio level, and test_sequencer_runtime.py checks
the bundled sequencer. Pd was unavailable in the build workspace, so
these live tests and visual/audio verification remain to be run locally.

### Per-event duration and spectral readout regression

    python3 test_event_values_runtime.py --pd /path/to/pd

This test initiates 16 events in Recast mode without reseeding between
events, checks for varied independently cast durations and spectral
values, and compares the allocated-voice eventDuration, eventInitial
and eventRelated reports to dumpSelection. It also checks that returning
to Fixed restores the untouched fixed template.

## Note gesture verification

Run python3 check_gestures.py for geometry, envelope and graph checks.
Run python3 test_gesture_runtime.py --pd /path/to/pd for an optional
headless Pd integration check of note packets, explicit packed casts,
independent automatic casts, and per-field timing arrays. Actual Pd
execution and listening are not available in the build environment.

# hexSequencer 0.3.0
**Synchronicity machine #1 — Pure Data port**

A self-modifying, control-rate sequencer based on the supplied Max patch.
This is a Pure Data Vanilla abstraction, not a C external or a granulator.
No DSP, external libraries, MIDI hardware, sound files or compilation are
required. Its MIDI note numbers can drive any instrument you choose.

**0.3.0 — event-duration bank and event trigger.** The first seven outlets remain compatible. The original pitch and traversal algorithms are unchanged.

**0.2.1 — organization-only revision.** The transport and pitch GUI controls now use named functional blocks and reusable instance-local command / silent-view adapters; the dispatch router is grouped separately. The sequence rules, port order, pitch mapping, seed behavior and default values remain unchanged. The visible panel is retained.

## Getting started

1. Keep all the .pd files in this folder together. Open
   `hexSequencer-help.pd` in Pd (macOS or Linux).
2. A fresh 64-line collective and two pitch tables are cast at startup, with the clock stopped.
   Click **STEP** once or **RUN** to start the internal clock.
3. Use **CAST** for an immediate new casting, **Rate_ms** for tempo,
   **Length** for the number of line states, **Cast pitches** to recast both
   pitch tables independently, and **Root_MIDI** for pitch
   transposition. The graph shows the mutable collective; the small
   horizontal indicator beneath it shows the most recent playhead position.
4. Try the `collective 1 2 0 3 1 0` message and single-step. It is a
   deterministic example that makes the reversals and mutations clear.
5. Watch the status messages in the Pd console. Turn RUN off to use an
   external clock. No audio will be heard until you connect an instrument.

In another Pd patch, instantiate `[hexSequencer]`. Give its inlet bangs
for external clocking, or use its internal clock. Its graphical
interface is a graph-on-parent panel; all logic is hidden behind it.
All arrays and control state are instance-local, using the parent $0.

## Collective and self-modification

Each array cell is a line, not a complete six-line hexagram. The default
collective consists of 64 lines; the length can be changed from 1 to 1024.

| Code | State | Result on encounter |
|---|---|---|
| 0 | Stable broken (yin) | No change |
| 1 | Stable solid (yang) | No change |
| 2 | Changing broken (old yin) | Becomes 1; reverse direction |
| 3 | Changing solid (old yang) | Becomes 0; reverse direction |

The included yarrowLine / yarrowRound / yarrowCount abstractions are the
existing physical-process castYarrow implementation. Each line starts
with 50 stalks, sets one aside, executes three random divisions with
literal counting by fours, and converts the final bundle to 6, 7, 8 or 9.
The conventional 1/16, 5/16, 7/16 and 3/16 probabilities emerge from
the physical procedure, not from a weighted selection of line states.

### One clock tick

1. If completion was flagged on the previous tick, cast a new collective,
   keeping the current direction and beginning at its corresponding edge.
2. Read the current cell and compute its MIDI note using the incoming
   direction and the original line state.
3. Resolve a changing line in place, reverse direction, and decrement
   the count of remaining changing lines. Stable lines do nothing.
4. Compute the next position. While any changing lines remain, traversal
   wraps at the ends of the sequence. When none remain, the new direction
   determines which edge ends the final traversal.
5. Publish the committed step metadata and its MIDI note. If the final
   edge has been reached, emit completion; the next pulse recasts.

The clock does not count another fixed 64 pulses after stasis. It finishes
the actual remainder of the traversal. If the final mutation itself
occurs at the terminal edge in the new direction, there is no remaining
tail. If a cast starts entirely stable, it has one full traversal before
regeneration. Length one works as a special case of the same algorithm.

An automatic or manual cast resets the pitch repeat filter and begins at
the edge for the current direction (index 0 forward, final index reverse).
The current direction itself persists across casts. This is an explicit
design choice, not a requirement inferred from the original Max file.
A manual direction message changes direction without moving the already
scheduled next index. Stop, then direction + cast, to restart from a
specific edge.

The graph is a visualization copy of the state array, not the engine
array. Use the collective message, not drawing in the graph, to install
new state.

## Harmonic system

The two complementary hexatonic (whole-tone) scales from _hex are:

| Degree (bottom-up) | Solid / A | Broken / B |
|---|---|---|
| 1 | C (0) | C# (1) |
| 2 | D (2) | D# (3) |
| 3 | E (4) | F (5) |
| 4 | F# (6) | G (7) |
| 5 | G# (8) | A (9) |
| 6 | A# (10) | B (11) |

Each field now contains four independently cast pitch entries indexed by
the line state (0, 1, 2, 3). Every entry is determined by a complete
six-line physical yarrow consultation. The existing bits2int projection
converts its initial yin/yang polarities (bottom line = least significant
bit) to an integer N from 0 to 63.

    degree = N % 6
    octave = floor(N / 6) % registers
    MIDI = root + 2*degree + parity + 12*octave

The line's state selects the table entry; the playhead position has no
bearing on pitch. The scale is determined by the selected table's parity
(A = 0 and B = 1). For example, if the A1 hex cast encodes 31, the degree
is 1 (D) and the octave index is 5 modulo the register count. With root
60 and one register, A1 is MIDI 62. With three registers, A1 is MIDI 86.
Separate consultations can produce the same pitch; no uniqueness filter
or extra random choices are imposed.

**Mode 0 (default) — directional fields:** Forward direction selects A
and reverse direction selects B. A changing line uses the incoming
direction and raw line state, then resolves and reverses. The reversal
affects the next event.

**Mode 1 — polarity fields:** Stable/changing solid (1 or 3) selects A;
stable/changing broken (0 or 2) selects B, regardless of direction.
A changing line uses its original state for the current note. On a
subsequent encounter it selects the entry for the resolved state.

The two rows in the interface show the actual MIDI pitches in the
tables, in state order 0, 1, 2, 3. The root defaults to MIDI 60 (C4).
The register count (1–4) sets the number of octave registers available
to the casts. Changes to root or registers recompute the displayed
pitches without recasting. Root is limited to 0–80 to keep every pitch
in the MIDI range.

**Independent casting:** CAST (or cast) replaces the sequence only. The
automatic completion and recast also retain the pitch tables. Cast
pitches replaces both pitch tables without restarting the sequence,
moving the playhead, changing direction, mutating lines, or changing
the running state. castA and castB replace only the indicated table.
New pitch values take effect at the next tick; a repeated identical
note is still subject to the usual repeat filter. The pitch caster has
its own random state and pitchseed message, independent of seed.

By default successive identical MIDI values are suppressed, matching the
Max patch's change object. The status outlet still reports every tick.
Enable Repeat_notes (repeat 1) for a separate pitch event per step.

## Messages

| Message | Meaning |
|---|---|
| bang / step | Advance exactly one tick (also with internal clock stopped). |
| run 0 / run 1 | Stop / start the internal clock. |
| stop / start | Same as run 0 / run 1. |
| rate 125 | Internal tick interval in ms (1–600000). |
| cast | Replace the collective with a new yarrow cast. |
| length 64 | Change length (1–1024) and cast immediately. |
| root 60 | Base MIDI note (0–80). |
| mode 0 / mode 1 | Directional or polarity pitch fields. |
| registers 1 | Number of octave registers (1–4). |
| repeat 0 / repeat 1 | Suppress / emit consecutive identical pitches. |
| direction 0 / direction 1 | Set forward / reverse. |
| seed 42 | Seed the sequence caster; does not cast automatically. |
| castPitches | Recast both pitch tables independently of the collective. |
| castA / castB | Recast only A / only B. |
| pitchseed 42 | Seed the pitch caster independently; does not cast. |
| dumpPitches | Report the eight raw cast integers, A0–A3 then B0–B3. |
| collective 1 2 0 3 1 0 | Install a custom collective and set its length. |
| dump | Emit the current mutable collective without changing it. |

Invalid collective messages are rejected without modifying the engine.
Numeric parameters are clamped to the indicated ranges. Changes to
root, mode and registers are applied to the next tick. Avoid feeding
synchronous output events directly back to the control inlet; use
[delay 0] to defer a feedback command to the next Pd logical instant.

## Outlets (left to right)

The first seven outlets are unchanged; three event outlets are appended.

1. MIDI pitch (float, integer note 0–127).
2. Reset bang (at every new cast / custom collective installation).
3. Current original line state before mutation (0–3).
4. Direction after mutation (0 forward, 1 reverse), also on cast or override.
5. Current step index (zero-based).
6. New collective bang.
7. Status/event messages:

       pitchTables <A0> <A1> <A2> <A3> <B0> <B1> <B2> <B3>
       collective <state0> <state1> ...
       step <index> <before> <after> <direction> <midi> <changing-count> <complete-flag>
       stasis
       complete
       error invalid_collective
       error unknown_command ...

8. Note duration (milliseconds).
9. Event trigger (bang).
10. Atomic note message (note <midi> <duration_ms>).

For each emitted event the legacy MIDI pitch is sent first, then duration, then the atomic note message, and finally the trigger bang. repeat 1 emits a new event on every tick; with repeat 0, suppressed pitches also suppress duration and event trigger. The collective/status metadata still reports every tick. Use the atomic note message OR the three separate outlets, not both.

Every step sends the original/resolved state, the post-mutation direction,
the pitch calculated before mutation, the live changing-line count, and
the completion flag. The step record is emitted before the MIDI pitch;
stasis/complete notifications follow the pitch on the same logical tick.
A stasis notification also occurs when a newly installed cast is already stable.
A complete event is emitted once, and the next pulse automatically recasts.

## Fixed example

With direction 0, mode 0, root 60 and registers 1, load:

    collective 1 2 0 3 1 0

The following is an illustrative result using raw cast tables
A = [12, 31, 44, 27] and B = [58, 17, 4, 23]. Your actual tables will
vary according to the consultations.

| Tick | Index | Before → after | Direction after | MIDI | Changing |
|---|---:|---|---:|---:|---:|
| 1 | 0 | 1 → 1 | 0 | 62 | 2 |
| 2 | 1 | 2 → 1 | 1 | 64 | 1 |
| 3 | 0 | 1 → 1 | 1 | 71 | 1 |
| 4 | 5 | 0 → 0 | 1 | 69 | 1 |
| 5 | 4 | 1 → 1 | 1 | 71 | 1 |
| 6 | 3 | 3 → 0 | 0 | 71 | 0 |
| 7 | 4 | 1 → 1 | 0 | 62 | 0 |
| 8 | 5 | 0 → 0 | 0 | 60 | 0 |

Stasis occurs on tick 6, completion on tick 8; tick 9 recasts and
plays the first cell of the new collective.

## Source layout

- hexSequencer.pd — graph-on-parent interface, local arrays and outlets.
- hexSeq-control.pd — message routing, clock and parameter management.
- hexSeq-cast.pd — generate lines with the existing yarrow abstractions.
- hexSeq-load.pd — validate and install a supplied collective.
- hexSeq-ready.pd — initialize traversal and count changing states.
- hexSeq-step.pd — atomic read / pitch / mutate / advance transaction.
- hexSeq-pitchCast.pd — independent yarrow consultations and pitch-table storage.
- hexSeq-pitchLookup.pd — raw state and field selection.
- hexSeq-note.pd / hexSeq-pitchCell.pd — shared cast-to-MIDI formula and display.
- castYarrow.pd / bits2int.pd — complete casts and binary projection.
- hexSeq-emit.pd — outlet formatting, note filtering and events.
- yarrowLine.pd, yarrowRound.pd, yarrowCount.pd — physical-process casting.
- hexSequencer-help.pd — examples and event monitor.

## Validation

`python3 check_sequencer.py` checks Pd connection and port indexes, runs
43,688 exhaustive small-collective reference-model traversals in both
directions, tests larger collectives, pitch class and MIDI range invariants,
and enumerates the physical yarrow probabilities.

For actual Pd execution, run:

    python3 test_sequencer_runtime.py --pd /path/to/pd

Omit --pd if Pd is in your PATH. On macOS, the executable is normally
inside the Pd application bundle at Contents/Resources/bin/pd; use the
actual installed application path. The test launches a separate headless
Pd process, sends deterministic commands, and checks its status and pitch
output. It quits only the headless test process.

The build environment had no Pd runtime. Static wiring and independent
model tests passed, but the live Pd patch and graphical rendering still
need verification in your installed version of Pd.

## Duration casting (0.3.0)

Eight independent physical yarrow consultations form a duration bank (A0–A3
forward, B0–B3 reverse, using the original line state and incoming direction).
The initial polarity of each six-line casting is encoded as an integer N
in 0–63. The time mapping is logarithmic:

    duration = lower * (upper / lower) ** (N/63)

The two endpoints are sorted internally if entered in reverse order.
Defaults: 50 and 700 milliseconds. Limits: 1–30000 milliseconds.
The result is a note duration, not the metro interval. Overlapping events are
allowed. Recasting pitch or the sequence does not change this bank.

| Message | Effect |
|---|---|
| durationMin 50 | Lower endpoint (ms). |
| durationMax 30000 | Upper endpoint (ms). |
| castDurations | Independently recast all eight duration entries. |
| durationseed 42 | Seed only the duration caster. |
| dumpDurations | Report the eight raw cast integers as durationTables. |

A fixed duration is obtained by setting both endpoints to the same number.
The combined hexSample help uses repeat 1, interval 180 ms and 60–600 ms
duration bounds. The sampler is not required for this abstraction.

The static and model tests do not replace live Pd tests. Run
python3 test_duration_runtime.py --pd /path/to/pd to verify event ordering,
the independent duration bank, and the repeat filter.

# Pure_Data

A place for Pd development and bespoke tools, including network audio
externals, reusable abstractions and instruments developed for the
[_hex](https://github.com/nanofortran/_hex) and
[netChimes](https://github.com/nanofortran/netChimes2027) projects.

## Externals

| Project | Version | Description |
| --- | --- | --- |
| [icecast~](externals/icecast/) | 0.1.0 | Icecast audio streaming external; see its README for macOS and Linux builds. |
| [wsjson](externals/websocket/) | 0.3.0 | WebSocket JSON client with filtering, reconnect support, and independent live and query sockets in netChimes mode. |

## Pure Data Vanilla abstractions

| Project | Version | Description |
| --- | --- | --- |
| [netchimes](abstractions/netchimes/) | 0.2.0 | Public v2 live listener and historical query client; includes query-only `netchimesQuery`; requires wsjson 0.3.0. |
| [hexHistory](abstractions/hexHistory/) | 0.2.0 | Native Pd visualization of twelve overlapping hexagrams derived from public netChimes strike history; requires wsjson 0.3.0 and compiled hexHistoryCore. |
| [castYarrow](abstractions/castYarrow/) | 0.1.0 | Independent I Ching casting abstraction simulating the yarrow-stalk procedure. |
| [hexSequencer](abstractions/hexSequencer/) | 0.3.0 | Independent self-modifying quaternary-hexagram sequencer; MIDI pitch, note length and event bang with independently cast pitch and duration tables. |
| [grainVoice](abstractions/grainVoice/) | 0.1.0 | Single grain voice, staggered grain trains, sample loader and graphical control abstraction; baseline for hexGrain. |

## Instruments

| Project | Version | Description |
| --- | --- | --- |
| [hexFM](instruments/hexFM/) | 0.4.1 | 64-voice, six-component FM instrument with independent spectral and note-level gain/position/width quaternary trajectories, note envelope and bundled hexSequencer 0.3.0. |
| [hexSample](instruments/hexSample/) | 0.1.0 | 16-voice sampler; six resizable buffers, hexagram selection, direction/reversal, gain, spatial position, and stereo width. | 
| [hexGrain](instruments/hexGrain/) | 0.4.1 | Six dedicated granular pitch streams controlled by harmonic, registral and amplitude hexagrams; built-in independent yarrow casters, adjustable density, master pitch and volume. |
| [windGrain](instruments/windGrain/) | 0.1.1 | Stereo, bang-triggered 16-voice granular sampler for wind-actuated events. |
| [windFlow](instruments/windFlow/) | 0.1.1 | Continuous granular sampler with 64 independent grain clocks, ADSR, autonomous drift, hexatonic pitch trajectories and DSP sleep. |

The instrument and abstraction directories are self-contained snapshots.
Keep each project's patches and included original synthetic demo WAV
together; duplicated helper abstractions are intentional to preserve
the standalone packages. Avoid putting multiple projects with identically
named helpers on one global Pd search path.

### Getting started

Open the indicated help patch in Pd Vanilla and follow the project's README.
The synthesis and casting abstractions and instruments do not need C compilation or additional
externals. The netchimes abstraction requires the compiled wsjson 0.2.0 external. Enable DSP for the audio instruments and start at a moderate
monitoring level.

- [castYarrow-help.pd](abstractions/castYarrow/castYarrow-help.pd)
- [grainVoice~-help.pd](abstractions/grainVoice/grainVoice~-help.pd)
- [grainTrain-ui~-help.pd](abstractions/grainVoice/grainTrain-ui~-help.pd)
- [hexFM-help.pd](instruments/hexFM/hexFM-help.pd) — includes the hexSequencer; [standalone sequencer help](abstractions/hexSequencer/hexSequencer-help.pd).
- [hexGrain-ui~-help.pd](instruments/hexGrain/hexGrain-ui~-help.pd)
- [windGrain~-help.pd](instruments/windGrain/windGrain~-help.pd)
- [windFlow~-help.pd](instruments/windFlow/windFlow~-help.pd)

External build instructions and tests remain in their respective directories.

### Development history

The hexGrain revisions are preserved in Git history at
`instruments/hexGrain/`, in order:

- **0.1.0:** eight-grain hexagram instrument.
- **0.2.0:** six dedicated streams and harmonic/registral fields.
- **0.3.0:** optimized six-line engine, selectable grain density and master pitch.
- **0.4.0:** independent amplitude field, built-in yarrow casters and master volume.
- **0.4.1:** organization-only cleanup of parameter processing, file loading and hexagram readouts.

Consult the project README at each historical commit for that version's
specific instructions. Do not merge files from different versions.
The two saved grainVoice 0.1.0 archive names contained identical bytes;
the repository preserves the baseline once.

The hexFM 0.4.1 package remains self-contained (including a synchronized copy of hexSequencer 0.3.0). The sequencer also has its own standalone directory at `abstractions/hexSequencer/`. See its [README](instruments/hexFM/README.md) for revision history, command reference and tests. Its three independent note-level gesture casts complement the five spectral trajectories. The same snapshot is available in [_hex](https://github.com/nanofortran/_hex/tree/main/pd/hexFM).

The readability revisions of hexFM, hexGrain, windFlow, windGrain and hexSequencer group controls into named functional sections, use instance-local message buses and preserve explicit signal-rate paths. No intended synthesis or sequencing changes; existing help patches and public APIs remain compatible.

### Validation

Included Python static-patch and mathematical/model checks pass for each
imported version. The checks do not replace interactive Pd testing, audio
audition, or real-time CPU/performance measurements. No new live Pd runtime
test was performed for the synthesis package imports. For hexFM 0.4.1, patch, sequencer, quaternary trajectory and gesture geometry checks pass; live audio and CPU usage remain unverified.

## Other directories

- `instruments/hexGranul8/` — earlier project-name placeholder; see hexGrain
  for the saved granular instrument implementation.
- `examples/` — example patch scaffolding.
- `docs/` — development documentation scaffolding.

## hexSample~ and event sequencing

Open [hexSample-help.pd](instruments/hexSample/hexSample-help.pd) for the coupled hexSequencer 0.3.0 / hexSample~ 0.1.0 demonstration. The sampler has six resizable slots, synthetic diagnostic buffers for the help patch, one-shot and gated voices, pitch-rate transposition and smooth quaternary playback/spatial trajectories. The original seven sequencer outlets remain compatible; the new independent note duration, event bang and atomic note message are appended. Static/model tests passed; live Pd audio, CPU and visual checks remain pending.


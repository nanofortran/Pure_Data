# hexHistory 0.2.0 — direct netChimes query

Control-rate Pd object for observing a sensor's retained strike sequence
as twelve overlapping quaternary hexagrams. This replaces the 0.1.0 SSH
bridge with the independent public netChimes query WebSocket.

## Install on macOS

Install the updated wsjson 0.3.0 first (libwebsockets and Jansson are the
same dependencies as before); from Pure_Data repository:

```sh
cd externals/websocket
make PD_INCLUDE="/Applications/Pd-0.55-2.app/Contents/Resources/src"
make test PD_INCLUDE="/Applications/Pd-0.55-2.app/Contents/Resources/src"
make install PD_INCLUDE="/Applications/Pd-0.55-2.app/Contents/Resources/src"
cd ../../abstractions/hexHistory
make PD_INCLUDE="/Applications/Pd-0.55-2.app/Contents/Resources/src"
make test
make install PD_INCLUDE="/Applications/Pd-0.55-2.app/Contents/Resources/src"
```

Adjust Pd path if needed. Linux uses the installed m_pd.h directory.
Add `~/Documents/Pd/externals/wsjson` and
`~/Documents/Pd/externals/hexHistory` to Pd's search path. Restart Pd
after replacing wsjson. Open `hexHistory-help.pd` in its folder.
The help patch auto-loads a clearly marked synthetic demo.

For actual history the separate query service must already be running
at the default `wss://mediatedspaces.net:7779/` (or set the URL with
`server wss://your-host:your-port/`). Click Connect, enter a real canonical
sensor ID and click Refresh. No SSH credentials, Python scripts,
or local TCP bridge are needed. The object uses `[netchimesQuery]`,
which wraps the query side of `[wsjson @netchimes]`. The live connection
is not enabled by hexHistory.

The selected sensor is distinct from the source of the last loaded
snapshot. Failed or incomplete transport replies do not overwrite it.
A valid response with zero wind events displays an empty snapshot.
The server retains up to 100 wind+heartbeat observations combined;
the wind-only history may have fewer than 100 strikes.

## Interface and messages

- Connect / Disconnect: independent query WSS connection.
- Refresh: one wind-only history request (up to 100 retained strikes).
- Demo / Clear: local synthetic fixture or empty history.
- Aperture 6–100: Hann-weighted window width; fractional values accepted.
- `sensor ID`, `server wss://host:7779/`, `cafile /path/to/ca.pem`,
  `debug 1`, `connect`, `disconnect`, `refresh`.
- `history 1 2 4 4 4 6 ...`: manual oldest-first 1–6 strikes,
  up to 100. This inlet message is different from the netchimes query
  API's history request; the abstraction translates Refresh internally.
- `snapshot <id> <timestamp> <count> <strikes...>`: atomic snapshot
  transport input; count must match.
- `window <6..100>`, `demo`, `clear`, bang, `gui`.

Twelve columns oldest to newest, six lines bottom-up, packed code or
`--`, one-based window centre. Native Pd `[cnv]` canvases are drawn
in graph-on-parent abstractions. Black stable, blue changing with
x/o markers, gray unresolved with ?. No graphics library.

Core evaluates exactly the v0.1 contour and Hann field: endpoint runs
are unresolved, repeated strikes inherit the surrounding run's state,
initial/resolved polarities are weighted separately; ties at 0.5 are solid.
States 0 stable broken, 1 stable solid, 2 changing broken, 3 changing solid.
Line 1 can only be changing broken and line 6 only changing solid
when observed under this initial linear contour rule. At full aperture,
all twelve window centres coincide. No invented missing evidence.

Left outlet one message per column:

```text
hex column centre packed mask s1 s2 s3 s4 s5 s6 p1 ... p6 q1 ... q6 n1 ... n6
```

Column and centre are zero-based; line arrays bottom-up.
Packed -1 if incomplete, mask low bit = bottom line; state or
continuous polarity -1 for unresolved; n is support count.
Right outlet snapshot status, done, connection, errors, GUI diagnostics
and query status. Snapshot status precedes the twelve row messages.

Tests: make test verifies the C core. The wsjson tests verify the
independent query protocol/session. The pure interface and core
are unchanged except for replacing the temporary network transport.
In headless Pd 0.55-2 with a mocked WebSocket transport, the panel
received eight synthetic strikes, output twelve complete hexagrams (3414),
and checked 318/318 GUI bindings. No actual production server connection
is implied by these tests.

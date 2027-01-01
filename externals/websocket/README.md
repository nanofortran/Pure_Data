# wsjson 0.3.0

A native Pure Data (Pd Vanilla) C external for bidirectional WebSocket
communication and field-based JSON routing. Not tied to a particular server
or JSON key.

## Compile and install

This is a **source** release. Compile it for the same architecture and Pd float
ABI as your installed Pd. No audio I/O or DSP is required.

### macOS

Install Apple's command-line tools if needed (`xcode-select --install`).
With Homebrew installed:

```sh
brew install pkgconf libwebsockets jansson openssl@3
cd Pure_Data/externals/websocket
make PD_APP="/Applications/Pd-0.55-2.app" all test install
```

Substitute your installed Pd application name for the example above. The
macOS Makefile automatically adds `_DARWIN_C_SOURCE`, discovers Homebrew's
pkg-config paths, and includes the headers from `brew --prefix openssl@3`.
For a different OpenSSL installation override `OPENSSL_PREFIX`. The
existing Linux compiler flags are unchanged.

Keep the repository directory layout intact (the installer also copies
`../../abstractions/netchimes/`). If Pd is in another location or its application does not include `m_pd.h`,
substitute the directory containing that header from your Pd installation or
matching Pd source tree. For example, `make PD_INCLUDE="$HOME/pure-data/src"`.
Do not point PD_INCLUDE at the header file itself. If you already built
icecast~, reuse the same PD_INCLUDE. Use `make clean` before rebuilding for
another architecture or after changing compiler flags. Make sure your Homebrew
dependencies and Pd run on the same architecture (arm64 or x86_64).

By default installation places `wsjson.pd_darwin`, both help patches, the `netchimes.pd` abstraction and this
README in `~/Documents/Pd/externals/wsjson/`. In Pd, add that exact directory
via Preferences > Path if necessary, restart Pd and create `[wsjson data:7]`.
Right-click the object and choose Help. The dependencies remain linked
dynamically to Homebrew; leave them installed.

### Linux (Debian / Ubuntu)

```sh
sudo apt install build-essential puredata puredata-dev pkg-config libwebsockets-dev libjansson-dev
cd Pure_Data/externals/websocket
make
make install
```

Default header directory is `/usr/include/pd`. Override with PD_INCLUDE if
needed. To choose an install directory, use
`make install INSTALL_DIR="$HOME/.local/lib/pd/extra/wsjson"`.
Add the resulting directory to Pd's search path if necessary.

The Makefile uses pkg-config to obtain dependency flags; if it cannot find
jansson or libwebsockets, check the packages and PKG_CONFIG_PATH. No libraries
or binaries are bundled with the source.

## Quick start: local WebSocket server

Create `[wsjson data:7]`. This accepts messages shaped like:

```json
{"data":[1,2,3,4,5,6,7]}
```

Seven data outlets correspond to indexes 0–6 from left to right. An eighth
outlet (far right) reports connection status and errors.

1. Start the included local mock server (see [TESTING.md](TESTING.md)) and send
   `server ws://127.0.0.1:8765` to the inlet, or supply your own server URL.
2. Connect a toggle directly to the inlet; switch it ON.
3. Connect another toggle through a message box `debug $1` to the inlet
   to see incoming/outgoing text in Pd's console.
4. Connect the seven data outlets to your patch and the status outlet to
   `[route connected enabled state error]` or `[print ws-status]`.

The object starts disconnected. In the help patch the local mock server URL
is configured via loadbang, but CONNECT remains off. For a remote server,
set its URL explicitly (use `wss://` for TLS). Change the selectors to match
your server's actual protocol.

## Creation arguments / filtering

Arguments determine the number and order of outlets at object creation.

| Object | JSON it matches | Data outlets |
|---|---|---|
| `[wsjson temperature humidity]` | `{"temperature":22.4,"humidity":61}` | 2 |
| `[wsjson data:7]` | `{"data":[1,2,3,4,5,6,7]}` | 7 |
| `[wsjson data[0] data[3] data[6]]` | same as above | 3 |
| `[wsjson data:list]` | same as above | 1 list |
| `[wsjson sensor environment:3 strike]` | `{"sensor":"A","environment":[21,60,110],"strike":1}` | 5 |
| `[wsjson @root:7]` | `[1,2,3,4,5,6,7]` | 7 |

- `key`: match a top-level JSON key containing a scalar.
- `key:N`: split an array of **exactly N** values across N consecutive outlets.
- `key[index]`: select an individual zero-based array index.
- `key:list`: output one Pd list from an array of any supported length.
- `@root`: match the JSON document itself rather than a named key; supports
  the same suffixes. Reserved word, not a literal object key.
- Missing keys produce no output. If a present field/group has the wrong
  type or length, that group produces no values and the status outlet reports
  an error; independent valid groups still emit.
- Output among matched outlets is right-to-left, retaining the declared left
  to right outlet order. In particular, `data:7` validates a complete sample
  before emitting any of its seven values.
- JSON numbers become Pd floats; exact integers too large for Pd's float
  precision become decimal symbols (for example 13-digit timestamps).
  Strings become symbols, booleans become 0/1, null becomes the symbol
  `null`. Flat arrays can become Pd lists. Nested objects and arrays
  within flat lists are not supported. A split/indexed array element may
  itself be a flat list.
- Explicit `@path/...` selectors traverse nested object keys and array indexes:
  `[wsjson @path/sensors/0/id @path/collections/0/members:list]`.
  Escape a literal slash with `~1` and tilde with `~0`; numeric segments
  are indices when the current value is an array. The existing suffixes
  `:N`, `:list` and `[index]` still apply to the selected value.
  Selected values must be scalar or supported flat arrays, not arbitrary
  nested documents. The reserved `@path/` prefix is new.
- Limits: 64 data outlets, 64 elements per output list, 2,048 bytes per
  string, 512 KiB per complete received WebSocket message and 64 KiB per outgoing text message. Binary messages and invalid
  JSON are rejected. Fragmented text messages are reassembled.

## Messages

| Message | Action |
|---|---|
| `server wss://host:port/path` | Set endpoint; if enabled, switch to the new endpoint |
| `1` | Enable connection to configured server |
| `0` | Disconnect, cancel retries, discard pending sends |
| `connect` | Same as 1 |
| `connect ws://host:port/path` | Set endpoint and enable |
| `disconnect` | Same as 0 |
| `reconnect 1` | Enable auto-retry (default) |
| `reconnect 0` | Disable auto-retry |
| `reconnectrate 10` | Set retry interval in seconds; default 10, range 0.1–3600 |
| `retry 10` | Alias for reconnectrate |
| `debug 1` / `debug 0` | Print inbound/outbound text / stop new debug prints (default off) |
| `subprotocol netchimes.v2` | Require one negotiated subprotocol; set while disconnected |
| `subprotocol` | Clear required subprotocol (default) |
| `cafile /path/to/ca.pem` | Trust a custom CA file, configured while connection is off |
| `cafile` | Return to default TLS trust configuration, while off |
| `status` | Report connection, configuration, counters and fields |

Standard schemes are `ws://` (plain) and `wss://` (TLS).
`was://` is accepted as a convenience alias for `wss://`.
TLS verifies the certificate chain and hostname; no insecure bypass is exposed.
An untrusted/self-signed certificate needs an appropriate trusted CA file.
WebSocket redirects are not followed. Server passwords, cookies, custom
headers are not supported. A configured subprotocol must be negotiated
exactly; a missing or different server-selected token is rejected.

Reconnect attempts occur after failure or loss of the socket while the toggle
is enabled and auto-retry is on. The delay is measured from failure, not from
the start of a connection attempt. Heartbeats help detect silent dead sockets.
If the entire Pd process or host goes down, use a separate process supervisor
to relaunch the patch; the external cannot restart itself.

## Sending to the server

Pd message boxes use **spaces**, not unescaped commas.

| Pd message | WebSocket text payload |
|---|---|
| `send 1 2 3 4 5` | `[1,2,3,4,5]` |
| `sendarray data 1 2 3` | `{"data":[1,2,3]}` |
| `sendvalue temperature 22.4` | `{"temperature":22.4}` |
| `sendvalue sensor chime-A` | `{"sensor":"chime-A"}` |
| `sendtext hello world` | `hello world` |
| `sendjson <JSON text>` | Validated literal JSON (including nested objects/arrays) |

Pd floats become JSON numbers (decimal rounding follows Pd's float precision);
Pd symbols become JSON strings. `sendtext` joins its atoms with one space
and sends literal text, bypassing JSON encoding. To include literal Pd
separator characters, escape them in the message box.

Sends are accepted only while connected. Pending sends are discarded on
disconnect or endpoint change, so stale sensor/control messages are not
replayed after a reconnect. The status counter `sent` counts accepted
WebSocket writes, not server acknowledgments. The server must understand the
message formats you choose; the external does not impose an application
protocol.

## Status and debug

The rightmost outlet emits:

- `enabled 0/1`: whether the connection is requested.
- `state idle/connecting/connected/reconnecting/disconnecting/error`: current phase.
- `connected 0/1`: actual connectivity (separate from intended enable).
- `error <category> [selector]`: diagnostic.
- On `status`: received, matched, ignored, malformed, dropped, queued,
  sent, send_dropped, send_queued, reconnect, reconnectrate, debug,
  outlets and fields.

Debug prints text before field outputs even when JSON is malformed, unmatched
or has invalid groups. Long messages are split into console-sized chunks.
Binary and over-limit text do not get full debug dumps. Debug is not a packet
capture; the bounded queues may drop events under load. Turn debug off for
unattended deployment if possible.

## netChimes v2

Use the companion `[netchimes]` Pd abstraction for this protocol. It
wraps the explicit `[wsjson @netchimes]` native adapter, which shares
the worker with the generic external, requests discovery, tracks
subscription acknowledgements and restores selections on reconnect.
See `../../abstractions/netchimes/README.md` in the repository or
`netchimes-README.md` after installation. No credentials are required.

Generic `wsjson` can also connect manually with `subprotocol netchimes.v2`
and `server wss://mediatedspaces.net:7778/`, then use `sendjson` to request
a manifest and set a subscription. It does not automatically subscribe.
The adapter routes live events separately from historical observations
and emits manifest records in bounded scheduler batches rather than
interning a large raw document as a Pd symbol.

Network I/O is performed by a worker, not Pd's scheduler/DSP thread. Bounded
queues hold up to 128 incoming events (4 MiB aggregate wire bytes,
not a bound on parsed JSON heap overhead) and 64 outgoing messages. The main
thread emits at most 16 queued events every 10 ms. Check the dropped counters
if processing a high-rate stream.

## Tests

`make test` compiles and runs the parser/selector, protocol, and mocked
adapter session tests.

**Live verification (December 26, 2026):** The project owner successfully
compiled and installed wsjson 0.2.0 on Apple Silicon macOS using Pd 0.55-2,
libwebsockets 5.1.0 and Jansson 2.15.1. All three automated test suites passed.
The installed netchimes abstraction connected to the production endpoint
`wss://mediatedspaces.net:7778/` and received live sensor data in Pure Data.
See [TESTING.md](TESTING.md) for validation scope and repeatable tests.

## Source layout

- wsjson.c: Pd class, messages, outlets, JSON encoding.
- ws_client.c / ws_client.h: WebSocket/TLS client, worker, queue, reconnect and subprotocol.
- json_decode.c: URL, subprotocol, nested selector parsing and JSON decoding.
- netchimes_protocol.c / netchimes_pd.c: protocol validation and adapter.
- wsjson-help.pd: interactive help and test patch.
- tests/: C unit tests and a Python loopback WebSocket server.

Dependencies: libwebsockets and Jansson. Written to be built against Pd Vanilla.


## Independent netChimes query connection (0.3.0)

The existing `[wsjson @netchimes]` mode and `[netchimes]` abstraction
now support two independent transports: live `wss://mediatedspaces.net:7778/`
with subprotocol `netchimes.v2`, and query
`wss://mediatedspaces.net:7779/` with `netchimes.query.v2` (query service
must be separately installed and enabled on the server). Each has its
own connection, retry state, status, request IDs and worker queue.
Live `connect` and subscription controls are unchanged; the query
transport is lazily created on first configuration/connect.

Send `queryconnect` (or `query 1`) independently of live `connect`.
Then, when `query_connected 1` appears:
`history 100 wind nrf52840:0123456789abcdef`. The actual sensor ID must
be registered. See the netchimes abstraction documentation for full
history formats, query configuration and querying latest/manifest.
Historical data never appears in the live wind, heartbeat or serendipity
outlets. Generic selector-based wsjson mode is unchanged and can connect
manually to either service with the corresponding subprotocol.

The installed `[netchimesQuery]` convenience abstraction only needs
query commands and one metadata outlet. `[hexHistory]` consumes the
atomic `history_strikes` response directly; no SSH or Python bridge.

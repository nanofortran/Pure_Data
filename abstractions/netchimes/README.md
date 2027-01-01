# netchimes 0.2.0

Public netChimes v2 listener for Pure Data Vanilla. Requires wsjson 0.3.0.
`netchimes.pd` is an abstraction wrapping the native `[wsjson @netchimes]`
adapter. It uses the same worker and TLS verification as generic wsjson.
No DSP, gateway credentials, admin access or extra ports are necessary.

## Install

Build and install the external from the repository root:

```sh
cd externals/websocket
make
make test
make install
```

See the external README for macOS/Linux dependencies and PD_INCLUDE.
The installer copies both help patches and this abstraction into
`~/Documents/Pd/externals/wsjson/` by default. Add that exact directory
to Pd's path. Restart Pd after replacing the old binary. Open
`netchimes-help.pd` or right-click `[netchimes]` and choose Help.

## Quick start

Create `[netchimes]`, connect a toggle, and enable it. It starts OFF.
The default server is `wss://mediatedspaces.net:7778/` and the required
WebSocket subprotocol is `netchimes.v2`. Defaults subscribe to all sensors
and wind, heartbeat and serendipity channels. There is no publisher mode.

Two status messages matter: `connected 1` is the WebSocket handshake;
`subscribed 1` means the server acknowledged the requested subscription.
Live outlets only emit while subscribed, and only the selected sensors
and channels are delivered. On reconnect, the adapter automatically
requests a fresh manifest and restores the last desired subscription.

## Four outlets, left to right

1. **Wind:** list `sensor_id chime temperature humidity lux voltage`.
   The ID is a Pd symbol, chime is 1–6, environmental values are floats.
   Use `[unpack s f f f f f]`. Example:
   `nrf52840:0123456789abcdef 3 9.2 79 97.22 3.84`.
2. **Heartbeat:** same list, with the symbol `null` instead of the chime.
   Use `[unpack s s f f f f]`. Heartbeats cannot trigger the wind outlet.
3. **Serendipity:** bang; no fictional sensor ID or measurement.
4. **Status/metadata:** anything messages suitable for `[route ...]`.
   Includes connectivity, subscription, discovery, saved readings,
   errors and queue statistics.

The environmental units are °C, percent RH, lux and volts. For exceptionally
large values outside Pd float range the decoder preserves a decimal symbol.
`timestamps 1` appends a server receipt-time UTC ISO string to both live
lists and changes serendipity from bang to a timestamp symbol.
Default off avoids interning a new Pd symbol for every event in long-running
installations. Historical results always include their receipt timestamp.

## Messages

| Message | Meaning |
|---|---|
| `1` / `connect` | Enable connection |
| `0` / `disconnect` | Disconnect and cancel retries |
| `server wss://host:7778/` | Change endpoint (default given above) |
| `subscribe *` | All sensors |
| `subscribe ID1 ID2` | Explicit sensor IDs, up to 512; replaces prior selection |
| `subscribe` | No sensor IDs (serendipity still possible) |
| `collection buffalo` | Resolve collection ID using the current manifest; replace selection |
| `channels wind heartbeat serendipity` | Set channel list; omit channels to exclude them |
| `channels` | No channels |
| `manifest` | Ask for current manifest and emit its rows on right outlet |
| `latest ID1 ID2` | Fetch last saved observation for up to 16 IDs |
| `timestamps 1` / `timestamps 0` | Toggle live timestamps |
| `reconnect 1` / `reconnect 0` | Automatic reconnect on/off, default on |
| `reconnectrate 5` | Retry seconds, default 10 |
| `debug 1` / `debug 0` | Log message types and sizes, default off |
| `cafile /path/to/ca.pem` | Optional trusted CA, only disconnected; empty resets |
| `status` | Report connection/subscription and queue counts |

Collections are never sent to the server as subscription names. The adapter
resolves the collection's explicit member IDs, refreshes it when the
manifest revision changes, and requests another subscription if membership
changes. Empty/missing/oversized collections never become wildcard; a
missing collection or one with more than 512 members reports an error and
subscribes to no sensors. The serendipity channel remains independent.
Use actual sensor and collection IDs returned by discovery, not display names.
Subscription rejection remains visible as error and subscribed 0;
correct the selection or reconnect.

## Right outlet protocol

- `enabled 0/1`, `state ...`, `connected 0/1`, `subscribed 0/1`
- `manifest version sensor_count collection_count` on each accepted manifest.
- When explicitly requesting `manifest`, a bounded batch of:
  - `sensor id name latitude longitude` (coordinates may be symbol `null`)
  - `collection id name category`
  - `member collection_id sensor_id`
  - `manifest_end` (end of enumeration)
- `latest sensor_id wind|heartbeat chime|null temp humidity lux voltage received_at`
  or `latest sensor_id none`. **Only metadata**, never live event outlets.
- `error category` (transport/protocol/server rejection).
- `received`, `dropped`, `malformed`, `send_dropped`, `queued` on status.

The manifest is refreshed automatically when the server announces a revision.
Collections and explicit ID subscriptions are retained in memory across socket
reconnects, not across process restarts. Keep your configuration messages in
the Pd patch (e.g., sent by loadbang before enabling the connection).
A large manifest is processed in C; explicit metadata enumeration emits up to
16 records per 10-ms Pd scheduler tick, rather than a huge raw JSON symbol.
The worker is asynchronous but Pd and the public internet are not hard
real-time. Use status counters to monitor overload.

## Testing

`netchimes-help.pd` includes a local loopback option and live server option.
The parser, protocol and mocked adapter automated tests passed.
On December 26, 2026 the project owner confirmed a successful macOS
build (Apple Silicon, Pd 0.55-2) and live sensor data reception in Pure
Data from `wss://mediatedspaces.net:7778/`. The production connection
and live subscription/data reception are working on that Mac. Individual
live heartbeat/serendipity, reconnection, collection changes, and historical
requests have not yet been separately confirmed on the production server.
See the external's TESTING.md for detailed verification and test steps.


## Independent query socket

The same `[netchimes]` / `[wsjson @netchimes]` instance can receive
live events and make queries simultaneously. Keep using `connect`
and `subscribe` for live events. Separately connect the query socket
with `queryconnect` or `query 1`; both sockets start OFF. The default
query endpoint is `wss://mediatedspaces.net:7779/` with subprotocol
`netchimes.query.v2`. It must be deployed on the server first.
No public history request is sent to the live socket.

| Message | Independent query action |
| --- | --- |
| `queryserver wss://host:7779/` | Set query URL |
| `queryconnect` / `querydisconnect` / `query 1` / `query 0` | Enable/disable query |
| `history 100 wind ID1 ID2` | Fetch limit 1–100; wind, heartbeat or both; one to four registered IDs |
| `querylatest ID1 ID2` | Most recent saved observation, up to 16 IDs |
| `querymanifest` | Enumerate manifest through the query connection |
| `querystatus` | Query transport status |
| `queryreconnect 1` / `queryreconnectrate 10` | Query reconnect controls |
| `querydebug 1` | Query debug (types and sizes) |
| `querycafile /path/to/ca.pem` | Query-specific optional CA, set disconnected |

Check `query_connected 1` before requesting. One query request in
flight at a time, with five-second timeout. Reconnect does not replay
a request; manually request again. Live commands and outputs remain
independent, including the existing live `manifest` and `latest`
commands for backwards compatibility.

All replies on outlet four. In particular:

- `query_connected 0/1`, `query_enabled 0/1`, `query_state ...`,
  `query_error category`, query queue/status counters.
- `history ID count [kind chime|null temp humidity lux voltage timestamp]...`,
  one bounded flat message per requested sensor, oldest first.
- `history_strikes ID latest_wind_timestamp count chime1 ... chimeN`,
  exactly one atomic wind-only sequence per requested sensor, 0–100.
  Empty wind history uses `--` timestamp and zero count. Identical
  consecutive strikes are preserved. `history_end` follows all groups.
- `query_latest ID kind chime temp humidity lux voltage timestamp`
  or `query_latest ID none`.
- `query_manifest version sensor_count collection_count` followed by
  bounded `query_sensor`, `query_collection`, `query_member` rows and
  `query_manifest_end`.

The new `[netchimesQuery]` convenience wrapper is query-only in normal
use, with one metadata outlet and familiar commands `connect`,
`disconnect`, `server`, `latest`, `manifest`, `status`, `debug`,
`cafile`, `reconnectrate`, `reconnect` (and 0/1 toggle). It translates
them to the corresponding query messages. `history` is unchanged.
Use `netchimesQuery-help.pd` for examples.

# Testing wsjson 0.3.0

## Current 0.3.0 release validation

- Three C test executables pass with Jansson 2.14 and Pd 0.55-2 headers.
  Query coverage includes distinct transports and reconnect state, strict
  request correlation, historical chronology and empty history, manifest
  and latest replies, and no historical events on live outlets.
- In a real headless Pd 0.55-2 runtime, with an explicitly mocked WebSocket
  transport, the new query abstraction and hexHistory panel processed eight
  chronological wind events into twelve complete packed hexagrams (3414)
  and reported all 318 / 318 GUI bindings. This is a Pd integration test
  with synthetic observations, not a live network test.
- Server-side query tests separately cover a real local TLS/WebSocket
  handshake, read-only bounded history, and rejection of gateway credentials
  and live-only commands.
- A full native build with libwebsockets for this release and production
  query connection on macOS/Linux remain to be tested.

## Previous 0.2.0 release validation

The parser, protocol and mocked Pd adapter tests pass with Jansson 2.14
and Pd 0.55.2 headers. The adapter tests exercise the real C state logic,
including acknowledgement gating, resubscription, collection revisions,
metadata output and saved-vs-live separation. The development workspace did not include a full libwebsockets/Pd
runtime; subsequent target-machine verification is recorded below.

The project owner successfully compiled wsjson 0.2.0 on Apple Silicon
with Pd 0.55-2, libwebsockets 5.1.0 and Jansson 2.15.1; all three test
suites passed. The successful build required `-D_DARWIN_C_SOURCE` and
the Homebrew OpenSSL 3 include path in addition to the POSIX feature
macro. These macOS-specific settings are now included in the Makefile.

### Live production verification — December 26, 2026

The project owner confirmed that the installed external connects and
receives sensor data in Pd on macOS from the live netChimes v2 server
(`wss://mediatedspaces.net:7778/`). This validates the tested production
WSS connection and subscription/data reception path on that Mac, in
addition to the successful compile and automated tests above.

Not explicitly confirmed in the live session: reconnection after a
network interruption, collection membership changes, the heartbeat and
serendipity outlets separately, and saved-reading/manifest commands.
These are covered by the automated or simulated protocol tests where
applicable; repeat live tests as needed before unattended installation.
A full v0.2.0 build and live test on Linux remain to be completed.

## Previous 0.1.0 validation

Verified in a Linux x86-64 environment with Pd Vanilla 0.55.2,
libwebsockets 4.3.5 and Jansson 2.14:

- C unit tests: selector grammar, field routing, URL parsing, debug capture.
- Built and loaded the compiled Pd external.
- Local ws:// and wss:// connection and routing.
- WSS loopback with an explicitly trusted self-signed test certificate.
- Rejection of that certificate without the CA override.
- Four sending formats and raw text echo; debug toggle.
- Malformed and unmatched messages, array length errors with independent
  valid groups, index and list routing, fragmentation, binary rejection,
  null, booleans, string and large timestamp conversion.
- Reconnection after server closure; reconnect rate 0.5 seconds.
- Connection toggle off cancels retries; endpoint switch while enabled
  directs subsequent sends to the new server.

For the historical 0.1.0 test run, macOS compilation/loading and production
server data transfer were not yet verified. See the current release
validation above for the subsequent 0.2.0 macOS live test.
No macOS binary is supplied. This release is source code.

## Repeat a local test

Install dependencies and build as described in README.md.

```sh
make test
python3 -m venv .venv
source .venv/bin/activate
pip install websockets
python tests/mock_server.py
```

Open wsjson-help.pd in Pd, click the localhost server message, and enable
CONNECT. The server sends increasing seven-element arrays once per second.
Enable DEBUG and use the send message boxes to see received payloads on the
mock server's terminal and their echo in Pd. The echo object will be ignored
by the data:7 filter but visible with DEBUG enabled. Toggle off to close.

For a deliberately mixed stream and server-initiated disconnects, launch
`python tests/mock_server.py --scenario` instead; the script sends valid,
invalid and fragmented messages, then closes the socket after three seconds.

Optional TLS test (requires openssl):

```sh
openssl req -x509 -newkey rsa:2048 -nodes -days 1 \
  -keyout /tmp/wsjson-test-key.pem -out /tmp/wsjson-test-cert.pem \
  -subj /CN=localhost -addext 'subjectAltName=DNS:localhost'
python tests/mock_server.py --host localhost --port 8765 \
  --cert /tmp/wsjson-test-cert.pem --key /tmp/wsjson-test-key.pem
```

In Pd, while disconnected, send `cafile /tmp/wsjson-test-cert.pem`,
then `server wss://localhost:8765` and toggle on.
Without the cafile override, the self-signed cert should be rejected.
These disposable keys are for local testing only, not for a public server.


## netChimes v2 loopback and live test

From the external source directory after building and installing:

```sh
python tests/mock_netchimes.py
```

Open netchimes-help.pd. Click the local server message, `subscribe *`,
then enable CONNECT. Expect CONNECTED and SUBSCRIBED, a wind list, a
heartbeat list, and serendipity bang. Click manifest: the right outlet
lists the sample sensor and collection. Click latest: a saved event
is emitted as metadata, not a live wind trigger. Click collection buffalo
and observe its membership. Run with `--cycle` to close the connection
after three events; confirm automatic re-subscription after each reconnect.
Run with `--no-subprotocol` to verify a missing negotiated token is rejected.
For production, use the default server message and replace test IDs with
real IDs from the manifest. No gateway keys or admin password are needed.


## Query extension (0.3.0)

The C tests exercise the independent query client, request routing
to the correct transport, reply correlation, historical isolation,
empty sequences, manifest/latest query replies and query reconnect
without changing the live connection. The query service's real TLS/WSS
tests are in netChimes2027 servers/v2/test/query.test.mjs.
Physical macOS compilation and actual deployed dual-socket connectivity
remain required before calling this release production-tested.

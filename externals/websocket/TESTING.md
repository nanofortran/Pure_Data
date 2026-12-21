# Testing wsjson 0.1.0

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

Not yet verified: actual compilation/loading on macOS; actual netChimes data
transfer against mediatedspaces.net:7777 (the test environment returned
HTTP 503, so live protocol compatibility still needs checking).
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

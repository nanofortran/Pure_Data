# Verification — version 0.1.0

The development workspace ran Debian Linux (x86_64), not macOS.
The macOS bundle target and Homebrew instructions therefore remain to
be tested on a real Mac. No macOS binary is included.

## Executed checks

- Compiled the external with GCC, C11, warnings enabled, Pd Vanilla
  0.55.2 headers, libshout 2.4.6 API, LAME, libvorbis and libogg.
  No compiler warnings were emitted.
- Loaded the external and help patch using Pd Vanilla 0.55.2 in
  headless mode. Pd created the object without missing-object or
  connection errors.
- Executed the included concurrent ring-buffer test: all 300,000
  frames in both channels verified in sequence, including the
  wraparound of the unsigned indices.
- Executed the included encoder test for both codecs, mono and stereo,
  at 32, 44.1 and 48 kHz (12 files). All outputs were recognized with
  the expected codec, sample rate and channel count by ffprobe;
  FFmpeg decoded all files without errors.
- Broadcast test signals from Pd through a local Icecast 2.4.4 instance
  using MP3 stereo and Ogg Vorbis mono at 44.1 kHz. Listener-side
  captures were recognized as the expected audio format by ffprobe.
  Status reported streaming, no dropped frames, and a successful
  transition to idle after disconnect.
- Verified server-side stream names, channel counts, sample-rate
  metadata and content types in Icecast's source logs.
- Reconnected MP3 automatically when an initially unavailable Icecast
  server started, and again after it was stopped and restarted.
  A subsequent listener capture was valid MP3 stereo.
- Verified MP3 stereo streaming through a direct TLS listener using
  a locally trusted test certificate matching the hostname localhost.
  The listener-side HTTPS capture was recognized as MP3 stereo.
  Connecting via a literal IP was rejected by libshout's certificate
  hostname check; connecting with a hostname whose IPv6 address was
  not bound by the server also failed. The successful test bound the
  TLS listener to the resolved loopback address. No certificate checks
  were bypassed.
- With the final compiled revision, changed one stereo Pd object from
  MP3 to Ogg Vorbis by disconnecting, sending a different format and
  mount, and reconnecting. Listener captures were recognized as
  MP3 stereo and Vorbis stereo respectively.

These were short development tests, not a long-duration streaming
benchmark. Hardware audio, Apple Silicon/Intel dylib compatibility,
Apple code-signing/loading behavior, sustained network congestion, DNS
timeouts, and deployment to the user's actual Icecast server remain
untested. The loopback server was started with temporary test-only
credentials and stopped on completion. No real server or credential
was accessed.

The unit tests can be rerun with make test; see README.md for the
macOS build and a manual end-to-end check using the help patch.

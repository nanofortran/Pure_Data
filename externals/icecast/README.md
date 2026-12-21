# icecast~ — version 0.1.0

A native C signal-rate external for Pure Data Vanilla that broadcasts live
audio to an Icecast server. Select MP3 or Ogg Vorbis without recompiling.
The macOS build is the initial target; the Makefile also provides a Linux
target for development and testing.

This is a source release, not a pre-built macOS binary.

## Build on macOS

Prerequisites: Pd Vanilla, the Xcode Command Line Tools, and Homebrew.
Native Apple Silicon and Intel builds are supported by the Makefile's
architecture-neutral source; compile with dependencies of the same
architecture as the running Pd application. Do not mix ARM and Intel
Homebrew libraries (for example, a Rosetta Pd with ARM Homebrew libraries).

In Terminal, install the command-line tools if needed:

```sh
xcode-select --install
```

Then use Homebrew to install the codec/network development libraries:

```sh
brew install pkgconf libshout lame libvorbis libogg
```

Unzip the source package and enter the project directory:

```sh
cd icecast-tilde
```

The external needs Pd's SDK header, `m_pd.h`, ideally from the version of Pd
you actually run. If the application is /Applications/Pd.app and includes
the header at Contents/Resources/src/m_pd.h, run:

```sh
make
```

For a versioned Pd application, first locate the header with:

```sh
find /Applications -name m_pd.h -print
```

Then point the Makefile at the actual directory containing m_pd.h. For
example (replace the example version with your actual version):

```sh
make PD_INCLUDE="/Applications/Pd-0.55-2.app/Contents/Resources/src"
```

If Pd's app bundle doesn't contain the header, obtain the matching Pd source
release from https://github.com/pure-data/pure-data and point PD_INCLUDE at
its src/ directory.

The resulting bundle is `icecast~.pd_darwin`. To inspect architecture and
linked libraries:

```sh
file 'icecast~.pd_darwin'
otool -L 'icecast~.pd_darwin'
```

The binary links dynamically to Homebrew's libraries; it is not intended to
be copied to a computer that lacks those libraries.

Install to a personal externals folder:

```sh
make install
```

This copies the binary, help patch and README to
`~/Documents/Pd/externals/icecast~`. To install elsewhere, set INSTALL_DIR
when invoking make install. If Pd does not find the object, add this
directory to Pd's search paths (Preferences > Path), or use
`[declare -path /your/path/to/icecast-tilde]`. You can also simply open
`icecast~-help.pd` next to the compiled external.

## Build on Linux (Ubuntu / Debian)

The Makefile automatically selects the Linux build target. These instructions
use APT on Ubuntu and Debian; on other Linux distributions, install the
equivalent development packages.

### 1. Install dependencies

```sh
sudo apt update
sudo apt install git build-essential pkg-config puredata puredata-dev \
  libshout-dev libmp3lame-dev libvorbis-dev libogg-dev
```

If Pd Vanilla is already installed separately, use headers matching that
installation rather than mixing Pd versions or float precisions. The
`puredata-dev` package supplies the headers required to build the external.

On Ubuntu, if APT cannot locate `puredata-dev`, enable the Universe
repository and retry:

```sh
sudo apt install software-properties-common
sudo add-apt-repository universe
sudo apt update
sudo apt install puredata puredata-dev
```

Check the dependencies and installed Pd header:

```sh
pkg-config --modversion shout vorbisenc ogg
dpkg -L puredata-dev | grep '/m_pd.h
```text
[icecast~]      stereo (default)
[icecast~ 2]    stereo: left and right signal inlets
[icecast~ 1]    mono: one signal inlet

    left~    right~
      |        |
  [ icecast~ 2 ]
       |
     status messages
```

The left signal inlet also accepts configuration and control messages.
There is one message outlet, not an audio outlet. Separate mono signal
connections are expected, rather than a Pd multichannel signal bus.

## Quick start

Open the included help patch, which provides quiet sine-wave test signals.
Turn on DSP and set the following messages (substitute your own server
details). These are Pd message-box contents, not Terminal commands.

```text
host 127.0.0.1
port 8000
username source
password YOUR_SOURCE_PASSWORD
tls 0
format mp3
mount /stream.mp3
bitrate 128
name My Pd Stream
description Live interactive audio
genre experimental
public 0
connect
```

The example above assumes a **local plaintext Icecast test listener**.
For a remote TLS-enabled server, select its TLS listener port and use
`tls 1` (the default). A custom trust certificate file can be supplied with
`cafile /path/to/ca.pem`. The code does not disable certificate verification.
Use the DNS hostname covered by your certificate; some libshout versions
do not accept literal-IP certificate identities. If localhost resolves to
IPv6, ensure that Icecast listens on that address, too.

The listening URL for the local example is
`http://localhost:8000/stream.mp3`. For a remote TLS listener, use the
corresponding HTTPS URL, subject to the server's mount/listener configuration.

**Do not save a real source password in a shared Pd patch.** Enter it at
runtime; Pd messages and patches are not a secret store. The password is not
printed by this external. If the server only supports plaintext, use a
trusted local network or arrange a secured connection. Do not send sensitive
credentials over an untrusted network.

To switch to Vorbis, wait for a disconnect and use:

```text
disconnect
format ogg
mount /stream.ogg
quality 0.4
connect
```

Disconnect and reconnect when changing codec, metadata, or connection
settings. This creates a new source session and new codec headers; existing
listeners may need to reconnect. If you prefer automatic mount names,
send `mount auto` to select /stream.mp3 or /stream.ogg based on the codec.

## Messages

| Message | Default | Meaning |
|---|---|---|
| `host <hostname>` | localhost | Icecast hostname/IP, not a URL |
| `port <1–65535>` | 8000 | Source listener port |
| `username <symbol>` | source | Source username |
| `password <text>` | empty | Source password; required before connect |
| `mount /path` | auto | Explicit mount point or `mount auto` |
| `format mp3` / `format ogg` | mp3 | Codec; `vorbis` is an alias for `ogg` |
| `bitrate <kbps>` | 128 | MP3 CBR, 32/40/48/56/64/80/96/112/128/160/192/224/256/320; some rates/modes may be rejected by LAME |
| `quality <number>` | 0.4 | Ogg Vorbis VBR quality from -0.1 to 1.0, equivalent to encoder q -1 to 10 |
| `name <text>` | Pure Data stream | Icecast stream name |
| `description <text>` | empty | Stream description |
| `genre <text>` | empty | Genre |
| `url <symbol>` | empty | Stream's associated web URL |
| `public 0/1` | 0 | Directory-listing preference, subject to server settings |
| `tls 0/1` | 1 | 1: direct TLS (HTTPS-style) listener; 0: unencrypted |
| `cafile <path>` | system default | Optional PEM CA file for TLS |
| `reconnect 0/1` | 1 | Automatic retry on transient failures |
| `connect` | — | Request a source session |
| `disconnect` | — | Cancel pending/retrying connection or end active source session |
| `status` | — | Report status/configuration/counters |

Text fields permit up to 511 UTF-8 bytes. Names, descriptions and genres
may contain multiple Pd atoms, joined with spaces. Literal numeric passwords
are best supplied as symbols (Pd can normalize numeric atoms). Optional text
fields can be cleared by sending the selector without arguments. Explicit
mount points must start with a slash, and should use the proper codec suffix.

There is intentionally no independent samplerate setter: the encoder follows
Pd's actual signal sample rate, limited for this initial release to 32000,
44100 or 48000 Hz. A change in the DSP sample rate restarts the stream with
new headers. Set the desired rate in Pd's Audio Settings.

## Status outlet

The object's status is polled every 100 ms on Pd's scheduler and emits a
state and connected flag on changes. Example:

```text
state connecting
connected 0
state streaming
connected 1
```

States: idle, waiting_dsp, connecting, streaming, reconnecting,
disconnecting, error. `connected 1` means the source session opened and
codec headers were accepted by the local send path; it is not evidence
that listeners can successfully tune in.

`status` also outputs format, host, port, mount, name, public, channels,
samplerate, bitrate (MP3) or quality (Vorbis), tls, reconnect,
buffer_frames, dropped_frames, bytes_queued.

```text
error connection_failed -2
state reconnecting
```

Errors consist of a symbolic category plus a numeric libshout result
where applicable, otherwise zero (unsupported_sample_rate reports the
requested DSP rate). Some servers may not distinguish authentication
from mount rejection in their response. The Pd console reports invalid
configuration messages. To route connection state, use
`[route connected state error]`.

Counters are cumulative over the object's lifetime. dropped_frames counts
frames lost when the PCM ring is full, not all possible gaps in delivery.
bytes_queued counts encoded bytes accepted by libshout's local send path,
not remote acknowledgements. Pd's normal single-precision message floats
round very large counters. Connection loss intentionally discards stale
PCM. No audio data is recorded on disk by the external.

## Architecture and limitations

- Pd's DSP routine performs a bounded, preallocated copy into a
  single-producer/single-consumer ring of 65,536 frames. It does no
  allocation, locking, encoding, DNS or socket I/O.
- Each object owns a worker thread, codec instance and libshout connection.
  Configuration and status are exchanged using a short mutex outside
  the DSP routine; ring indices are lock-free C11 atomics.
- LAME encodes MP3, libvorbis/libogg encode Vorbis, and libshout handles the
  Icecast source protocol. The DSP sample stream provides the pacing.
- An encoded send-queue ceiling of 128 KiB and PCM ring capacity bound
  queued data. A full PCM ring drops new frames rather than blocking DSP.
- Transient errors trigger backoff from 1 to 30 seconds while reconnect
  is enabled. Authentication/certificate/configuration failures that
  libshout identifies as permanent require a new connect request.
- A five-second absence of PCM data closes the source and can trigger
  reconnection. DSP must remain active to maintain a broadcast; v0.1
  does not generate replacement silence when DSP is stopped.
- A sample-rate change restarts the current stream. Format/metadata
  changes are connection-time only. No live song metadata, resampling,
  Opus, or arbitrary channel counts in this release.
- Explicit disconnect attempts a short encoder flush; Pd object deletion
  instead signals its independent worker to shut down asynchronously,
  so deleting the object doesn't wait for DNS or socket teardown.
  Actual OS resolver delays can outlast the connection timeout.
- This is an initial source implementation, not a certified continuously
  deployed streaming appliance. Test on your Mac/server before an
  unattended installation.

## Testing

```sh
make test
```

The test target exercises SPSC ring ordering, index wrap and encoder
output for mono and stereo at all three supported rates. It writes twelve
short audio files under tests/. If ffprobe is available, verify them with:

```sh
for f in tests/test-*.mp3 tests/test-*.ogg; do
  ffprobe -v error -show_entries stream=codec_name,sample_rate,channels "$f"
done
```

For an end-to-end test, run an Icecast instance you control, enter its
source credentials in the help patch, enable DSP, connect with MP3, tune
a player to the mount and listen. Disconnect and repeat with Ogg
Vorbis. Test deliberate network loss before installing unattended.

See TESTING.md for checks performed during development.

## Dependencies / further reading

- Pd external API: https://github.com/pure-data/externals-howto
- Icecast and libshout: https://icecast.org/
- LAME: https://lame.sourceforge.io/
- Vorbis and Ogg: https://xiph.org/vorbis/
- Homebrew: https://formulae.brew.sh/formula/libshout

The code uses libshout 2.4.6's modern content-format and metadata APIs.
No third-party libraries or headers are bundled. A distribution license
for the original project source has not been selected.

```

The original implementation was tested with libshout 2.4.6 and Pd Vanilla
0.55.2 (see [TESTING.md](TESTING.md)). Ubuntu 24.04 LTS provides libshout
2.4.6. Older distributions may provide an earlier libshout release;
if the compiler reports missing libshout APIs, use a compatible newer
development library.

### 2. Get the source and compile

```sh
git clone https://github.com/nanofortran/Pure_Data.git
cd Pure_Data/externals/icecast
make
```

If you already cloned the repository, enter its `externals/icecast`
directory instead. If you downloaded the original ZIP, extract it and enter
the `icecast-tilde` directory.

By default, the Makefile looks for `m_pd.h` in `/usr/include/pd`. If the
header is installed elsewhere, locate it using the command above (or find it
in your Pd source tree), then set `PD_INCLUDE` to the directory containing
the header. For example, if it is located at `/usr/include/m_pd.h`:

```sh
make PD_INCLUDE=/usr/include
```

When changing build settings or rebuilding an existing binary, run
`make clean` before compiling.

The build produces `icecast~.pd_linux`. Inspect it and its dynamically
linked libraries:

```sh
file 'icecast~.pd_linux'
ldd 'icecast~.pd_linux'
```

If `ldd` reports any libraries as not found, install the missing runtime
dependencies before opening Pd.

### 3. Install and launch

```sh
make install
```

The default installation directory is
`~/Documents/Pd/externals/icecast~`. Alternatively, install to a directory
of your choice:

```sh
make install INSTALL_DIR="$HOME/pd-externals/icecast~"
```

If you specified a custom `PD_INCLUDE` for compilation, pass the same
setting to `make install` as well. No root privileges are needed for a
user-local installation.

Add the chosen directory to Pd's search paths (Preferences > Path), or
open the help patch directly alongside the built external:

```sh
pd 'icecast~-help.pd'
```

### 4. Test

From the source directory, run the included ring-buffer and encoder tests:

```sh
make test
```

The encoder tests generate MP3 and Ogg files in `tests/`. For an optional
inspection tool, install `ffmpeg` (which includes `ffprobe`):

```sh
sudo apt install ffmpeg
```

For a live streaming check, open the help patch, enable DSP, configure
your Icecast server and enter your source password at runtime. See
the Quick start section below for connection and format settings.

## Object

```text
[icecast~]      stereo (default)
[icecast~ 2]    stereo: left and right signal inlets
[icecast~ 1]    mono: one signal inlet

    left~    right~
      |        |
  [ icecast~ 2 ]
       |
     status messages
```

The left signal inlet also accepts configuration and control messages.
There is one message outlet, not an audio outlet. Separate mono signal
connections are expected, rather than a Pd multichannel signal bus.

## Quick start

Open the included help patch, which provides quiet sine-wave test signals.
Turn on DSP and set the following messages (substitute your own server
details). These are Pd message-box contents, not Terminal commands.

```text
host 127.0.0.1
port 8000
username source
password YOUR_SOURCE_PASSWORD
tls 0
format mp3
mount /stream.mp3
bitrate 128
name My Pd Stream
description Live interactive audio
genre experimental
public 0
connect
```

The example above assumes a **local plaintext Icecast test listener**.
For a remote TLS-enabled server, select its TLS listener port and use
`tls 1` (the default). A custom trust certificate file can be supplied with
`cafile /path/to/ca.pem`. The code does not disable certificate verification.
Use the DNS hostname covered by your certificate; some libshout versions
do not accept literal-IP certificate identities. If localhost resolves to
IPv6, ensure that Icecast listens on that address, too.

The listening URL for the local example is
`http://localhost:8000/stream.mp3`. For a remote TLS listener, use the
corresponding HTTPS URL, subject to the server's mount/listener configuration.

**Do not save a real source password in a shared Pd patch.** Enter it at
runtime; Pd messages and patches are not a secret store. The password is not
printed by this external. If the server only supports plaintext, use a
trusted local network or arrange a secured connection. Do not send sensitive
credentials over an untrusted network.

To switch to Vorbis, wait for a disconnect and use:

```text
disconnect
format ogg
mount /stream.ogg
quality 0.4
connect
```

Disconnect and reconnect when changing codec, metadata, or connection
settings. This creates a new source session and new codec headers; existing
listeners may need to reconnect. If you prefer automatic mount names,
send `mount auto` to select /stream.mp3 or /stream.ogg based on the codec.

## Messages

| Message | Default | Meaning |
|---|---|---|
| `host <hostname>` | localhost | Icecast hostname/IP, not a URL |
| `port <1–65535>` | 8000 | Source listener port |
| `username <symbol>` | source | Source username |
| `password <text>` | empty | Source password; required before connect |
| `mount /path` | auto | Explicit mount point or `mount auto` |
| `format mp3` / `format ogg` | mp3 | Codec; `vorbis` is an alias for `ogg` |
| `bitrate <kbps>` | 128 | MP3 CBR, 32/40/48/56/64/80/96/112/128/160/192/224/256/320; some rates/modes may be rejected by LAME |
| `quality <number>` | 0.4 | Ogg Vorbis VBR quality from -0.1 to 1.0, equivalent to encoder q -1 to 10 |
| `name <text>` | Pure Data stream | Icecast stream name |
| `description <text>` | empty | Stream description |
| `genre <text>` | empty | Genre |
| `url <symbol>` | empty | Stream's associated web URL |
| `public 0/1` | 0 | Directory-listing preference, subject to server settings |
| `tls 0/1` | 1 | 1: direct TLS (HTTPS-style) listener; 0: unencrypted |
| `cafile <path>` | system default | Optional PEM CA file for TLS |
| `reconnect 0/1` | 1 | Automatic retry on transient failures |
| `connect` | — | Request a source session |
| `disconnect` | — | Cancel pending/retrying connection or end active source session |
| `status` | — | Report status/configuration/counters |

Text fields permit up to 511 UTF-8 bytes. Names, descriptions and genres
may contain multiple Pd atoms, joined with spaces. Literal numeric passwords
are best supplied as symbols (Pd can normalize numeric atoms). Optional text
fields can be cleared by sending the selector without arguments. Explicit
mount points must start with a slash, and should use the proper codec suffix.

There is intentionally no independent samplerate setter: the encoder follows
Pd's actual signal sample rate, limited for this initial release to 32000,
44100 or 48000 Hz. A change in the DSP sample rate restarts the stream with
new headers. Set the desired rate in Pd's Audio Settings.

## Status outlet

The object's status is polled every 100 ms on Pd's scheduler and emits a
state and connected flag on changes. Example:

```text
state connecting
connected 0
state streaming
connected 1
```

States: idle, waiting_dsp, connecting, streaming, reconnecting,
disconnecting, error. `connected 1` means the source session opened and
codec headers were accepted by the local send path; it is not evidence
that listeners can successfully tune in.

`status` also outputs format, host, port, mount, name, public, channels,
samplerate, bitrate (MP3) or quality (Vorbis), tls, reconnect,
buffer_frames, dropped_frames, bytes_queued.

```text
error connection_failed -2
state reconnecting
```

Errors consist of a symbolic category plus a numeric libshout result
where applicable, otherwise zero (unsupported_sample_rate reports the
requested DSP rate). Some servers may not distinguish authentication
from mount rejection in their response. The Pd console reports invalid
configuration messages. To route connection state, use
`[route connected state error]`.

Counters are cumulative over the object's lifetime. dropped_frames counts
frames lost when the PCM ring is full, not all possible gaps in delivery.
bytes_queued counts encoded bytes accepted by libshout's local send path,
not remote acknowledgements. Pd's normal single-precision message floats
round very large counters. Connection loss intentionally discards stale
PCM. No audio data is recorded on disk by the external.

## Architecture and limitations

- Pd's DSP routine performs a bounded, preallocated copy into a
  single-producer/single-consumer ring of 65,536 frames. It does no
  allocation, locking, encoding, DNS or socket I/O.
- Each object owns a worker thread, codec instance and libshout connection.
  Configuration and status are exchanged using a short mutex outside
  the DSP routine; ring indices are lock-free C11 atomics.
- LAME encodes MP3, libvorbis/libogg encode Vorbis, and libshout handles the
  Icecast source protocol. The DSP sample stream provides the pacing.
- An encoded send-queue ceiling of 128 KiB and PCM ring capacity bound
  queued data. A full PCM ring drops new frames rather than blocking DSP.
- Transient errors trigger backoff from 1 to 30 seconds while reconnect
  is enabled. Authentication/certificate/configuration failures that
  libshout identifies as permanent require a new connect request.
- A five-second absence of PCM data closes the source and can trigger
  reconnection. DSP must remain active to maintain a broadcast; v0.1
  does not generate replacement silence when DSP is stopped.
- A sample-rate change restarts the current stream. Format/metadata
  changes are connection-time only. No live song metadata, resampling,
  Opus, or arbitrary channel counts in this release.
- Explicit disconnect attempts a short encoder flush; Pd object deletion
  instead signals its independent worker to shut down asynchronously,
  so deleting the object doesn't wait for DNS or socket teardown.
  Actual OS resolver delays can outlast the connection timeout.
- This is an initial source implementation, not a certified continuously
  deployed streaming appliance. Test on your Mac/server before an
  unattended installation.

## Testing

```sh
make test
```

The test target exercises SPSC ring ordering, index wrap and encoder
output for mono and stereo at all three supported rates. It writes twelve
short audio files under tests/. If ffprobe is available, verify them with:

```sh
for f in tests/test-*.mp3 tests/test-*.ogg; do
  ffprobe -v error -show_entries stream=codec_name,sample_rate,channels "$f"
done
```

For an end-to-end test, run an Icecast instance you control, enter its
source credentials in the help patch, enable DSP, connect with MP3, tune
a player to the mount and listen. Disconnect and repeat with Ogg
Vorbis. Test deliberate network loss before installing unattended.

See TESTING.md for checks performed during development.

## Dependencies / further reading

- Pd external API: https://github.com/pure-data/externals-howto
- Icecast and libshout: https://icecast.org/
- LAME: https://lame.sourceforge.io/
- Vorbis and Ogg: https://xiph.org/vorbis/
- Homebrew: https://formulae.brew.sh/formula/libshout

The code uses libshout 2.4.6's modern content-format and metadata APIs.
No third-party libraries or headers are bundled. A distribution license
for the original project source has not been selected.

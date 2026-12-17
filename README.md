# Pheme

Pheme is a desktop client for game streaming from [Apollo](https://github.com/ClassicOldSong/Apollo) and [Sunshine](https://github.com/LizardByte/Sunshine) hosts that **sends your microphone to the host**. You can use voice chat in games and talk on calls on the streaming PC while you play from another room.

It runs on Windows, and should also build for macOS and Linux (the code is cross-platform, but only Windows builds have been tested so far).

> **Name:** Pheme is the Greek goddess of voice and rumor. It's a fitting name for a client whose main addition is carrying your voice to the host.

## What Pheme adds

- **Microphone streaming.** Your mic is captured with SDL, encoded as Opus (48 kHz mono, 20 ms frames, with in-band FEC) and sent to the host over its own stream.
- **Encrypted mic packets.** Mic audio is encrypted with AES-GCM. This is a local protocol extension (`SS_ENC_MICROPHONE_GCM`, `0x10`), implemented in [vefilippo/moonlight-common-c](https://github.com/vefilippo/moonlight-common-c).
- **Device picker and level meter.** In *Settings → Audio* you can choose the input device and see a live level meter, so you can check the mic works before you connect.
- **Mute during a stream.** Press `Ctrl + Alt + Shift + K` or use the Quick Menu. While muted, Pheme sends silence instead of stopping, so the host's audio playback stays continuous and unmuting is instant.

The host must accept the microphone stream. Use [vefilippo/Apollo](https://github.com/vefilippo/Apollo), an Apollo build with mic passthrough. A standard Apollo or Sunshine host still works for video and audio, and simply ignores the mic.

Everything else comes from Artemis Qt and Moonlight Qt (see [History](#history)): hardware decoding (H.264, HEVC, AV1), HDR, up to 7.1 surround, clipboard sync, server commands, OTP pairing, the in-stream Quick Menu, fractional refresh rates, resolution scaling, virtual display control and gamepad support.

## Download

Portable Windows x64 builds are on the [Releases](https://github.com/vefilippo/pheme/releases) page. Unzip the archive and run `Pheme.exe`; the Visual C++ runtime is included.

**Coming from Artemis?** The first time Pheme starts, it imports your Artemis settings and paired hosts, so you don't need to pair again. Pheme installs alongside Artemis rather than replacing it.

### macOS

macOS builds come from the GitHub Actions workflow (`.github/workflows/dev-build.yml`, job *macOS Development Build*) and are unsigned. The first time you open the app, right-click it and choose **Open**. If macOS says the app "is damaged", run:

```bash
xattr -cr /path/to/Pheme.app
```

macOS asks for microphone permission the first time a stream starts with the mic enabled.

## Shortcuts

All keyboard shortcuts use the `Ctrl + Alt + Shift` prefix.

| Key | Action |
|-----|--------|
| `\` | Toggle the Quick Menu |
| `K` | Mute/unmute the microphone |
| `Q` | Quit stream |
| `E` | Quit stream and exit |
| `S` | Toggle performance stats |
| `X` | Toggle fullscreen |
| `M` | Toggle mouse capture mode |
| `Z` | Toggle input capture |
| `C` | Toggle cursor visibility |
| `V` | Paste clipboard text |
| `L` | Toggle pointer region lock |
| `D` | Minimize window |

| Gamepad | Action |
|---------|--------|
| `Select + L1 + R1 + Y` | Toggle the Quick Menu |
| `Start + Select + L1 + R1` | Quit stream |
| `Select + L1 + R1 + X` | Toggle performance stats |
| Long press `Start` | Toggle mouse emulation |

## Building

```bash
git clone --recursive https://github.com/vefilippo/pheme.git
cd pheme
```

The streaming library comes from the `moonlight-common-c` submodule ([vefilippo/moonlight-common-c](https://github.com/vefilippo/moonlight-common-c)). Clone with `--recursive`, or run `git submodule update --init --recursive`.

**Requirements:** Qt 6.7+ (6.8 recommended), FFmpeg, SDL2 and SDL2_ttf, OpenSSL, Opus.

**Windows:** Open a Qt command prompt in the repo root and run `scripts\build-artemis-arch.bat Release`. The architecture (x64 or arm64) comes from the Qt kit on your `PATH`. This works with the standalone Visual Studio 2022 Build Tools; a full Visual Studio install isn't needed. The portable zip includes the VC++ runtime.

**macOS:** Requires Xcode 14+ and `brew install qt6 ffmpeg opus sdl2 sdl2_ttf create-dmg`. Build with `qmake6 artemis.pro CONFIG+=release && make -j$(sysctl -n hw.ncpu)`, then run `scripts/generate-dmg.sh Release`.

**Linux:** Install the Qt 6, SDL2, FFmpeg, Opus, OpenSSL, VA-API/VDPAU and libdrm development packages, then run `qmake6 artemis.pro CONFIG+=release && make -j$(nproc)`.

## History

Pheme builds on several earlier projects:

1. **[Moonlight Qt](https://github.com/moonlight-stream/moonlight-qt)** by the [Moonlight Team](https://github.com/moonlight-stream) provides the core: the GameStream protocol, decoding, rendering and input.
2. **[Artemis Android](https://github.com/ClassicOldSong/moonlight-android)** by [ClassicOldSong](https://github.com/ClassicOldSong), the author of the Apollo host, added Apollo-specific features (clipboard sync, server commands, OTP pairing, virtual displays, UUID app launching).
3. **[Artemis Qt](https://github.com/wjbeckett/artemis)** by [wjbeckett](https://github.com/wjbeckett) brought those features to desktop and added the Quick Menu, fractional refresh rates, resolution scaling and multi-platform CI. [Support wjbeckett on Ko-fi](https://ko-fi.com/wjbeckett).
4. **[moonlight-qt-mic](https://github.com/logabell/moonlight-qt-mic)** by [logabell](https://github.com/logabell) supplied the original microphone capture, which Pheme ported onto Artemis Qt.
5. **Pheme** (this repo; formerly `vefilippo/artemis`) adds AES-GCM mic encryption, device selection, the level meter, mute, and Windows packaging fixes.

Thanks also to [LizardByte](https://github.com/LizardByte) for Sunshine.

## License

GPL v3. See [LICENSE](LICENSE).

# Pheme

Pheme is a desktop client for game streaming from [Apollo](https://github.com/ClassicOldSong/Apollo) and [Sunshine](https://github.com/LizardByte/Sunshine) hosts that **sends your microphone to the host**. You can use voice chat in games and talk on calls on the streaming PC while you play from another room.

Pheme started as a fork of **[Artemis Qt](https://github.com/wjbeckett/artemis) 0.6.7** (August 2025), the desktop client for Apollo, itself built on Moonlight Qt. Everything Artemis Qt does, Pheme does too; Pheme adds microphone streaming. See [Where Pheme comes from](#where-pheme-comes-from).

> **Name:** Pheme is the Greek goddess of voice and rumour. It's a fitting name for a client whose main addition is carrying your voice to the host.

## What Pheme adds

- **Microphone streaming.** Your mic is captured with SDL, encoded as Opus (48 kHz mono, 20 ms frames, with in-band FEC) and sent to the host over its own stream.
- **Encrypted mic packets.** Mic audio is encrypted with AES-GCM. This is a local protocol extension (`SS_ENC_MICROPHONE_GCM`, `0x10`), implemented in [vefilippo/moonlight-common-c](https://github.com/vefilippo/moonlight-common-c).
- **Device picker and level meter.** In *Settings → Audio* you can choose the input device and see a live level meter, so you can check the mic works before you connect.
- **Mute during a stream.** Press `Ctrl + Alt + Shift + K` or use the Quick Menu. While muted, Pheme sends silence instead of stopping, so the host's audio playback stays continuous and unmuting is instant.
- **Builds for older Macs.** A separate build runs on Intel Macs with macOS 10.13 High Sierra or later, such as a MacBook Air 2010.
- **Speed test.** *Speed Test* in a host's menu measures how much of a stream gets from the host to you (loss, jitter, round trip) at 5 to 80 Mbps and recommends a bitrate. Needs an Apollo build with the speed test ([vefilippo/Apollo](https://github.com/vefilippo/Apollo)).
- **Credential file.** Pair one device, export a passphrase-protected file, and import it on your other devices: they connect to your hosts without a PIN. See [Setting up more devices](#setting-up-more-devices).

The host must accept the microphone stream. Use [vefilippo/Apollo](https://github.com/vefilippo/Apollo), an Apollo build with mic passthrough. A standard Apollo or Sunshine host still works for video and audio, and simply ignores the mic.

From Artemis Qt and Moonlight Qt, Pheme keeps: hardware decoding (H.264, HEVC, AV1), HDR, up to 7.1 surround, clipboard sync, server commands, OTP pairing, the in-stream Quick Menu, fractional refresh rates, resolution scaling, virtual display control and gamepad support.

## Download

Get the latest version from the [Releases](https://github.com/vefilippo/pheme/releases) page.

| Platform | File | Notes |
|----------|------|-------|
| Windows 10/11 x64 | `…-windows-x64-portable.zip` | Unzip and run `Pheme.exe`; the Visual C++ runtime is included |
| Windows 10/11 x64 | `…-windows-setup.exe` | Installer |
| macOS 10.13+ (Intel) | `…-macOS-10.13-x86_64.dmg` | For older Macs; see below |

**Coming from Artemis?** The first time Pheme starts, it imports your Artemis settings and paired hosts, so you don't need to pair again. Pheme installs alongside Artemis rather than replacing it.

### macOS

The macOS builds are unsigned. The first time you open the app, right-click it and choose **Open**. If macOS says the app "is damaged", run:

```bash
xattr -cr /Applications/Pheme.app
```

macOS 10.14 and later ask for microphone permission the first time a stream starts with the mic enabled.

**macOS 10.13 build:** built with Qt 5.15 and dependencies compiled for 10.13, for Intel Macs whose last supported macOS is High Sierra. On these Macs, choose **H.264** in *Settings → Video codec*: they have no hardware decoder for HEVC. Automated checks confirm every binary targets 10.13, but it hasn't been tested on a real High Sierra Mac yet.

## Setting up more devices

Pair one device with your host as usual. Then, in *Settings → Pheme Features → Credential File*:

1. Choose **Export credential file…**, pick where to save it and set a passphrase of at least 8 characters.
2. On the other device, choose **Import credential file…**, select the file and enter the passphrase.
3. Restart Pheme. Your hosts appear as paired.

The file holds this device's identity and every paired host, with all its addresses. Keep it private: together with its passphrase it gives full access to your PCs, and all devices that import it share one identity, so the host sees them as one client. Nothing changes on the host.

Importing replaces the device's own identity, so hosts it had paired on its own need pairing again. If the device already knows a host, the import updates only that host's certificate, not its addresses.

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

**macOS (current):** Requires Xcode 14+ and `brew install qt6 ffmpeg opus sdl2 sdl2_ttf create-dmg`. Build with `qmake6 artemis.pro CONFIG+=release && make -j$(sysctl -n hw.ncpu)`, then run `scripts/generate-dmg.sh Release`.

**macOS 10.13 (legacy Intel):** On an Intel Mac with Xcode, run `scripts/macos-legacy/build-deps.sh <prefix>` to compile the dependencies for 10.13, then `scripts/macos-legacy/build-app.sh <prefix> <Qt 5.15 clang_64 dir> <version>`. The `macos-legacy.yml` workflow does the same on GitHub Actions.

**Linux:** Install the Qt 6, SDL2, FFmpeg, Opus, OpenSSL, VA-API/VDPAU and libdrm development packages, then run `qmake6 artemis.pro CONFIG+=release && make -j$(nproc)`.

The project files keep their Artemis names (`artemis.pro`, `build-artemis-arch.bat`), so changes from Artemis Qt can still be merged easily.

## Where Pheme comes from

Pheme is the latest step in a chain of open-source projects:

1. **[Moonlight Qt](https://github.com/moonlight-stream/moonlight-qt)** by the [Moonlight Team](https://github.com/moonlight-stream) provides the core: the GameStream protocol, decoding, rendering and input.
2. **[Artemis Android](https://github.com/ClassicOldSong/moonlight-android)** by [ClassicOldSong](https://github.com/ClassicOldSong), the author of the Apollo host, added Apollo-specific features: clipboard sync, server commands, OTP pairing, virtual displays and UUID app launching.
3. **[Artemis Qt](https://github.com/wjbeckett/artemis)** by [wjbeckett](https://github.com/wjbeckett) brought those features to desktop and added the Quick Menu, fractional refresh rates, resolution scaling and multi-platform CI. **Pheme was forked from Artemis Qt 0.6.7**, the `develop` branch at commit `afe2de7f` (31 August 2025).
4. **[moonlight-qt-mic](https://github.com/logabell/moonlight-qt-mic)** by [logabell](https://github.com/logabell) supplied the original microphone capture, which was ported onto Artemis Qt.
5. **Pheme** (this repo; first published as `vefilippo/artemis`) adds AES-GCM mic encryption, device selection, the level meter, mute, the macOS 10.13 build and Windows packaging fixes. It was renamed Pheme for version 0.7.0.

Thanks also to [LizardByte](https://github.com/LizardByte) for Sunshine.

Pheme is an independent fork and isn't affiliated with or supported by the projects above. Please report Pheme problems [here](https://github.com/vefilippo/pheme/issues), not to them.

## License

GPL v3. See [LICENSE](LICENSE).

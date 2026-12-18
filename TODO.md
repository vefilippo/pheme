# TODO

## Help links point to Moonlight and Artemis

The **?** button and the **Help** buttons in error dialogs still open the Moonlight and Artemis docs. Point them at Pheme's own pages (for example a wiki on [vefilippo/pheme](https://github.com/vefilippo/pheme)):

- `app/gui/main.qml:400`: the **?** button in the top bar opens `wjbeckett/artemis/wiki/Setup-Guide`
- `app/gui/NavigableMessageDialog.qml:13`: the default help link of every error dialog opens `moonlight-stream/moonlight-docs/wiki/Troubleshooting`
- `app/gui/PcView.qml:349`: help when adding a PC fails opens `moonlight-docs/wiki/Setup-Guide`
- `app/gui/main.qml:455`, `:463`: hardware decoding help opens `wjbeckett/artemis/wiki/Fixing-Hardware-Decoding-Problems`
- `app/gui/main.qml:481`: gamepad mapping help opens `wjbeckett/artemis/wiki/Gamepad-Mapping`
- `app/gui/main.qml:311`: the Discord button opens Moonlight's Discord

## Credential file

- **Back up the identity an import replaces.** Today, importing by mistake means the hosts that device had paired on its own need pairing again.
- **Add a known host's missing addresses on import.** For a host the device already knows, import updates only its certificate, so an external address in the file isn't added.
- **Enter in the passphrase dialog closes it silently** when the input isn't valid yet (passphrases don't match, or are shorter than 8 characters). Ignore Enter until the input is valid.
- **Cap the size of the file read on import.** Choosing a huge file by mistake loads it all into memory.
- **Clearer error when the settings can't be saved** on import (for example a read-only portable folder). Today it says "The credential file is incomplete."
- **Restrict the exported file's permissions** to its owner on macOS and Linux (today 0644).
- **A host discovered while an import is running** can put back the old certificate. Re-importing fixes it.
- **Don't hold the host list lock during file I/O** in export.
- **Show progress during export and import.** Key derivation freezes the window for 1–2 s on old Macs.
- **Test the import on a real Mac,** including the macOS 10.13 build.

## Builds

- **Main macOS build fails on GitHub's newest runner.** `macos-latest` is now macOS 26 with Xcode 26.6, which rejects Qt 6.8.3's `qyieldcpu.h` (implicit `__yield`). Pin the macOS job in `.github/workflows/dev-build.yml` to `macos-15`, or move to a Qt release that builds with Xcode 26. v0.7.0 shipped without this build.
- **CI artifact names still say `artemis-…`** in `dev-build.yml`. Rename them to `pheme-…`.
- **Attach the Windows ARM64 portable zip** to releases; CI already builds it.

## Outdated libraries

Versions bundled as of 0.7.1 (December 2026). The Windows ones come from the `libs` submodule ([vefilippo/moonlight-qt-prebuilts](https://github.com/vefilippo/moonlight-qt-prebuilts), branch `pheme-sdl-2.32.10`); its `build-sdl2-windows` workflow shows how to build a library there for x64 and arm64. The flags for the others are in [cgutman/moonlight-deps](https://github.com/cgutman/moonlight-deps).

- **OpenSSL 3.3.2 (Windows): out of support since April 2026, no more security fixes.** Pairing and every HTTPS call to the host go through it. Move to the 3.5 LTS line (supported until April 2030). Most urgent.
- **OpenSSL 3.0.15 (macOS 10.13 build, `scripts/macos-legacy/build-deps.sh`): out of support since September 2026.** Move to 3.5 LTS; check it still builds for 10.13.
- **FFmpeg 7.1 (n7.1-14, late 2024) on Windows and macOS.** It parses the video from the network, so at least take the latest 7.1.x point release. Moving to 8.x/9.x changes the library names (`avcodec-62` and up), which `app/app.pro` hard-codes for macOS.
- **SDL2 on macOS:** the main macOS prebuilts are the 2.31.0 dev snapshot (same problem as Windows had); the 10.13 build uses 2.30.9. Move both to 2.32.10.
- **Smaller updates:** dav1d 1.5.0 → 1.5.5, libopus 1.5.2 → 1.6.1, SDL2_ttf 2.22.0 → 2.24.0, libplacebo 7.349 → 7.387 (check the renderer still builds: its API changes between versions).
- **Qt 6.8.3:** the open-source 6.8 line gets no more fixes; current is 6.12. A newer Qt would also fix the Xcode 26 build failure under *Builds*. The macOS 10.13 build stays on Qt 5.15.2, the last Qt that runs there.

## Other

- `app/backend/computermanager.cpp`: OTP pairing writes the PIN and passphrase to the debug log. Remove those lines.

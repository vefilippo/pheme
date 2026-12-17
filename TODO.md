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

## Other

- `app/backend/computermanager.cpp`: OTP pairing writes the PIN and passphrase to the debug log. Remove those lines.

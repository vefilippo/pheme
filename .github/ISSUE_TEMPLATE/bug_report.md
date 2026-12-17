---
name: Bug report
about: Follow the troubleshooting guide before reporting a bug

---
**READ ME FIRST!**
If something basic isn't working (like gamepad input or video), it's probably specific to your setup. Check the Artemis Qt troubleshooting guide first; Pheme shares that code: https://github.com/wjbeckett/artemis/wiki/Troubleshooting

For microphone problems, include your host (Apollo build and version) and whether the level meter in Settings → Audio moves.

**Describe the bug**
A clear and concise description of what the bug is.

**Steps to reproduce**
Any special steps that are required for the bug to appear.

**Screenshots**
If applicable, add screenshots to help explain your problem. If the issue is related to video glitching or poor quality, please include screenshots.

**Affected games**
List the games you've tried that exhibit the issue. To see if the issue is game-specific, try streaming Steam Big Picture with Pheme and see if the issue persists there.

**Other clients**
- Does the issue occur with Artemis or Moonlight, or with Pheme on other platforms?

**Pheme settings (please complete the following information)**
- Have any settings been adjusted from defaults?
- If so, which settings have been changed?
- Does the problem still occur after reverting settings back to default?

**Gamepad-related issues (please complete if problem is gamepad-related)**
- Do you have any gamepads connected to your host PC directly?
- Does the problem still remain if you stream the desktop and use https://html5gamepad.com to test your gamepad?
  - Instructions for streaming the desktop can be found here: https://github.com/wjbeckett/artemis/wiki/Setup-Guide

**Client PC details (please complete the following information)**
 - OS: [e.g. Windows 10 1809]
 - Pheme Version: [e.g. v0.7.0]
 - GPU: [e.g. Intel HD Graphics 520]
 - Linux package type (if applicable): [e.g. Flatpak]

**Server PC details (please complete the following information)**
 - OS: [e.g. Windows 10 1809]
 - Sunshine or GeForce Experience version: [e.g. Sunshine v0.21.0]
 - GPU: [e.g. AMD Radeon RX 7900 XT]
 - GPU driver: [e.g. 24.1.1]

**Pheme Logs (please attach)**
- On Windows, `Pheme-###.log` files can be found in `%TEMP%`. Simply type that into the File Explorer path field to navigate there.
- On macOS, `Pheme-###.log` files can be found in `/tmp`. In Finder, press Cmd+Shift+G, then type `/tmp` to navigate there.
- On Linux with the Flatpak, logs print to the terminal when running with the command: `flatpak run com.moonlight_stream.Moonlight`
- On Linux with the Snap, logs print to the terminal when running with the command: `moonlight`

**Additional context**
Anything else you think may be relevant to the issue

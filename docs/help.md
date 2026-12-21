# Pheme help

Pheme streams games and desktops from a PC running [Apollo](https://github.com/ClassicOldSong/Apollo) or Sunshine, and sends your microphone to the host.

- [Setting up a host](#setting-up-a-host)
- [Troubleshooting](#troubleshooting)
- [Speed test](#speed-test)
- [Hardware decoding](#hardware-decoding)
- [Gamepad mapping](#gamepad-mapping)

## Setting up a host

1. **Install Apollo or Sunshine on the PC you want to stream from.** Apollo is needed for the microphone, clipboard sync and the host commands in the Quick Menu.
2. **Find the host in Pheme.** Pheme finds hosts on the same network by itself. If yours doesn't appear, click **Add PC manually** (the + button at the top) and enter its IP address or host name.
3. **Pair.** Click the host: Pheme shows a PIN. Enter it in the host's web interface (Apollo: *PIN* page). For other devices you can skip the PIN with a credential file: see *Setting up more devices* in the [README](../README.md#setting-up-more-devices).
4. **Start an app** from the list and stream.

### Firewall and ports

If Pheme can't reach the host, the host's firewall or the router is probably blocking it. With the default ports, the host must accept:

| Protocol | Ports | Used for |
|----------|-------|----------|
| TCP | 47984, 47989, 48010 | Pairing, app list, starting a stream |
| UDP | 47998, 47999, 48000 | Video, control, audio |
| UDP | 48001 | Microphone (Apollo) |
| TCP and UDP | 48011 | Speed test (Apollo with Pheme's speed test) |

If the host uses a different base port, all of these move by the same amount. To stream from outside your home network, forward these ports on the host's router, or use a VPN such as Tailscale so the host is reachable directly.

## Troubleshooting

- **"Connection terminated" or the host disappears mid-stream.** Check that the host app (Apollo or Sunshine) is still running on the host; restarting its service drops every stream.
- **Stream stutters, or the picture freezes and goes blocky.** That is lost network packets. Lower **Video bitrate** in *Settings → Basic Settings*, use a wired connection, or move closer to the Wi-Fi access point. On a virtual machine, check its virtual network adapter.
- **"No video received from host."** UDP 47998 is blocked: see [Firewall and ports](#firewall-and-ports).
- **The host doesn't hear the microphone.** Check that *Enable microphone streaming* is on in *Settings → Audio Settings*, that the host is Apollo, and that UDP 48001 is open. `Ctrl + Alt + Shift + K` mutes and unmutes the microphone; while muted, a notice is shown during the stream.
- **Pheme crashed.** Pheme writes a log (`Pheme-*.log`) and, after a crash, a dump (`Moonlight-*.dmp`). The portable version keeps them next to `Pheme.exe`. Attach both when you report the problem.

## Speed test

If a stream stutters or drops frames, check how much of it gets from the host to you: right-click the host (or open its menu) and choose **Speed Test**, then **Start**.

The host sends test traffic the way it sends video (UDP, from the host to you) at 5, 10, 20, 40 and 80 Mbps, about 4 seconds each, and stops at the first speed that loses more than 5%. For each speed you see what arrived, how much was lost and the jitter, then the round-trip time and a **recommended bitrate**. **Use N Mbps** sets it as your video bitrate.

- Losses at every speed usually mean a weak connection on your side (Wi-Fi far from the router, a phone hotspot), or a long route to the host. A round trip above ~150 ms is distance, and no setting changes it.
- Don't run it while streaming: both compete for the same connection.

It needs a host running [vefilippo/Apollo](https://github.com/vefilippo/Apollo/releases) v0.4.6-mic.7 or later, and a paired device with the **View** permission in Apollo's web page. Apollo answers on its base port + 22 (48011 by default), TCP and UDP; with UPnP on it opens that port on the router by itself, otherwise forward it with the other ports. Speed test can be turned off in Apollo's *Configuration → Network*.

## Hardware decoding

Pheme decodes video on the GPU. If it says it found no working hardware decoder, streaming falls back to the CPU and may stutter or lag.

1. **Update the GPU driver** from Intel, AMD or NVIDIA (not only through Windows Update). This fixes most cases.
2. **Try another codec.** In *Settings → Advanced Settings*, set **Video codec** to H.264, which every GPU decodes. HEVC and AV1 need newer GPUs.
3. **Leave Video decoder on Automatic** in *Settings → Advanced Settings*. *Force hardware decoding* only stops the stream from starting when the GPU can't decode the codec.
4. **On a virtual machine or remote desktop,** the GPU often isn't available to Pheme. Use a GPU passed through to the VM, or *Force software decoding* with a low resolution.
5. **On Linux under XWayland,** hardware decoding doesn't work: start Pheme with `QT_QPA_PLATFORM=wayland`, or use an X11 session.

## Gamepad mapping

Pheme recognises most gamepads by itself: it ships a list of known controllers and downloads updates to it at start. If it says a gamepad has no mapping, add one yourself:

1. Create a mapping for your gamepad with a tool such as *SDL2 Gamepad Tool*. A mapping is one line that starts with the gamepad's GUID, for example `03000000...,My Gamepad,a:b0,b:b1,...`.
2. Set the environment variable `SDL_GAMECONTROLLERCONFIG` to that line (several mappings go on separate lines), then start Pheme.

Pheme saves the mapping, so you only need the variable once. If your gamepad is missing from the known list, consider adding it to [SDL_GameControllerDB](https://github.com/gabomdq/SDL_GameControllerDB) so it works for everyone.

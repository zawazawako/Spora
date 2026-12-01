# Standalone MIDI Mapping (0.1.0, multi-port update)

1. Open **Options > Audio/MIDI Settings...** and check the required **Active MIDI Inputs**. Enable both ports if keys and encoders use separate ports.
2. Open **Options > MIDI Mapping...** and select a port to edit. This selection does not activate, disable or reopen any input.
3. Choose **Learn**, then move the intended control. The registration event does not change the sound. Duplicate sources on the same port require confirmation.
4. Set a continuous/choice control to **Absolute** or **Relative**, matching the controller. No automatic format detection is attempted.

All enabled saved profiles operate simultaneously even when another/no port is
selected or the window is closed. Refresh only updates availability. Re-enable
inputs through Audio/MIDI Settings; there is no Mapping Retry button.

- Absolute uses Pickup: reach/cross the current software value before applying.
  Mouse, preset and other-controller changes rearm Pickup.
- Relative uses two's complement only: 1–63 positive, 65–127 negative, 0/64 idle.
  One step = 1/127 of normalised range. Steps from different devices accumulate
  before publishing; sub-step motion survives parameter quantisation.
- Freeze/Mono use Toggle or Hold, from CC or Note. Note On velocity zero releases.
  CC column shows Note numbers with an N prefix. Panic uses Press.
- A disappearing port releases its owned Hold actions, not other ports or
  intentional Toggle state. Channel reset messages release relevant holds;
  no implicit global Panic is introduced.
- Cloud/Character expand to the same underlying relative macro operations as
  Easy GUI. Basic parameter changes reanchor the associated macro.
- Settings are device-specific in **Spora-midi-mapping.xml** beside the existing
  per-user Spora.settings, not beside the exe or inside a sound preset. Old
  Direct assignments migrate to Absolute/Pickup; old settings remain intact.
- Mapping reception performs no added allocation/locking. AudioDeviceManager's
  existing dispatch lock serialises inputs; the mapping layer adds no lock.
  A message-thread timer nominally every 5ms applies parameter notifications.
  OS/GUI load can increase control delay; no audio buffering/latency is added.
- Up to 16 profiles and a 64KiB file. Unsupported/corrupt settings or save errors
  are reported without disabling working audio.
- VST3 remains host-controlled. No internal MIDI mapping or physical input
  acquisition is added to it.

## Manual checks

Test simultaneous keyboard/encoder ports, selection changes with both enabled,
Absolute Pickup, Relative direction/acceleration/endpoints, Freeze Hold/Toggle,
Panic, preset reload and restart. Disconnect/reconnect one port while the other
continues. Test actual ASIO/MIDI sharing with VoxChord/DAW in both launch orders
at a safe monitor volume. Automated fake-device tests do not establish hardware
sharing, audible response, or third-party driver reliability.

Relative formats other than two's complement, 14-bit CC, NRPN, SysEx, LED feedback,
banks and general-purpose routing are not included.

# Hardware compatibility and recovery assessment

iPad Air 1 Wi-Fi: iPad4,1, board J71, model A1474, Apple A7 (S5L8960X), 1 GB RAM, iOS 12.5.8.
Written 2026-12-24 from Orchard's records. **We have tested nothing on our own iPad yet.** Labels
(Reported, Tested on PC, Tested on iPad) are explained in [project_log.md](../project_log.md).

## Summary

- The hardware support EliOS needs already exists in Orchard Linux and is reported working on this
  exact board. We need to write no driver.
- **The biggest risk is starting Linux at all.** The start needs a computer every time, and two
  owners of this model on iOS 12.5.8 could not do it (below). Find this out first, with a test that
  runs from memory and leaves the iPad's storage alone.
- iOS can stay installed beside EliOS, and a full restore of iOS 12.5.8 was still possible when
  checked on 2026-12-23. That depends on Apple and can end without notice.
- The GPU is not usable for a desktop in practice. EliOS is designed not to need it.

## Component status

Source: Orchard `devices/j71/device.toml` and `docs/devices/j71.md`, read 2026-12-23. Nearly all of it
comes from one tester (ricktav), 2026-11-24 to 2026-12-06. Every row is **Reported**.

| Component | State | Notes for EliOS |
|---|---|---|
| Display, 1536 x 2048 | works | Simple framebuffer. A real display driver now exists but was not yet tried on J71. The panel is upright; landscape is rotated in software |
| Backlight, screen off | works | `apple_pmic_bl`, 0 to 2047 |
| Touchscreen | works | Short hiccups when memory runs low |
| Buttons, mute switch | works | |
| Accelerometer, gyroscope, light sensor | works | EliOS uses the accelerometer for rotation |
| Internal storage, read and write | works | |
| Wi-Fi (BCM43241) | works | The radio is started by a systemd unit only. EliOS uses OpenRC and brings its own (`elios-wifi`) |
| Bluetooth keyboards and audio | works | EliOS does pairing, input and headphones (music, no microphone). Tested on PC with virtual controllers only |
| Speakers | works | **Must stay at or below -6 dB** (`Speaker Playback Volume` 192). EliOS enforces it and starts at -18 dB |
| Microphones, cameras | works | No EliOS app uses them yet |
| Battery, charging | works | No fast charging above 40 °C. A computer's port may not keep up with a bright screen |
| Sleep and wake | works | About 190 mA asleep; the picture is back in about 0.2 s |
| USB network and serial to a computer | works | SSH at 172.16.42.1. Our way in if the screen fails |
| GPU desktop | not usable | Correct pictures only with an experimental switch, 21.6 fps, about 190 MB more memory |
| USB accessories (host mode) | does not work | |
| Touch ID, vibration, cellular | not in this model | |

Hoolock Linux still lists internal storage as work in progress for the A7, so it is behind Orchard for
this device. It stays our reference and fallback.

## Starting Linux: the main risk

The A7's boot ROM has a permanent flaw (checkm8). It lets a computer start unsigned software over USB.
Nothing is changed in the iPad's firmware, which has two consequences:

- **Every cold start of EliOS needs a computer and a cable.** Switched off or with an empty battery, the
  iPad starts iOS (or nothing, if iOS was removed) until it is connected again. Sleep is not affected, and
  "Restart" goes from Linux to Linux without either (project_log.md, D136).
- A failed attempt is normally harmless: hold Power and Home for 10 seconds and iOS starts.

Records for this model:

| Host | Result |
|---|---|
| ricktav's setup | works, many times |
| CachyOS PC, iOS 12.5.8 | **failed**: checkra1n 0.12.4 failed at the exploit; 0.1337.3 got further, then the iPad went to recovery mode (orchard#660) |
| Mac, iOS 12.5.8 | **failed**: the iPad did not enter DFU mode |

What Orchard's cable records say for all models:

- Use a **USB-A to Lightning cable in a USB-A port**. It worked on every Intel PC and the Raspberry Pi 4.
- Apple's USB-C to Lightning cable failed in every report.
- Unplugging and replugging the iPad's end once, right after "Checkmate!", often helps.
- **This PC has an AMD Ryzen 5 5600G. Nobody has reported a result from an AMD computer**, good or bad.
  Have a USB 2.0 hub ready, and if possible an Intel PC or a Raspberry Pi 4 to try instead.

## Recovery

| Situation | Way back | Data in iOS |
|---|---|---|
| Linux ran from memory only | Hold Power and Home; iOS starts | untouched |
| EliOS installed beside iOS | Start the iPad without the computer; iOS starts | kept, but shrinking its partition is a risk: back up first |
| EliOS does not start its screen | It shows a text console after a few tries; or `ssh tablet@172.16.42.1` over the cable | untouched |
| iOS damaged or removed | Restore iOS 12.5.8 with a Mac (Finder) or Windows (Apple Devices) | **lost** |

- The restore needs Apple to still sign 12.5.8 for iPad4,1. It did on 2026-12-23. **Check again on the day,
  before any installation.** Build 16H88, 2,963,007,018 bytes, SHA-256
  `8d0c6a232e720246d8b699bfe2240833560221e8a4bf10fcb707b73be412b5f3`. Keep a copy, but a copy
  alone does not help once Apple stops signing.
- **This PC runs Linux and cannot use Apple's restore programs.** Arrange access to a Mac or a Windows PC
  before installing. (`idevicerestore` on Linux may work. We have not tested it.)
- An Apple Account lock survives a restore. Know the account's password, or sign out first.

## Recommendation

1. Keep iOS. Do not erase it for EliOS while the project is experimental.
2. Follow [device-day.md](device-day.md): backup, then a start from memory, then a decision about installing.
3. Nothing in this repository writes to an iPad. Installing is a separate step with its own approval.

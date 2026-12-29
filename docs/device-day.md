# When the iPad is here

In order. Stop at the first step that fails and note exactly what happened in `project_log.md`.
Steps marked **asks first** change the iPad and need the owner's explicit go-ahead.


**First of all: the PC.** Its memory was faulty until 2026-12-25 and is repaired (project_log.md, D77). After any change to it, `tools/ramtest` must
show 0 errors before anything built here goes onto the iPad.

**The signing key** is in `~/.config/elios-signing` on the PC that builds. Use the same key on every PC, and keep a copy in a safe place: an installed EliOS
takes updates signed with it only.

## 1. Prepare (nothing changes on the iPad)

- [ ] Settings > General > About says model A1474 and version 12.5.8.
- [ ] Back up the iPad to a computer or iCloud, and check that the backup is listed.
- [ ] The Apple Account password is known. Battery above 60 %.
- [ ] Apple still signs iOS 12.5.8 for iPad4,1 (ipsw.me shows it).
- [ ] A Mac or Windows PC is available for a restore.
- [ ] A USB-A to Lightning cable, a USB 2.0 hub, and if possible a second, Intel computer.
- [ ] `tools/release`, then `tools/test`, `tools/test vm`, `tools/test release` and `tools/test installer` pass.

## 2. Start Linux from memory only

Orchard's own hardware check runs from RAM and sets every internal disk read-only:

    orchard run hardware-check && orchard shell

- [ ] It starts. Record computer, port, cable, hub, and number of tries.
- [ ] Hold Power and Home: iOS starts as before.

If it does not start: another port, the hub, a replug right after "Checkmate!", the other computer.
Without a working start there is no point in going on.

## 3. Install beside iOS (**asks first**)

The commands for somebody without this folder are in [install.md](install.md).

This shrinks iOS's partition. The release is `out/release`, made by `tools/release`:

    orchard install out/release/index.toml

Rehearsed on a virtual disk only (`tools/test release`): writing the image, Orchard's finishing program, its real
kernel package, the boot entry. **Never rehearsed:** the `orchard` program itself with this release, shrinking iOS,
the transfer over USB, Apple's firmware files, the start on the iPad. Plan 8 GB for EliOS. Do not choose "Use the
whole iPad instead".

- [ ] iOS still starts afterwards without the computer.
- [ ] EliOS starts. If not: console on the screen, or `ssh tablet@172.16.42.1`, then `/run/elios.log`.

## 4. Check EliOS on the real hardware

Corrections don't need a new installation: `tools/update` brings them over the cable in a minute and keeps files and settings. If the new version's screen doesn't
hold, the old one comes back by itself (log: `/run/elios.log`); `tools/update back` does it by hand. After a change to a service, restart the iPad.

What only the iPad can answer, most important first:

**First save a report**: Settings, About, Developer, or `tools/report` on the computer. Again after anything that goes wrong.

- [ ] **Numbers.** `tools/bench` right after a restart, unlocked; put the table into [benchmarks.md](benchmarks.md).
- [ ] **Backup** before any new installation: Settings, Storage, Back up; then Files, over Wi-Fi, to a computer.
- [ ] **Files over Wi-Fi** with a phone: scan the code, take a file, send a photo.
- [ ] **Clock.** Without Wi-Fi: is the time right after switching off for an hour? `dmesg | grep -i rtc`
- [ ] **Speed.** Settings, About, Developer, Measure, upright and in landscape. Then with Files open and scrolling, upright and in landscape, send `stats` to the control socket
      ([compositor-protocol.md](compositor-protocol.md)). Landscape is the slow case.
- [ ] The picture has the right orientation, and rotation follows the iPad in all four directions. If two
      directions are swapped, correct `Device::transformFor` in `shell/src/device.cpp`.
- [ ] Right after a start, tap an app at once. Does the first tap count? How long is the screen empty before the home screen appears? On the lock screen: do the fish swim smoothly, and how much of the processor do they take (System monitor over SSH: `top`)?
- [ ] Settings, About, Developer, Touch: wipe over the whole screen. Does every field light up, also at the edges? How many fingers at once?
- [ ] Touch: taps, scrolling, all five edge gestures, ten minutes without a stall.
- [ ] Hold an app on the home screen and carry it: does it keep up with the finger? To the next page and into the dock.
- [ ] `tools/update` once, while something plays and Wi-Fi is on. How long is the screen away?
- [ ] Power button, volume buttons, Home button; the screen lights again after each.
- [ ] Wi-Fi radio: `/run/elios-wifi.log`; join a network; join again by itself after a restart.
- [ ] Sound: `/run/elios-sound.log`; then play something **quietly**. `amixer` must never show
      `Speaker Playback Volume` above 192.
- [ ] On-screen keyboard: write three sentences with two thumbs. Does any letter get lost or arrive late?
- [ ] **Bluetooth keyboard.** Settings > Bluetooth > Pair: a code appears; type it on the keyboard, then Enter. Then: Cmd alone goes home, typing
      a name there opens an app, Cmd+Tab changes apps, Cmd+C and Cmd+V copy. Its light and volume keys. Switch it off: the on-screen keyboard is back.
      Switch it on and press a key: it reconnects without Settings, also after a restart of the iPad and after sleep.
- [ ] A keyboard and Bluetooth headphones and Wi-Fi at the same time: does typing lag, does the music stutter?
- [ ] Bluetooth headphones: pair, play a video with mpv, volume from the slider and from their own buttons, switch
      them off (the speakers must play again, at their own volume), and Wi-Fi at the same time: does the music stutter?
- [ ] Battery values against iOS's. Brightness slider from end to end; the lowest step must stay readable.
- [x] `tools/sleep-test`: parts of a sleep that end by themselves.
- [x] Sleep from the power menu, a minute, wake with Home; again, wake with Power. Is the screen lit at once, touch and Wi-Fi back?
- [ ] Asleep for a night: how much battery does it take?
- [x] Restart from the power menu: EliOS comes back by itself.
- [ ] `free -m` on the home screen and with three apps; zram in `/proc/swaps`.
- [ ] Start iOS from the power menu; then Turn off. With the disk on a computer, `orchard` ends there by itself.
- [ ] Settings > Date and time: choose the zone; the status bar follows at once.
- [ ] Clock: an alarm two minutes ahead, screen off, volume low. It lights the screen and is loud enough. Stop, and the old volume is back.
- [ ] The same with a PIN set, and once with headphones connected: the speakers ring.
- [ ] Sketch: does the line keep up with a fast finger? Undo after a long drawing.
- [ ] Music: an album through the speakers with the screen off, for ten minutes. No gaps; how much battery does it take?
- [ ] Music with Bluetooth headphones: it goes over to them, their buttons work, and it pauses when they are taken off.
- [ ] Bluetooth headphones: **lay them on the table for the first connection** and start music. Quiet (40%)? Again after switching them off and on.
- [ ] The glow warming up at the start: smooth, or does it only cost time?
- [ ] **Screenshot** with volume and power: does the screen stay on, and how long until the message?
- [ ] **Videos**: films of 480, 720 and 1080 lines from Downloads. Which play without a jerk? Is the sound with the picture, also in Bluetooth headphones? How warm?
- [ ] **YouTube**: a video for five minutes. How many pictures per second (Settings, About, Developer)? Does the sound stay with the picture? How warm, how much battery? Then with the screen off for ten minutes: does the sound go on?
      Full screen, pause, captions. A login at Google: some logins are refused in browsers that Google doesn't know.
- [ ] **Canvas**: find the school, log in, open a course, a file, a quiz, an embedded video; hand in a file. How long until the first page? `free -m` meanwhile.
- [ ] Reader: a whole novel as EPUB. How long until it opens (PC: 0.4 s for Moby Dick), and after A+? `free -m` meanwhile (about 90 MB for the helper on the PC).
- [ ] Reader: a real PDF with pictures. How long does a page take? The virtual iPad says little about the A7.

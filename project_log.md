# EliOS Project Log

Decisions and milestones, oldest first. Each decision has a number so other documents can
refer to it. A changed decision gets a new entry that names the one it replaces.

Evidence labels used in this project:

- **Reported**: documented by Orchard or Hoolock as tested on a real J71 (iPad4,1). Not seen by us.
- **Tested on PC**: we ran it, on the development PC or in an emulator.
- **Tested on iPad**: we ran it on our own iPad. Nothing has this label yet.

---

## 2026-12-23: Phase 1 begins (iPad not available)

The iPad is not at hand, so work is limited to research and to software that can be built and
tested on the PC. Nothing in this phase touches the device.

### D1. The operating system is named EliOS
Decided by the project owner.

### D2. Build on Orchard Linux; write no kernel, driver or boot code
Orchard lists the exact target (iPad Air Wi-Fi, J71, iPad4,1) as supported and installable, with
display, touch, Wi-Fi, Bluetooth, sound, microphones, cameras, battery, charging, sensors, sleep
and internal storage all reported working on a real J71 between 2026-11-24 and 2026-12-06.
Hoolock's own A7 table still has internal storage as work in progress; Orchard's kernel is based
on Hoolock's work and is ahead of it for this device. Hoolock stays the fallback and reference.
Details: `docs/hardware-assessment.md`.

### D3. EliOS is an Orchard distribution on Alpine Linux, not a fork
Orchard already publishes a minimal Alpine image and a stable "distribution contract": a
distribution ships only its root filesystem, and Orchard's installer adds the kernel, firmware,
boot loader and partitions. EliOS follows that contract. It gets kernel updates as the ordinary
package `linux-orchard-apple-4k`, and we maintain none of it.
Alpine wins over Arch and Debian for the reasons in `docs/architecture.md`.

### D4. Design for software rendering
The GPU renders correctly on J71 only behind an experimental switch (21.6 fps in a soak test), and
the GPU desktop is reported to cost about 190 MB more memory than the software one. On a 1 GB
device that is a bad trade today. EliOS draws on the CPU and must be pleasant that way: opaque
surfaces, small redraw areas, no blur, few full-screen animations. Revisit in Phase 6.

### D5. The development PC runs Ubuntu 26.04, not Nobara
Found by inspecting the machine; the specification lists Ubuntu as the planned alternative. The
build does not depend on it: everything runs in an Alpine build root (D6).

### D6. Rootless build environment inside the project
`tools/setup` creates an x86-64 Alpine build root and an arm64 sysroot under `.work/` using
bubblewrap. Reasons: no administrator password needed, nothing installed on the PC, and the same
Alpine release as the target, so the Qt build tools and the target libraries match exactly.
Alternatives: Podman (not installed, needs root to install), Ubuntu's cross compilers (link
against glibc, the target uses musl).

### D7. Our own compositor on wlroots, not an existing one
`elios-compositor` shows one app at a time, owns the screen edges for gestures, makes pictures of apps
for the overview, and ranks apps for the out-of-memory killer. labwc, Phosh and Plasma Mobile are built
around movable windows or a phone and would need as much work to bend.

### D8. Shell and apps in Qt Quick with its software renderer, as one program
It needs no GPU (D4) and redraws only what changed. One program with several names shares its code in
memory. GTK 4 and web engines were ruled out by judgement and package size, not by measurement.

### D9. The shell is separate from the compositor and may crash
They talk through a socket (`docs/compositor-protocol.md`). Apps stay open when the shell is restarted.

### D10. ALSA directly; no PipeWire for now
Saves memory and about 270 MB of packages. Cost: no Bluetooth audio, one app playing at a time. Because no
sound server runs the card's profile, the service `elios-sound` does it once at the start.

### D11. Speakers never above -6 dB; they start at -18 dB
-6 dB is the limit in Orchard's profile for these speakers. The shell enforces it. Checked by unit test only.

### D12. wvkbd as on-screen keyboard
Small and works with every app. A keyboard of our own would look better and can come later.

### D13. Security limits accepted for now
No secure lock screen: a lock that can be bypassed would be worse than an honest absence. No app permissions. The
session's only root right is power off, restart and sleep; `doas` is the only setuid program; SSH takes keys only.

### D14. Sleep after a delay is off by default
Sleep is reported working, but not seen by us. The power menu offers it. Switch on after testing on the iPad.

## 2026-12-24: The whole system runs on a virtual iPad

### D15. The image is built without root rights or Podman
Ubuntu's security policy blocks file owners and emulation in user namespaces. Instead of working around it,
`tools/image.py` takes owners and rights from apk's own database and does the few install-script steps openly.
Orchard's last step (`orchard.image.root_image`) still needs Podman or root: not done.

### D16. A virtual iPad for system tests
`tools/vm`: the real root archive on an emulated arm64 machine, 1 GB, 1536 x 2048, multitouch. Only the kernel,
its modules, an SSH key and a root command for tests differ. It says nothing about the iPad's drivers or speed.

### D17. EliOS starts the Wi-Fi radio itself
Orchard starts the A7's radio with a systemd unit only; its Alpine image has nothing for it. The service
`elios-wifi` does the same under OpenRC. iwd and BlueZ also ended for good if the kernel's support was not
loaded yet; both are now loaded early and supervised. The radio itself is untested.

### D18. The keyboard follows the cursor, not only the protocol
Qt never tells the compositor that a text field lost the focus, so the keyboard stayed open. The compositor now also
reads Qt's sign for it, a cursor without a size.

### D19. Landscape drawing is not optimized yet
Measured on the PC: turning the picture makes the compositor about 3.3 times as expensive (3.9 against 1.2 ms
per frame). Whether that hurts on the A7 is the first thing to measure on the iPad.

### D20. iOS stays installed; the first start on the iPad runs from memory only
Two owners of this model on iOS 12.5.8 could not start Linux, and nobody has reported a result from an AMD PC like
ours. A start from memory answers that without touching the storage. See `docs/device-day.md`.

### Tested on PC so far
- 131 unit checks, 12 compositor tests, 12 shell tests (`tools/test`): all pass.
- 7 system tests on the virtual iPad (`tools/test vm`): all services start; rights; memory; joining a WPA2 network by
  touch and on-screen keyboard with the real iwd and a simulated radio; recovery from a killed shell and compositor;
  console fallback; switching off by touch, file system clean afterwards. All pass.
- Not testable here: real drivers, speed, sound, Bluetooth with real devices, battery, sleep, installation.

## 2026-12-23, late evening: The release for Orchard's installer

(The heading above dated 2026-12-24 was written earlier the same day; the PC's date is 2026-12-23.)

### D21. The release is made with Orchard's own producer, at a fixed version
`tools/release` fetches Orchard at commit dfdea7ab96bf, runs its `orchard.image.root_image` with Podman without root
rights, and writes `release.toml` and `index.toml`. Orchard's own validator accepts both. Download 145 MB; needs at
least 2.0 GB; 8 GB recommended.

### D22. Python is part of the image
Orchard's installer finishes its work inside the new root with Python. Without it the installation would have failed
after the image was already written.

### D23. util-linux tools instead of BusyBox's for fsck, mount and blkid
Found by the rehearsal: the installer writes PARTUUIDs into `/etc/fstab`, and with BusyBox's fsck the installed
system did not get to its screen.

### D24. A disk check that fails does not stop the start
OpenRC's own fsck service blocks everything after it, on a tablet without a keyboard. Ours repairs what it can,
reports the rest and goes on. The boot partition is only needed for kernel updates. Tested with it destroyed. The
root is already mounted writable by then and is not checked; its journal is replayed on mounting.

### D25. Boot logo
Three bars in EliOS's accent colour, drawn by `tools/image.py`. No artwork from Orchard or Apple.

### Tested on PC
- `tools/test release`: the image written to a virtual disk, Orchard's unchanged finishing program run in it with
  its real kernel package (0.4.5), 10 checks of the result; then the system tests on the installed system, including
  the password set by the installer; then a start with the boot partition destroyed. All pass.
- The start there uses the virtual machine's kernel, not Orchard's: that one has no drivers for a virtual machine.
  By its file list, Orchard's kernel has the features checked for (zram, uinput, crypto for iwd, USB network).
- `tools/test` and `tools/test vm` pass on the same image.
- `tools/setup` from nothing: it stopped with an error at first, although all packages were there (install scripts
  cannot run in the sandbox). It now checks the result; the repeated run reused the first run's downloads.
- Not tested: the `orchard` program with this release, and anything on an iPad.

## 2026-12-24, night: Lock screen, faster turning, sandboxed apps

(The user asked for everything that is possible without the iPad, without questions in between.)

### D26. The compositor owns the lock, a root helper owns the PIN
A lock screen that is only a window ends with its program. Here the compositor keeps every app hidden and without
input while locked, also when the shell crashes. `/usr/libexec/elios/pin` compares the PIN (4 to 12 digits) with a
salted SHA-512 hash that only root can read. A try is counted before it is checked; after 5, 6, 7 and 8 wrong ones
the wait is 30, 60, 300 and 900 seconds, and restarting does not shorten it.
Limits: the storage is **not encrypted**, so this stops people, not a computer reading the flash. A forgotten PIN is
removed over USB with the password: `ssh tablet@172.16.42.1`, then `doas rm /etc/elios/pin`.

### D27. Our own quarter turn in front of pixman
`compositor/turn.c` replaces pixman's drawing for turned, unscaled pictures with vector code, and hands everything else
on to pixman. 7500 random pictures came out identical to pixman's, 1500 of them with the ARM build under emulation.
On the PC: a full opaque screen 4.0 before, 2.5 to 2.8 ms after; partly transparent 12 to 13 before, 4.5 to 6.6 after;
scrolling in landscape 3.6 before, 2.8 to 3.1 after. The effect on the A7 is unknown. A second core added only 20 to
25 % and is not used.

### D28. Every app that is not part of EliOS runs in a sandbox
bubblewrap, started by the shell: own process, network (optional), user and mount namespaces, a read-only system, a
private home folder. The app talks to a second Wayland socket (`compositor/guests.c`) that offers windows, touch and
text, but no screenshots, no virtual keyboard, no clipboard watching and no panels. Neither D-Bus nor the control
socket is inside. Settings > Apps has two switches per app: network (on) and the user's folders (off). If the
sandbox cannot be built, the app does not start.
Orchard's kernel has the namespaces (checked in the kernel file); not tried on it. Not limited: memory, CPU, and the
sound devices, so an app could also record sound.

### D29. Files hands an app one file, read-only
Tapping a PDF starts the reader with that file and nothing else. "Open with" remembers the choice per kind of file.
The former fallback to `xdg-open` is gone: it would have started apps outside the sandbox.

### D30. "Get Apps": a short list, not all of Alpine
`/usr/share/elios/catalogue` lists six apps that were installed and opened on the virtual iPad: NetSurf, Zathura,
Xournal++, mpv, Mines, Chess. The root helper takes a key from that list, never a package name, so no program of the
user can make root install something else. It strips setuid bits afterwards; `doas` stays the only such program.
Other packages: `doas apk add NAME` in the terminal; they run in the sandbox too when started from the home screen.
Known: no full web browser. Those need more memory and a faster drawing path than we can promise before the first test.

### D31. Apps can keep the screen on
Found while installing: the screen went dark after two minutes. The compositor now honours the usual request of video
players while they are on screen, and has the command `awake` for EliOS's own apps.

### Tested on PC
- Orchard's own Rust installer code reads our release and plans it beside iOS without removing anything
  (`tools/test installer`; the release from before this night).
- One crash of clang while building for arm64; the same build succeeded when repeated. Not explained.

### D32. Bluetooth headphones, with PipeWire only for them
The speakers keep their direct way to ALSA, because their safe volume is set in the hardware mixer. PipeWire runs
only while Bluetooth is on and headphones are paired. The switch is the user's own `~/.config/alsa/asoundrc`, not a
system-wide file: root's programs would read that too, and ALSA settings can load code. A file the user wrote there
is left alone. Volume starts at 40 % and goes through `wpctl`; PipeWire's bridge for ALSA mixers did not work.
Limits: no headset microphone; what is already playing changes output only when it starts again.

### D33. The sound server has its own sandbox
Sandboxed apps must reach PipeWire's socket, and PipeWire loads plug-ins on request. Outside a sandbox, that would
have been a possible way out for a malicious app. It now sees a read-only system, BlueZ's bus and its own socket
folder; no files of the user or of apps, no network. Not limited: apps can hear each other's sound through it.

### Fixed on the way
- The speakers' volume was saved but not restored after a restart.
- Settings > Bluetooth did not search if it was opened before the adapter was ready.
- The image build now repeats a failed download once.

### Tested on PC
- Virtual iPad with two virtual Bluetooth controllers (`tools/btvirt`, BlueZ's own emulator) and pretend headphones
  (`tests/headset.py`): found, paired and connected by touch; a 440 Hz tone arrived at 440 Hz, also from a sandboxed
  app; the slider reached the headphones; afterwards the speakers were the default again and no sound server ran.
- Not explained: `tools/image` once ended without a message and left the old image in place. 14 repetitions were
  fine and had identical contents. Failures in `tools/` now always print a line and a status.

### D34. Sandboxed apps can play, but not record, and cannot lift the speakers' limit
Replaces the limit named under D28. The sandbox contains only the playback devices. ALSA also needs the control
device, through which an app could have set the speakers louder than is safe for them; a seccomp filter
(`Applications::soundFilter`) refuses every call that changes a control. 32-bit programs are stopped in the sandbox.
This covers apps in the sandbox. The terminal is not in it: `amixer` there can still go above the limit.
Tested on PC (virtual iPad): the same four commands work outside; inside, playing and reading work, changing the
control and recording fail.

### A mistake of this night, corrected
The message for failed tools, added after the silent `tools/image`, used a variable that `tools/test` has too. A
passed `tools/test release` therefore ended as failed before it had tested the installed system. Repeated after the fix.

### Tested on PC: the release with headphones and sound limits
`tools/test`, `tools/test installer` and `tools/test release` all pass: Orchard's code plans it, it installs on a virtual
disk, and all 12 checks pass on the installed system (home screen 193 MB of 965 MB), also a start with the boot
partition destroyed. Nothing of this has run on an iPad.

### Fixed: a crash of the sound server while headphones are in use
Apps then stayed on the speakers until the headphones were connected again by hand: BlueZ ends the whole connection
when it was only used for music. The shell now connects them again when the new server is ready. Tested on PC with real
PipeWire and BlueZ on the virtual iPad, by killing PipeWire while connected.
Known: a volume change while nothing plays reaches the headphones only when the next sound starts.

### Tested on PC: endurance, and the final release of this night
- `tests/soak.py 30`: 30 minutes of opening and closing apps, panels, notifications and turning. Last lines:
      round  340   shell  20928 kB  22 files  8 threads   compositor   5372 kB  29 files  1 threads
      per 100 rounds: shell +43 kB +0.0 files, compositor +0 kB -0.4 files
  On the PC build with pretend hardware; no sleep, no real Wi-Fi, and not on the A7.
- `tools/test release` passes on the release with the reconnect fix: root.blocks.zst sha256 2c9169de65fd5e7d...

### D35. No company Wi-Fi (802.1X)
iwd takes MD4, DES and Diffie-Hellman from the kernel for it, and Orchard's kernel 0.4.5 is built without them (read
from the configuration inside the kernel file). It would have worked on the virtual iPad and failed on the real one.

### D36. Every sandboxed app has limits for memory and processes
Corrects D28: Orchard's kernel does have control groups for memory. Each app may take half of the memory and a quarter
as swap, and 256 processes; all together 65 %. At the limit the kernel ends that app and nothing else, and a message
says so. The shell and EliOS's own apps come first when the processor is busy. Also new: an app that ends before it
shows a window is reported, and its icon works again at once (it ignored taps for eight seconds).
Tested on PC (virtual iPad): an app that takes memory without end was ended at 740 MB, one that starts processes at 253.

### D37. Our own on-screen keyboard
Replaces wvkbd (D12). Part of the shell (`shell/shell/TouchKeyboard.qml`), it types through the compositor's virtual
keyboard protocol. New: sharp letters, digits and accents by holding a key, QWERTY, QWERTZ and AZERTY, a key to put it
away (a tap in the app brings it back), and Esc, Tab, Ctrl, Alt and arrows only in the terminal. A letter counts when
the finger leaves, or when the next finger lands, so fast typing keeps its order. No word suggestions or emoji.
Tested on PC by touch: into a real terminal, byte by byte, with two fingers; in portrait and in the light theme.

### No translations for now
213 texts, no second language asked for, and nobody here to check one.

### The PC this is built on has faulty memory
Found on 2026-12-24, after GCC crashed inside its own memory management, as clang had the night before, and an image
build had ended silently. `tools/ramtest`: 73 errors in 60 s in 16 GB; single bits, 3 and 7 of a byte, partly at the
same addresses again. Until it is repaired, a release counts only if two builds have the same contents.

### Tested on PC: the release with keyboard and limits
Two builds from nothing had the same 12076 entries, byte for byte (`tools/twice`), so the faulty memory did not get into
them. For that, times were taken out of the program and apk's log out of the image. `tools/test installer` and
`tools/test release` pass, with the Wi-Fi password typed on the new keyboard. root.blocks.zst sha256 3ef3fcbe17937a15...
Not covered: errors after the comparison, for instance while the release is copied. Nothing of this ran on an iPad.
In the first run the headphone test was skipped (its packages did not download) and still said "ok". Skipped tests now
say SKIP, and the download is repeated. Run again on the same installed release: passed.

## 2026-12-24, evening: Everyday apps

### D38. Five apps first: Clock, Notes, Calendar, Sketch, and Pictures made whole
Asked: "start designing apps". Chosen because a tablet is used for them daily and they need no new packages. Pictures
only said "Open a picture from Files"; it now shows all pictures. Not chosen: a web browser (an engine for today's web
does not fit 1 GB), mail (accounts and passwords), music (needs a decoder; mpv is in Get Apps). Music is the next one.

### D39. One look: list beside content, dots for time
Landscape shows the list and the open item side by side; portrait gives them one after the other or stacked. New shared
parts in `shell/ui`: Wheel, Segments, Empty, DotRing. The ring of sixty dots is EliOS's sign for time, and cheap: one dot
is redrawn per second. Nothing has to be saved by hand in Notes and Sketch.

### D40. Files instead of a database
Notes are text files, the calendar is one .ics file, sketches are PNG. Backups and other programs work without EliOS.
Repeats: daily, weekly, monthly, yearly. Rules that EliOS doesn't know stay in the file but are not followed.

### D41. The shell rings, not the Clock app
A closed app cannot ring. It also shows on the lock screen, where it can be stopped but does not unlock. Alarms more than
five minutes late are reported instead. The iPad's clock may be able to wake it from sleep; not known, so not promised.

### D42. A setting for the time zone
There was none. Orchard's installer sets the system's; this one is the user's own, without root rights.

### Older faults found on the way, fixed
- **Settings changed in the Settings app did not reach the shell until a restart**: the time until the screen goes off,
  rotation and gestures. No test had changed them from another program; `test_settings_reach_the_shell` does.
- Moving to the trash failed for a new user, in Files too: `~/.local/share` did not exist.
- Settings > Apps lists added apps first; they were below EliOS's own, which have nothing to choose.

### Tested on PC
238 unit checks; every new app by touch (`tests/test_shell.py`); on the virtual iPad a timer rang with its app closed and
the recorded sound had our three tones (`clock_rings`). Memory per app 17 to 45 MB of its own; Sketch has the most.
Compilers crashed several times during this because of the PC's faulty memory. **No release was made**; out/release is
still the one before these apps. Not known: how fast Sketch draws on the A7, how loud the alarm is on the real speakers.
Endurance, 6 minutes (`tests/soak.py 6`): after the first 10 rounds the shell grew 100 kB in 50 rounds, the compositor
nothing, no files left open. Too short to compare with the 43 kB per 100 rounds of the 30 minute run; repeat that before
the next release. The rounds do not open the new apps.

## 2026-12-24, night: Music

### D43. Small decoders instead of FFmpeg or Qt Multimedia
libsndfile (MP3, FLAC, Ogg, Opus, WAV), faad2 (AAC) and TagLib: 3.5 MB. FFmpeg would be over 19 MB with its video encoders, Qt
Multimedia needs PulseAudio. M4A files are read by our own code (`shell/media/aac.cpp`), as faad2 has no reader for them.
Not played: copy-protected songs from iTunes, Apple Lossless, WMA. Copy-protected ones are said to be so.

### D44. The decoders are a module that only Music loads
Shell and apps are one program; linked into it, the decoders would cost every app memory.

### D45. MPRIS between Music and the shell
A standard, so other players work with it too. Taking headphones off pauses. While paused the sound device is free.
In the background Music is not the first app to be ended when memory is short, as long as it plays.

### D46. Three rows on the home screen in landscape
The 13th app would have been alone on a second page. The rows are 134 points high instead of 136.

### Tested on PC
`test_music`, `test_music_from_files`: the pretend speaker measures the tone, so the tests know which song is heard. On the
virtual iPad all five kinds were played by touch and recorded from the sound card. 4,800 damaged M4A files, opened under
address and undefined-behaviour checks: no fault. The other kinds are left to their libraries. Memory: 20 MB of its own.
Whole suite on the virtual iPad: passes; `installed` was skipped, it needs an installed disk.
Not known: whether the buttons of Bluetooth headphones arrive, which depends on `uinput` in Orchard's kernel.

## 2026-12-24, night: Reader, and a fault with headphones

### D47. PDFs are read by a sandboxed helper
PDFs come from strangers and Poppler is large. So `shell/pages/pages.cpp` runs in bubblewrap without network, files or rights,
with a memory limit, and gets the document as an open file. Checked on the virtual iPad from inside its own namespaces.
Poppler instead of MuPDF: 3 MB instead of 50. Liberation fonts came with it (4 MB): many PDFs count on Times and Helvetica.
Not possible yet: selecting text, notes in PDFs, EPUB. Xournal++ in Get Apps writes on PDFs.

### D48. Headphones: no sound until their volume has held for a second
**Fault found: headphones could start at full volume.** They announce a volume of their own when they connect, often 100%. If that
came after our 40% it won, and the shell ignored changes in the second after its own. In 2 of 4 runs on the virtual iPad.
Now the sound goes to them only after three equal, quiet readings; a leap upwards later is undone, a small step is taken as
their buttons. If they don't obey, the speakers stay. After the fix: quiet in all 7 runs that got that far. `test_headphones` lets
the announcement come late every time. **The release made before this (3ef3fcbe) has the fault.**
An older check of the headphones' buttons sent its signal from the wrong sender, so it had tested nothing; it does now.

### D49. "The system is up" is said whenever it is true
`elios-ready` gave up 30 s after the session's start. One of four virtual iPads was slower than that. It now waits in the background,
up to five minutes, and nothing waits for it. 24 fresh starts after that one: all came up, in 16 to 39 s.

### D50. The font cache is made at the first start
It was empty, so every sandbox read all fonts again. Making it in the image did not last: it depends on folder dates.

### Tested
PC: 16 + 32 + 5 and the unit tests. Virtual iPad: all parts pass, `installed` skipped. Reader there: opens in 0.6 s, 0.5 s a page (emulated, so not
the A7's speed); 33 MB of its own plus 7 MB for the helper.

### D51. A new release, out of two equal builds
Because of D48, and with Clock, Notes, Calendar, Sketch, Music, Reader and the gallery. The PC's memory is still faulty: compilers crashed or
hung at least four times on the way, one for 20 minutes. `tools/twice` now goes on after that; what counts is that two builds from
nothing are equal: 12,198 entries, the same both times. Download 157 MB, 2.0 GB on the iPad.

Rehearsed (`tools/test release`): Orchard's installer put it on a virtual disk, and the suite ran on that. Everything passed but
`clock_rings`, whose tap came before Clock was on the screen (five virtual iPads had just started). The test now waits for the window;
then 8 of 8 on the installed release. The whole rehearsal was not repeated after that; only the test changed, not the release.

Endurance, 30 minutes, 260 rounds with the new apps in turn: shell +100 kB per 100 rounds (its readings swing by 250 kB), compositor +6 kB, no
files left open. 3,925 damaged PDFs through Reader's helper: no crash, none took longer than 0.1 s.
Its `root.blocks.zst` begins with sha256 2a164d7f.

### D52. The phosphor look, and the way back
The owner asked for an interface like a phosphor terminal, in characters, still worked by touch, with the old one kept to fall back on.

- **The way back.** The project is a git repository now. The tag `gui-classic` (and the branch `main`) is everything as it was in the release of D51;
  that release is also kept in `out/release-classic`, ready to install. The new look is on the branch `phosphor`.
  Back to the old one: `git switch main`. Settings carry over in both directions: the new look has its own keys.
- **Only the paint changed.** Every position and size to touch is as before, so the tests by touch still say something. They passed after
  changes to their colours, and to one tap that had been at the edge of a tab.
- **One colour.** `ui/Theme.qml` mixes everything from two: the ground and the glow. Four phosphors: green (P1), amber (P3), white (P4) and ice.
  "Dark letters" turns it round for sunlight. Exceptions: red for what can't be undone, the colours of the user's own calendar events,
  and photos, sketches and PDFs, which are the user's. Reader's moon button shows pages in the screen's colours.
- **A font of our own.** Terminal fonts are either bitmaps, too fine at 264 dots an inch, or too wide for the layouts. `tools/font` draws Terminus Font
  as outlines in which a dot is 2x2 pixels, one family for each of nine heights, so every text has the same dots. OFL; another name, as that asks.
  Inter is no longer in the image.
- **Characters.** Icons are pictures of 10x5 characters (`ui/Art.qml`); icons of other apps and album covers become dots of the one colour.
  Buttons are in brackets, chosen things are turned round, frames carry their names, levels are rows of blocks, the time is built of blocks.
- **No flicker, no moving scan lines, no blur.** They would redraw the whole screen all the time, on a CPU and a battery from 2013. The lines on the
  home screen are a still pattern.
- **The rest follows.** The terminal gets font and colours when it starts, unless the user has a `foot.ini`; GTK apps get a style sheet through the sandbox.
- Found on the way: a colour called `onAccent` was always black, because QML takes `on...` for a signal handler. On black glass nobody could see it.

Checked: 34 shell tests on the PC, one of them for the terminal's colours and one that words on filled places can be read; all tests on the virtual
iPad (219 MB in use with the home screen, 222 before). Processor time against the old look, same touches, twice each: shell start 190 ms (was 240),
control center 18-20 (13-15), eight pages of Settings 83-87 (60-63), the rest alike. No release was made of it: first the owner should say whether it stays.

### D53. Meters for the processor and the GPU
The owner asked for them. They are in three places: the status bar (always, with a switch in Settings, Appearance), the control center (with
memory; a tap opens System Monitor) and System Monitor (graph of the last minutes, each core, clock, GPU).

- **The GPU says "off", because it is.** EliOS draws with the processor (D4), and the kernel's driver takes the A7's GPU only with
  `powervr.exp_hw_support=1`, which EliOS doesn't set. A made-up percentage, or the processor's drawing called "GPU", would be a lie. In its place
  System Monitor shows what the compositor takes of the processor. That leaves out what apps spend on drawing themselves.
- **If the driver is ever on**, the meters show "awake" or "asleep", the clock, and which part of the time the GPU had power. That is more than it
  worked, because it falls asleep 1 to 2 s after its last job. The true counter (`busy_ns`) is in debugfs, for root alone; not worth a way in for a GPU we don't use.
- **No temperature of the chip.** The kernel package has a sensor driver for the A9, none for the A7. The battery's is in Settings.
- **Cheap.** Read every 2 s, only while the screen is on and unlocked. On the PC 0.45 ms of processor time a second for the shell and 0.09 for the compositor;
  with the switch off nothing that can be measured. The meter counts itself.
- System Monitor's list now counts in parts of the whole processor, as the meter does; before, 100% was one core. "Processor" there was the load average,
  which is not how busy the processor is; it is still shown as "load".

Checked: units with a pretend iPad and a pretend GPU driver; `test_meters` on the PC; on the virtual iPad `meters` fills both cores and
looks for the red bar, 4 of 4. Its other tests pass too. The A7's own clock and a real powervr driver were never seen: the files' names are the kernel's usual ones.

### D54. A release with the phosphor look, and images that are checked after packaging
The owner asked for a release of the new look, tested, and not on `main` yet. It is in `out/release`, made from the branch `phosphor`. `main` and the tag
`gui-classic` are as they were; the release with the old look stays in `out/release-classic`.

- **Two builds from nothing, equal**: 12,214 entries. Build tools crashed five times on the way (one of them Qt's `moc`, whose "terminated due to signal 11"
  `tools/twice` didn't know; now it does and goes on).
- **Fault found: the PC's memory spoils images while they are packaged**, which is after that comparison and before the checksum is taken, so nothing saw it.
  The release of D51 had it: one bit made `usr/lib/libmenuw.so.6.6` into `libmenuw.so.>.6`, and with that the folder's checksum was wrong.
  Its rehearsal passed all the same. Nothing of EliOS uses that library.
- **`tools/unpacked`** unpacks a release's image, checks its file system and compares every file, link and folder with the archive (not owners and
  permissions). `tools/release` makes another image until one passes, at most four. A failure may be the check's own memory, so it is tried three times; a pass can't be luck.
  Of seven images packaged with it today, five were wrong. The memory is getting worse: **repair the PC before relying on anything it makes without such a check.**
- **`out/release-classic` was packaged again** from its archive, which was right; checked in the same way. The damaged files are in `.work/classic-damaged`.

Tested: PC 16 + 35 + 5 and the units, no failures. `tools/test release`: Orchard's installer put it on a virtual disk, and everything passed there, `installed`
and `clock_rings` too, and the start with a destroyed boot partition. 221 MB of 965 in use at the home screen. Download 154 MB, 2.0 GB on the iPad.
`root.blocks.zst` begins with sha256 e04d7cd1; that of the repaired old one with 2d5c1215. Neither has been on a real iPad.

## 2026-12-25: Real keyboards, text, books, and a review

The owner asked for everything on the list (selecting text, word suggestions, EPUB, more glows, a review of all code) and for Bluetooth keyboards. All of
it is on the branch `phosphor`. Other interface languages wait for an answer: which, and who reads them over.

### D55. A real keyboard is a full way to use EliOS, not only for text
- **It works**: Orchard's list for this iPad (J71) reports a Bluetooth keyboard typing; its kernel package has `uhid` and `hidp`, which EliOS loads. **Never tried on our iPad.**
- **Cmd is Ctrl for apps**, because the keyboards people pair with an iPad say Cmd, and Linux programs listen to Ctrl. What the system takes: Cmd alone, Cmd+H,
  Cmd+Tab, Cmd+Space, Cmd+W, Cmd+comma, the keys for light, sound and music. Alt+Tab and Ctrl do what people from PCs expect.
- **On the home screen typing searches**, so an app opens with its first letters and Enter.
- The on-screen keyboard makes room while a real one is there, and is back when it goes, for instance because its battery is empty.
- Layout and Caps Lock are settings; the layout begins with the language of the on-screen keyboard.
- **Tested with a keyboard made of software** (`tests/btkeyboard.py`): a Bluetooth LE keyboard on a second virtual controller, through real BlueZ, the kernel's
  HID driver and libinput. Pairing with the code that EliOS shows, typing a note, copy and paste, volume keys, low battery, sleep and return without Settings.
  What that leaves out: radio, the iPad's own Bluetooth chip, older keyboards without LE.

### D56. Copied text outlives its app
On Wayland the app that was copied from hands the text over at each paste, so it is lost when that app closes, and on 1 GB apps are closed often. The compositor
keeps the last text, up to 1 MB, not what an app marks as secret (password managers do). Pictures are not kept.

### D57. Word suggestions without a service and without guessing sentences
Word lists of the Android Open Source Project (Apache 2.0, its text is beside them) for ten languages, sorted for search and mapped from the flash, so they
cost next to no memory. It completes and corrects single words. Nothing is changed by itself: a wrong correction annoys more than a missing one. A word of the user's own
counts after its second use. It stays on the iPad, readable by the user alone, and Settings can empty it.

### D58. Text is selected by touch in our own apps
Qt has no handles or menu for that. `TextTools.qml` has: hold a word, drag the handles, Cut, Copy, Paste, Select all. The terminal and foreign apps have their own.

### D59. EPUB in the sandbox that reads PDFs, laid out by Qt
A book is a web page in a zip file, and comes from strangers as PDFs do. No web engine, which would be larger than all of EliOS: Qt's text document knows enough HTML and CSS for
novels. Pages have the shape of the screen; the book's colours and font sizes are ignored so that night mode and A-/A+ work. Not shown: fixed layouts such as comics,
formulas, embedded fonts. Copy-protected books are named as such. Moby Dick opens in 0.4 s on the PC, with 75 to 99 MB for the helper; the A7 will take several times as long.

### D60. Three more glows, and a tube that warms up
Violet, rose, lime. At the start the picture opens from a line, once. **No scanlines or flicker over the whole screen**: every frame would be drawn in full by the
processor, on an iPad without a usable GPU.

### D61. Review of all our code
Read in full: compositor, shell and apps' C++, helpers, scripts that run as root. Tried with memory-error detection (AddressSanitizer, UBSan): the compositor's and
the shell's tests, and 32,000 damaged songs and 800 damaged books, with no error left. Found and fixed:

| Fault | What could happen |
|---|---|
| The compositor used a client's memory after freeing it, when a program sent a command and hung up at once | **The whole screen session could crash**, with every open app. Only programs of the user could do it, not sandboxed apps |
| An app's name or window title that isn't valid UTF-8 | The shell could not read the list of open apps any more |
| A sound file with nothing in it, on repeat | Two or more processor cores busy until it was stopped |
| A sound card that disappears | The shell busy for ever |
| Headphones: after 14 s without an answer from the sound server, or if a command to it hung, the shell gave up | Music stayed on the speakers until they were connected again; likeliest on the slow A7. Now it goes on trying |
| After a busy moment of a quarter second in mid-swipe, the timer for "hold" ran before the touches that had waited | Home became the overview of open apps, and the next tap only closed that. Now waiting touches come first |
| With a real keyboard, Enter, space, Backspace and Esc were lost if they came before the search on the home screen had opened | A fast typist's "notes", Enter opened nothing. Seen in a rehearsal under load; the slow A7 would show it often |
| "Battery low" came only if a reading was exactly 10% | No warning after waking at 9% |
| Settings searched for Bluetooth devices and Wi-Fi networks as long as such a page was open, also in the background | A drained battery, disturbed headphones and keyboards. Now only in front, and for three minutes |

Not found: a way out of the sandbox, a way for apps to reach the control socket or the session's bus, names that are taken for HTML.
Left as it is: pictures in Pictures and Sketch are decoded in the app itself, with the user's rights, by Qt's decoders. PDFs, books and foreign apps are in sandboxes.
Two tests were wrong rather than the program: one connected a keyboard twice, and the first version of the one for empty songs did not reach the fault.

### D62. Checking what came in packages, and rehearsals that say what failed
- **The faulty memory again.** Of the two builds for this release, one had a damaged `libLLVM.so.22.1`, a file that comes ready-made from Alpine. `tools/twice` saw it,
  the package's own checksum said which copy was right, and an image made anew was equal to the good build in all 12,226 entries.
- **`tools/packaged`** (new) compares every packaged file in the image with the checksum apk noted for it. Two equal builds can share damage, for instance from one bad
  download; this finds that too. `tools/release` stops on any difference beyond the 14 files that EliOS changes on purpose.
- **The rehearsal**: unpacking the image is tried twice (zstd's checksum tells); each failed test leaves its own picture; installing an app fails when the download
  stands still, not after three minutes, because the line gave only 0.2 MB/s; the Bluetooth keyboard no longer waits for that install.
- Once the first tap on Clock had no effect within 15 s in a rehearsal. Three fresh copies of the same system and the next rehearsal didn't repeat it.
  It came again two rehearsals later. Five machines started together, with a picture before the tap, showed it: **the screen was still empty.** The test began 5 s after
  "ready", which only says that the compositor runs; the shell had not drawn yet. A fault of the test, which now waits for the home screen. (On the way another
  explanation, a swipe that passes for a hold, turned out wrong for this, but was a fault of its own: D61.)

### D63. The release with keyboards, words and books
`out/release`, made on 2026-12-25 from commit bf564fe on `phosphor`; `root.blocks.zst` begins with sha256 f34a298f. 149 MB to download. `main`, `gui-classic` and
`out/release-classic` are as they were.

- **Two builds from nothing, equal** in 12,226 entries; 8,380 packaged files as their packages say; the image holds the archive unchanged; Orchard's installer reads it.
- **`tools/test release`: everything passed, nothing skipped**, among it the Bluetooth keyboard, headphones, an app from the internet, and the start with a destroyed boot partition.
  205 MB of 965 in use at the home screen. PC: 46 + 22 + 5 tests and the units.
- **It took six rehearsals.** They led to three faults of EliOS (headphones, keys lost before the search opens, the swipe; all in D61); the other failures were the
  tests' own or the PC's memory. Rehearsing under load, with five machines at once, finds what a quiet PC hides: the A7 will be slow as well.
- **Never on a real iPad**, like all before it. Bluetooth here is virtual: no radio, no Apple chip.

### D64. A fish pond on the lock screen
The user's wish: an ASCII animation, seen from above, of fish swimming down a pond. `shell/src/pond.cpp`; `docs/pictures/pond.gif` shows it (at half its pace of pictures).

- **Computed, not a film**: each koi has a backbone that follows the way its head took, with a wave down to the tail; every character is looked at in eight places and gets
  the sign that fits. So no two are alike, they bend in curves, keep out of each other's way, and it works in any glow and either orientation.
- **Behind what is to be read** (clock, PIN pad) they are faint, as if deep down.
- **Cost**, on this PC: shell about 5 %, compositor under 2 % of one core, eight pictures a second; no more memory. **Guess** for the A7: a quarter to a third of one of its two
  cores, only while the lock screen is lit. To be measured there. It stops when the screen goes dark and while an alarm rings.
- The compositor (wlroots) draws the whole screen if more than 20 rectangles changed. Opaque things above the pond get cut out of the changed area, which made about 60 of
  a dozen. Hence the opacity of 0.996 in `Lock.qml` and the shape of the tiles.
- Settings, Screen lock, "Fish pond" switches it off. As before, there is a lock screen only if a PIN is set.

### D65. Fish that shy away, and a lock screen without a PIN
Both the user's wish.

- **A touch on the water** makes a ripple; fish within about 250 points turn away from it and dart off, the nearer the faster, and are calm again after a second or so.
  Keys above the water keep their touches to themselves.
- **Without a PIN** the screen is now "covered" whenever it was off (`cover` in the protocol): a large clock and the pond; a swipe up, any key or the home button opens it.
  On by default, since the pond is wanted either way; Settings, Screen lock switches it off. Not after a start: the home screen comes up as before.
- **It must never become a way around a PIN.** So the compositor, not the shell, decides: `open` works only for what was locked without a PIN, and only if there still is none,
  looked up at that moment. A PIN file that disappears opens nothing. `test_a_cover_is_no_way_around_a_pin`.

### D66. Headphones on a slow iPad
In a rehearsal the headphones step failed once with "not quiet at first". **It could not be repeated**: 15 fresh machines, five at a time under load, all passed, and in the ten
whose volume was recorded it was 40 % for two to four seconds before any app could play. The step didn't keep the value it had read; now it does. Looked at because of it:

- **Fault found and fixed**: "just connected" was counted from the connection. If the sound server needed longer than 5 s, the headphones' own volume, coming after that, was taken
  for the user's wish and saved. It counts from the switch to them now. `test_headphones_with_a_slow_sound_server` failed with the old code (0.62 instead of 0.40).
- If headphones announce a volume that is too loud, it is set right at once; before, EliOS waited 200 ms and asked the sound server first.

### D67. The release with the pond
`out/release`, made on 2026-12-25 from commit f2f7e01 on `phosphor`; `root.blocks.zst` begins with sha256 2e0c027d. It replaces that of D63. New: the fish pond, the lock screen
without a PIN, and the headphones' volume on a slow start (D64 to D66).

- Two builds, equal in 12,226 entries; 8,380 packaged files as their packages say; image and installer checks passed. The PC's memory showed itself again: four compiler
  crashes, and one file that was read wrongly by a check and rightly by the next.
- `tools/test release`: everything passed, nothing skipped, now with `lock_screen_without_a_pin`. 216 MB of 965 in use at the home screen. PC: 49 + 23 + 5 tests and the units.
- Open: the one headphones failure of D66 has no explanation. Never on a real iPad.

### D68. The phosphor look stays; any colour for it; English
Decided by the user on 2026-12-25:

- **The phosphor look is EliOS's look**: `main` has moved to it. Backups, all of them checked: tags `gui-classic` (the first look) and `gui-phosphor` (as released in D67), releases
  `out/release-classic` and `out/release-phosphor`, and the whole history in `out/backup/elios-2026-12-25.bundle` (`git clone` it). All on this PC's one disk.
- **English** is the language of EliOS. It was already; no translations are planned. The keyboard's word suggestions in other languages stay.
- **Any colour**: Settings, Appearance has a slider for the color and one for its strength besides the seven. Only the sample follows the finger, the rest changes when it lets go,
  since on the A7 a new colour means drawing everything. `Theme.tube` makes a colour as light as it takes to be read on black (contrast above 7 to 1, tested over the whole slider).
  It reaches the terminal and apps from elsewhere as well.

### D69. Builds until two are equal
A release with the sliders of D68 was stopped by `tools/twice`: the two builds differed in `usr/bin/elios`, our own program, after seven compiler crashes. Nothing was packaged.
The PC's memory seems to be getting worse. `tools/twice` now goes on, with up to five builds, until one equals an earlier one in every file, and reads compilers, headers and
sources from the disk again before each: a file spoiled in the kernel's cache could have spoiled two builds in the same way.

### D70. The release with any colour
`out/release`, made on 2026-12-25 from commit dc4e7a3; `root.blocks.zst` begins with sha256 fec8543d. It replaces that of D67, which stays as `out/release-phosphor`.

- Builds 1 and 2 equal in 12,226 entries, after six compiler crashes; 8,380 packaged files as their packages say; image and installer checks passed.
- `tools/test release`: everything passed, nothing skipped. 214 MB of 965 in use at the home screen. PC: 49 + 23 + 5 tests and the units.
- Never on a real iPad.

### D71. EliOS as a package of its own, and updates over the cable
Until now a new version meant installing again, which erases the user's files. The first weeks on a real iPad will bring many small corrections, so this had to exist before the first installation.

- **All of EliOS that isn't Alpine's or Orchard's is now one signed apk package** (`tools/package`): programs, services, settings. The image installs it like any other. The image is the same as
  before in every file but the package records; it is now also the same archive, bit for bit, when it is made twice. Every file but the three with the accounts can be checked against its package.
- `tools/update` builds, packs and sends it over SSH; `/usr/libexec/elios/update` installs it. Files, PIN, Wi-Fi, installed apps and settings in `/etc` that the user changed stay.
- **Only a newer package with our own signature is taken**, not even one signed by Alpine: the user's programs may call this helper, and must not choose what root installs. The key is made on
  the PC the first time, in `~/.config/elios-signing`, outside the project and its backups. **Without that key an installed EliOS can't be updated this way.**
- **A new version is on trial** until its shell has been there for 20 s. `supervise` decides, not the cable: if the session ends five times, or there is no lasting shell for 100 s, the version
  before comes back, also after a restart in between. `tools/update back` does it by hand, one version deep. The first draft left this to the waiting command; then an iPad restarted in the middle would have stayed broken.
- Found by the tests: the PIN helper creates `/var/lib/elios` for root alone. A folder of ours in it made it readable to all; updates have `/var/lib/elios-update` now.
- Not covered: a new version whose kernel or start-up services fail before the session starts. Kernels still come from Orchard. Services started at boot are the new ones after a restart.
- Tests: `update` (foreign key, damaged, cut off, empty, not newer; a good one; back) and `update_that_fails` (session ends, shell ends) on the virtual iPad.

### D72. A home screen to arrange, and what is next
PROJECT.md section 6 asks for a customizable layout and optional widgets. They were missing.

- **Hold an app and move it**: to another place, to the next page by waiting at the edge, into the dock, within it and out of it. Let go in place, it shows its menu as before. While it is carried
  only the app under the finger and a frame around its place are drawn; the others move when it is let go. Icons that give way all the time would mean drawing the page again for each step.
- Apps can be hidden from the home screen (menu, or Settings, Apps); the search still finds them. New apps come after those that were arranged.
- **"Next"** above the search: appointments of today and tomorrow and the next alarm, three lines in order of time, a tap opens Calendar or Clock. Not there when there is nothing. Switch in Settings, Appearance.
- Settings, About says from when the version is.

### D73. Five virtual iPads at once, not six
To save time the system test ran on six machines while the PC also compiled. Music and the power menu then failed, and one machine never started; alone, the same music test passed. It was the load.
Five machines, nothing beside them, and the tests wait for what they need instead of a fixed time. The switch-off test no longer waits for ever when it fails.

### D74. An error message may be the memory's, too
A release build stopped in `tools/twice`, and `out/release` stayed as it was. One image had a spoiled `libLLVM.so`, one listing a spoiled file name, and then a compiler reported an error in a
Qt header that is right on the disk. The last one ended the run, since only crashes were tried again. Now errors are, too, after reading everything from the disk again; the third ends it.
The listing is made until it comes out the same twice running, and `tools/package` checks the signature it has just made.

### D75. Keeping bad memory out of the way, and a clash found by the rehearsal
- **The memory**: the PC now spoiled every one of four images. `tests/ramhold.c` found the errors in a few fixed pages (129 errors in 17 pages of 4 KB, nearly all wrong more than once; always bit 3 or 7
  of a byte). `tools/ramhold COMMAND` searches the free memory, keeps the bad pages locked and gives back the rest while the command runs. No administrator rights are needed. It isn't complete: a check
  with the pages held still had 8 errors in 45 s, since some places fail only now and then. A crutch until the memory is replaced; all checks stay. With it the next image was right at once.
- **The clash**: Orchard's kernel package brings the key `etc/apk/keys/orchardlinux-packages-*.pub`, and so did the new EliOS package of D71. apk refuses a file of two owners, so Orchard's installer
  stopped after writing the disk. `tools/test release` found it. The key belongs to nobody in the image now, as before, until the kernel's package takes it.
- `tools/release` had by then replaced a good release with that one. The one before is now kept as `out/release.before`. The release of D70 is lost as files; it can be built again from commit dc4e7a3.

### D76. The release that can be updated
`out/release`, made on 2026-12-25 from commit 9acd548; `root.blocks.zst` begins with sha256 eadad684. New: updates over the cable (D71), the home screen to arrange and "Next" (D72).

- Programs from two equal builds; the image made twice more after the correction of D75, equal in 12,235 entries; 8,476 packaged files as their packages say; image and installer checks passed.
- `tools/test release`: everything passed, nothing skipped, with `update` and `update_that_fails` on the installed system, beside Orchard's kernel package. 213 MB of 965 in use at the home screen.
- PC: 51 + 23 + 5 tests and the units. Sanitizer build: the new screens and the glow's sliders, nothing found.
- Never on a real iPad.

### D77. The release holds on sound memory
The user reports the PC's memory as repaired (2026-12-25). It runs on one 16 GB stick in channel A now. `tests/ram.c`, 11 GB for 480 s: 0 errors in 967 rounds; the faulty setup had 187 in 90 s.
Not run: MemTest86+, which reaches the rest of the memory.

- **`out/release` (eadad684) stays; no new one is needed.** Commit 9acd548 built once more from nothing, in a folder of its own: equal to the released archive in all 12,235 entries, and `elios.apk` the
  same bit for bit. No compiler crashed. Build root and sysroot are as their packages say.
- Checksums, `tools/packaged`, `tools/unpacked` and `tools/test installer` passed. `release-classic`: checksums and image passed. `release-phosphor`: checksums only, its archive wasn't kept.
- The signing key of D71, made while the memory was faulty, is valid (`openssl rsa -check`) and belongs to the public key in the image.
- 175 source packages against Alpine's security database of that day: no published fix is missing. That says nothing about faults without a fix, nor about Orchard's kernel, which isn't in the image.
- `tools/test`: two shell tests failed while the installer check compiled beside them; alone, 51 of 51 passed. They wait a fixed 2.5 s for the shell. `tools/test release` was not repeated.
- The double builds and `tools/ramhold` are no longer necessary. The image checks in `tools/release` cost little and stay.

### D78. Settings: Storage and Developer
PROJECT.md section 6 lists storage management and developer settings. Both were missing.

- **Storage**: free space, what EliOS, the four folders, the trash and each app from elsewhere take, and the eight largest files; a tap opens the place in Files. It looks through the folders on a thread
  of its own, only while the page is opened, counts like `du` and never follows links.
- **The trash can be emptied.** Until now "Move to trash" gave no storage back, and nothing in EliOS could. What an app kept can be deleted, also after the app is gone, but not while it runs.
  Both need a second tap on the same button, between 0.7 and 4 seconds after the first: a double tap deletes nothing. Links in what is deleted go, what they lead to stays (unit test).
- **Developer**, behind About: pictures per second and time for each of them, for step 4 of device-day.md without a computer; a field that shows where the screen feels fingers; and **a report** of hardware,
  drivers, services and logs, saved in Documents or fetched with `tools/report`.
- The report is made by one more root helper without arguments, since the logs are root's. It leaves out passwords, serial numbers and the second half of hardware addresses; names of Wi-Fi networks and
  Bluetooth devices may be in it, and the page says so. The test on the virtual iPad looks for the Wi-Fi password, the password's hash and the key. That test found the screen's identification
  block in the first draft, and 15 seconds of waiting because apk asked the internet before listing its own packages.
- The rows of the menu in Settings are 50 high instead of 54, so that all 13 are visible in landscape.
- **Release** built once from a3d38ca (`root.blocks.zst` sha256 9f7af29b…). The first rehearsal stopped at two faults of the tests: the one for Music tapped where the album would be while the home screen
  was still there, and the one for the report took "no sound card" for a fault of the helper. Both corrected (d0fc7f0), then the whole rehearsal again on the same release: all passed, nothing skipped,
  210 MB of 965 MB in use at the home screen. PC suites: compositor 23, shell 53, PIN 5, unit tests, 0 failed. Storage, Developer and word suggestions are clean in the sanitizer build.

### D79. An app that opens stays lit
Found through the test of Music: between the tap and the window, about two seconds on the virtual iPad, nothing showed that something was happening. The icon now stays lit from the tap until there is a
window, until the app has ended without one, or for 8 seconds at most. No animation: that would cost drawing time just when the app needs it. Two tests of the shell that waited a fixed 2.5 seconds
for the home screen (D77) now wait until it is there. Not in the release of D78.

### D80. A browser, YouTube and Canvas
The user wants normal apps to work, first of all YouTube and Canvas (2026-12-26). Both exist for iOS and Android only; what Linux can run of them is their websites. So: `elios-web`, a browser that can also be
one site as an app, with own icon, window, login and storage. YouTube and Canvas are on the home screen, and Get Apps makes an app of any address.

- **Engine: Qt WebEngine 6.11.1 (Chromium 140), Alpine's package.** It fits our Qt and draws without a GPU; its arm64 build doesn't use instructions that the A7 lacks. Price, measured: the packed image grows from
  199 to 369 MB, of which two fonts are 17 (emoji, Asia's scripts), without which titles on YouTube are boxes. No Widevine: films that are rented or bought don't play.
- **Two sandboxes.** The engine runs in EliOS's sandbox (D28, D36) plus Downloads, and keeps its own inside. Measured on the virtual iPad: a page's process has its own user, process and
  network namespaces and one more system call filter than the browser. It may use more memory than other apps (62%, and 45% swap). Camera, microphone, place and notifications are refused.
- **Canvas** asks for the school first, by the search service that Canvas's own apps use, and opens the school's page. Tried with a real school as far as its login page at Microsoft.
- **YouTube** is told that this is an Android tablet, which brings the lighter touch site, and that only H.264 up to 480 lines and 30 pictures a second can be shown.
- **Video at half the resolution.** The engine alone took 165% of one of the PC's cores and still reached only 22 of 30 pictures a second (640 x 360, full width): it is slowest at enlarging. Now the compositor
  asks an app that keeps the screen on for half the resolution and doubles the pixels while it turns the picture (3.5 ms for the whole screen; pixman needs 28), and a script shows the video on a canvas
  of just the screen's size: 75%, 30 pictures a second. **My estimate, not a measurement: the A7 has a fifth to a sixth of that speed per core, so 30 a second may still be out of reach.** It should then leave out
  pictures, not stall. If it's too slow, the next step is a video surface of its own beside the engine; much more work, so only after a measurement on the iPad.
- The canvas gives way to the video itself while the engine's own controls show, and when a video goes full screen by itself; both would be invisible otherwise.
- **Keyboard**: Qt says of any page that one can type there, so it came up over every video. The compositor now wants a cursor with a size, or text around it. A program that tells neither gets no keyboard by itself.
- "The screen stays on" goes by Wayland, because the engine's way, D-Bus, is closed in the sandbox.
- **A site that doesn't answer** gets EliOS's own message, and the page opens by itself once the site answers (a small request every 4 seconds, only while it is in front). Else YouTube, opened just after
  waking, would stay on an error until somebody taps. The message had been written before, but lay under the engine's own; a dropped connection on the PC showed it.
- **Five tests of the virtual iPad corrected**, none for a fault in EliOS: `lock_with_pin` typed the PIN while the screen of the new session was still black; `services` read the start messages of another machine; `sound_limits` didn't wait for the pretended sound card; the two for Bluetooth
  took a locked screen for a fault, when a slow download had lasted longer than the five minutes until EliOS locks. They also tapped
  before Settings was drawn. All of them wait for the picture now.
- `tools/build arm64` hides the arm64 Qt tools that come with the engine's development package, as it did with `libexec`.
- **Not tested**: a login at Google or at a school (needs an account), a course inside Canvas, anything on a real iPad.


### D81. The release with the browser
Built once from a62ab94 (`root.blocks.zst` sha256 00c94847…), in the worktree of D80. It is `out/release-web`; `out/release` is still the one of D78 (9f7af29b…), so both can be installed.

- Download 302 MB instead of 160, 2.5 GB needed on the iPad. The image holds the archive's 12,535 entries, Orchard's installer reads and plans it.
- The whole rehearsal (`tools/test release`) in one run: everything passed, nothing skipped. 219 MB of 965 MB in use at the home screen, 406 MB in the browser's control group with a simple page.
- Never on a real iPad.

### D82. EliOS in a window of the PC
`tools/try` builds and opens EliOS at 1024 x 768 in a window, with a pretended iPad behind it, the real websites and the PC's sound; the mouse is the finger. The user can try the logins at YouTube and at the
school's Canvas there, which I can't (no account), without the iPad. It keeps its own home (`.work/try-home`; `--forget` deletes it). Tested inside an invisible session: home screen, YouTube, its search field with the
keyboard, a connection to the sound server. Not tested: sound that somebody hears, X11, the size `large` on a real screen.

### D83. Calendars that are followed
Canvas gives each student the address of a calendar with everything that is due. Calendar can follow such addresses now (iCalendar, `webcal://`), and what is in them shows in the month, in "Next" on the home
screen, and as reminders (1 day before unless changed).

- **Read only.** Nothing of it is written to `Calendar.ics`. A tap shows the event, and "Open its page" the page: for Canvas in the Canvas app, where the user is logged in, and there the assignment itself.
- **The address is a secret**: who has it can read the calendar. It lies in a folder for the user alone (0700, 0600), not in the settings; no app in the sandbox can reach it.
- **A short process fetches** (`elios-calendar --update`), so the shell, which always runs, needs no network library. Every 3 hours while the screen is on, 15 minutes when Calendar is opened; only what has changed
  (ETag). After a failure not before 15 minutes. What was fetched stays when the site is away. At most 8 MB and 5,000 events each.
- **Finer repetitions**, which other calendars use: every second week, Monday and Wednesday, the last Friday, so many times, days left out or moved. Before, such events stood on wrong days. Calendar shows and
  keeps them, but edits only the simple ones.
- An `.ics` file in Files opens in Calendar, which offers to add its events.
- **One engine per browser app**: started again with an address, it hands that to the one that is open. Two engines on the same cookies would harm them.
- Tried with a real public calendar over HTTPS (56 events), a page that is no calendar, a site that doesn't exist and one with an expired certificate. **Not tried**: a real Canvas feed; its form (addresses of
  assignments, the doubled `VALUE=DATE`) is from my knowledge of it.
- PC suites: shell 56, browser 12, unit tests, 0 failed; two older tests (`notifications`, `headphones`) failed beside two other suites, passed three times alone, and now wait instead of counting on time.

### D84. Dark pages; and no filter for trackers, because it made pages slower
- **Dark.** The engine now tells pages whether EliOS is dark. YouTube is dark by itself since then. "Darken bright pages" in the browser's menu turns the others round, off at first since it can spoil pictures.
  Qt can't pass this on without a desktop's theme (`setColorScheme` does nothing here, measured), so it goes to the engine as a flag.
- **Tried and taken out: keeping big trackers and ad hosts out** (84 hosts, own list). It worked, 16 to 36 requests per page were stopped, but it was meant to save time and memory and doesn't. Measured on the PC, 40 s per
  page, processor time and memory with and without: Ars Technica 4.7 and 5.3 s, 500 and 505 MB; the Guardian 18.0 and 18.3 s, 613 and 610 MB (once each); weather.com, five times each, **77 to 109 s with it, 24 to 27 without**,
  and 830 to 920 MB instead of 570 to 580. Reason, seen in the requests: once Google's ad host is missing, the site loads a script that brings the ads another way, with 2,244 requests of its own. Such scripts change their names all
  the time; keeping up needs a large list and somebody who tends it. What it would still give is privacy, which nobody asked for at this price.

### D85. Videos, a player for films
Films in files could not be played at all. FFmpeg's decoders are in the image since the browser is (D80), so an own small player costs 1.4 MB (libswscale) and its own code. It opens films from Files and shows those in Videos,
Downloads and Pictures; a tap shows the controls, twice at a side skips 10 seconds, and long films go on where they were stopped.

- **Not mpv**, which is in Alpine too: its controls are made for a mouse, and it scales to all of the screen's pixels. **Not Qt Multimedia**: it needs a GPU to be cheap.
- **In the sandbox**, unlike EliOS's other apps: decoders of films have had many holes. No network, and the folders only to read. There is nothing to choose for it in Settings.
- **The sound sets the time.** A picture that comes too late is left out; far behind, the decoder skips those that no other needs. When paused it lets go of the sound device, as Music does.
- **Cost, measured on the PC** (30 pictures a second, whole screen, none left out; percent of one core, player and compositor): 640 x 360 14 + 12, 854 x 480 16 + 12, 1280 x 720 22 + 12, 1920 x 1080 31 + 14. The browser
  needs 75 for a film of 640 x 360 (D80; another film, so only roughly comparable). So what is dear in the browser is the engine, not the decoding. If YouTube is too slow on the iPad, a video surface beside the engine is worth its work.
- Qt's image node (`createImageNode`) drew nothing with the software renderer; the player copies the picture with the renderer's own painter, which also saves a copy.
- The compositor asked for full resolution again after the first picture of a window that shows a video from its start; it asks once more now, after the window has settled.
- **The terminal is no longer on the home screen's pages**, only in the dock: with one more app, YouTube would have stood alone on a second page. "On the home screen" in Settings brings it back.
- Tests: colors that tell the time, seeking, going on, turned films of phones, damaged and cut files, no sound device. Not there: subtitles, a choice of sound tracks, HDR.
- **Not tested on the iPad.** My estimate, not measured: 480 lines should be fine, 720 perhaps, 1080 not.

### D86. Screenshots, and banners that open what they are about
A screenshot is made with volume and power together, Print or Command+Shift+3, or the camera in the control center. It lies in Pictures, Screenshots; a tap on the message shows it.

- **`grim` makes it** (66 KB); the compositor offers `wlr-screencopy` to EliOS's own programs only, so an app in the sandbox still can't see the screen. Not while locked.
- **Volume and power, not Home and power** as on an iPad: Home acts when it is pressed, so the app would be gone from the picture, or Home would have to wait at every press. The step of volume is taken back.
- EliOS removes its panel, banner and volume display first. A test compares the picture with the screen, pixel for pixel.
- **Found with it: tapping a banner never opened its app.** Its handler closed the banner first, which ended the handler too. Messages opened from the list did work, and the tests had only tried those. Fixed for all banners.
- Not tested: the real buttons, and how long the A7 needs to pack 3 million pixels (`-l 3`, chosen without a measurement there).

### D87. Files copies, moves, packs and unpacks
It could only rename and throw away. What a course hands out is often a zip file, and so is what it wants back.

- **`cp` and `bsdtar` do the work** (libarchive-tools, 1.3 MB: zip, 7z, rar, tar with its packings; it writes zip). Files shows the progress and can cancel. Copy, go to the folder, "Copy here".
- **Never a half under a real name**: the result grows as `.elios-part` beside its place and is renamed at the end; never over something that is there ("name (2).txt"). Moving to another disk removes the original only after that.
- **Unpacking runs in a sandbox** that has the archive, the new folder, no network and nothing else: archives come from anywhere. An archive with a path that leads out is refused as a whole; links that lead out are removed; no
  program keeps special rights; below 200 MB of free space it ends. Tests try each but the last.
- The kind of an archive follows from the name's ending: Qt's own list of types, which it uses where the system has none, takes `.tar.gz` for a single packed file. The first version of the test missed that, because "nothing bad
  was unpacked" is also true when nothing is unpacked. It now asks for the good files too.
- The same trap elsewhere: since D85 the unit tests had not compiled, and my filter for the output showed nothing. `tools/test` now prints why. They pass (4 of 4).
- Not there: choosing several files at once, passwords for archives.

### D88. Subtitles in Videos
From the film itself and from files beside it (`Talk.en.srt`, `.vtt`, `.ass`); a button goes through them, and the choice holds for the next film. Text only, not the pictures of DVDs. A film from Videos, Movies, Downloads or Pictures now
keeps its real place in the sandbox, because the file beside it could not be seen otherwise; those folders were readable there before.

### D89. Reader opens Word and PowerPoint files
Courses hand them out, and nothing on EliOS opened them.

- **Their text, not their layout**: headings, numbered lists, tables, pictures, footnotes, equations on one line, speaker's notes, the outline. One source file (`shell/pages/office.cpp`) turns them into the HTML that Reader's helper
  already lays out for books, in the same sandbox. **Not LibreOffice**: hundreds of megabytes, made for a mouse; it can still be had from Get Apps where somebody needs to edit.
- Checked with 18 files of Apache POI's public test collection, among them a paper of 59 pages (0.4 s on the PC) and slides of a school authority: all opened, and I looked at the pages of eight. A test asks for exact text and order in files made for it,
  and sends 240 damaged ones through the helper: none ended it.
- Not there: Windows metafiles (a note stands in their place), charts, cells joined downwards, page headers, `.doc`, `.ppt`, spreadsheets, editing.

### D90. Notes makes Word and PDF files, to hand in
One could write on EliOS, but nothing made a file that a course accepts.

- **A button in Notes**: the first line becomes the title, `#` begins a heading, `-` and `1.` a list, `**bold**` and `*italic*` show in the note itself. It counts the words, can space the lines double, and saves in Downloads, where the
  browser's file picker looks first. Letter paper where the time zone's country uses it, otherwise A4.
- **Why not an editor for Word files**: opening somebody's file, changing it and saving it without losing what we don't understand is a different size of work. This only ever makes new files.
- Checked with LibreOffice and poppler on the PC, and by looking at the pages. The first PDF had every margin 12 times too large while the test, which only looked for the text, passed; it now measures places on the page. Not opened with Microsoft Word itself.

### D91. A tap opens what the browser has just downloaded
The browser said "is in Downloads", and one had to find it in Files.

- **The shell notices the file itself** and shows a message; a tap opens it with the app for its kind, or Files if there is none or if several came at once. It looks only while a browser or a website's app runs, and not at files that
  another EliOS app in front has made.
- **Why not from the browser**: its sandbox has no way to have anything opened, and gets none. A page can put a file into Downloads, as before; it can't open it, and the message shows the file's name and which app would open it.
- This brought a weakness closer that had been there before: see D92.

### D92. Pictures and songs are decoded in the sandbox
EliOS's own apps don't run in the sandbox. Reader had always left its files to a confined helper, but Pictures and Music read theirs themselves, with all the rights of the user: PNG, JPEG, SVG, MP3, FLAC, AAC, tags. Music does that with everything
in Downloads as soon as it opens, and a web page can put a file there without asking. One fault in one of those libraries would have been enough.

- **Two more helpers, `pictures` and `sounds`** (`shell/src/helper.h`): no network, no files; they are handed one open file at a time and answer with pixels, sound or tags. What they answer is checked. If a file ends one, that file is left out.
- Music itself didn't change: a stand-in with the decoders' interface talks to the helper. The module `media.so` is gone.
- **WebP** comes with it (`qt6-qtimageformats`): most pictures on websites are WebP, and Pictures didn't know it.
- Tests: a photo turned by its camera, WebP, SVG, damaged and empty files, covers in and beside songs, helpers that are killed while they work, and that Music has no decoder loaded any more.
- The music test failed once right after a build and then passed 19 times, 16 of them eight at a time. I have no explanation for the one.
- Still read outside a sandbox: text files, notes, calendars (also those from the internet; our own parser) and the icons of installed packages.

### D93. Reader opens Excel files
The third kind that courses hand out.

- **What each cell last showed**, as a table for each sheet: dates, times, money, percentages and thousands as the file asks. Nothing is calculated again; hidden sheets, charts, colors and joined cells are left out.
- **Wide sheets are cut**: as many columns as fit, the rest below, each time with the first column, which mostly says what a row is about. 2,000 rows of a sheet, then their number.
- Checked with 16 files of Apache POI's collection; a 17th, made to exhaust programs that read it, is refused. 360 damaged files of the three kinds don't end the helper.

### D94. Several files at once in Files
Hold a file, or "Choose several" in its menu; taps add others. A bar offers copy, move, zip and trash for all of them. A zip file of several is named after their folder. Several are copied one after the other; the first error ends it and is shown.

The virtual iPads found nothing wrong with D85 to D92 (25 tests; the two new ones look at Pictures' helper in its real sandbox, and make a Word file of a note by touch and open it in Reader). One test of the Bluetooth keyboard tapped before Settings was
drawn, on a PC that was busy with other tests. The first remedy looked at a place where the home screen's clock can be bright too, and changed nothing: the test failed again,
and "Get Apps" in the same way, which hung for 14 minutes because its own questions counted as progress. All tests that open an EliOS app now wait for the line below its title.

### D95. Helpers without work end after 20 seconds
The helpers of D92 stayed for as long as their app did. On 1 GB that is memory for nothing: the ones for pictures and tags are needed for moments. Without a question for 20 seconds they now end, and begin again with the next. The one that plays stays.
Music's side replaces a helper that has been idle for 15 seconds, so that no question goes to one that is just ending (found by reading, not seen). The virtual iPad test of Music now counts the helpers in its memory and processor figures; the figures in D92 were those of Music alone.

`test_music` failed a second time, waiting for its 900 Hz song, again right after a build. It then passed 33 of 33 times: alone, eight at once, and after fresh builds. The cause is not known. The test now prints what it heard and keeps a picture when it fails.

### D96. Writing on a PDF
Reader has a pen: with a finger one writes, marks, types and erases on the pages of a PDF, and two fingers move them. It is for worksheets: from Canvas into Downloads, filled in, and handed in as a PDF.

- **The original is never changed.** The writing is kept in `~/.local/share/elios/marks`, under a hash of the PDF's size, first and last 256 KB. So it is found again when the file is moved or renamed, and can still be changed after a PDF was made. If the PDF itself changes, its writing no longer belongs to it (it stays on the disk, unseen).
- **"Save as PDF" makes a new file beside it**, "NAME (written).pdf", with the writing in the contents of the pages. Annotations, PDF's own way for this, were rejected: some viewers don't show or don't print them, and what a school's website does is not known to us.
- A new helper, `stamp`, does it with libqpdf in the same sandbox as the others: document as open file 3, writing through its input, result through its output. libqpdf keeps everything else in the file as it is. Poppler can only add annotations; printing the pages anew would lose their text.
- `qpdf --overlay` does nearly the same, but a page that saves states and never restores them would move the writing. `stamp` counts and restores them. The fields of forms are made part of the page first, or they would hide what is written over them; they can't be filled in after that.
- Not for books, Word files and the like, whose pages change with the size of the text, nor for PDFs that need a password.

**Tested on the PC:** by touch: line, undo, redo, eraser, text, moving with two fingers, the new PDF, the renamed original. `stamp` alone: pages that are turned by 90, 180 and 270 degrees, cropped off the center, covered by a field, and left with open states; each has the writing within a hundredth of its place. 200 damaged files end no other way than with an error or a PDF.
Drawn by PDFium, the engine in Chrome, the writing is in the same places on all of these pages.
**Not tested:** how fast the line follows a finger on the iPad; Canvas's own viewer.

### D97. Two apps beside each other
Section 6 of PROJECT.md asks for window management. So far one app had the whole screen, always. For school the case is Canvas and Notes, or a lecture and Notes. Now two can share it: a button on each card of the overview puts that app beside the one used before it (on the right; upright, below).

- **Two, not more, and no loose windows.** Half of this screen is 505 points wide, as much as a large phone. The space between the two is 14 points and can be moved: 38, 50 or 62%. While the finger moves it only the line goes along, and the apps draw themselves anew when it lets go: with every step it would be two apps drawn by the processor. Pushed to an edge, the other app has the screen alone.
- **They come and go together**: home, the overview and Cmd+Tab treat them as before, and showing one brings the other. A third app covers both, and they are still a pair afterwards. If one closes, the other gets the screen.
- **The keyboard goes to the app that is touched**, and Back from an edge to the app at that edge. The on-screen keyboard shortens both.
- **Full screen, for one of two, is all of its own part.** Videos always asks for the full screen and would have covered the notes. Who wants all of it pushes the other one away.
- Apps have to tell "has the keyboard" from "is seen": Videos, Clock, Calendar, System Monitor and Music asked only for the first, and a film would have paused with the first word written beside it. The new `Shown` tells the second from what the compositor says. It also says that apps behind the lock screen aren't seen, so a film still pauses there.
- In narrow windows the tools of Sketch and Reader, the bar of Files and the meters used to overlap or leave the window; they now use two lines or less text.
- Rejected: dragging an app from the dock, as on iPadOS: a long gesture to find and to get right without a real screen to try it on.

**Tested on the PC:** parts, touch, moving and pushing away the line, upright, a third app, one that is killed in front and in the background, Back at both edges, a film that goes on beside another app and pauses behind the lock; and pictures of nine apps at both narrow widths.
**Not tested:** on the iPad. Two apps that draw at the same time, such as a video beside a page that is moved, share one processor.

`test_reader` failed once in the full run after this ("no page after the crash"). It looked at a single pixel after the list had glided to a stop, and now and then that is a line of text or the gap between two pages: in 36 runs all pages were there, with one to three such places in each column of 45. It now looks at the whole column.

### D98. The browser finds words and saves pages as PDFs; its menu is reachable in Canvas
- **Find in a page** and **Save as PDF** (into Downloads, where a tap on the message opens it in Reader, to write on or to read without Wi-Fi). The paper is Letter or A4 by the time zone, as in Notes, with a margin of 14 mm unless the page has its own. A "Print" button of a page leads to the same, but only after a question: any site can call it, and would fill the storage.
- The title of a page is not trusted as a file name: separators and control characters go, its length is limited, and nothing is overwritten.
- **Found while doing it: Canvas and YouTube had no menu at all.** On their own pages these apps show no bar, and the button for size, dark pages and "Another school" is in the bar. Now a finger held on an empty place opens it, in the browser as well. A line says so once.
- A second message in the corner took the place of the first, but not a time of its own: it was gone after what was left of the first one's 5 seconds. Fixed.
- Downloads are reported when a browser is one of the two apps on the screen, not only when it has the keyboard.

**A fault of D97, found by the virtual iPads on an overloaded PC:** films paused by themselves. `Shown` asks Qt whether a window is exposed, and Qt also says no when the compositor doesn't answer for a tenth of a second. On the iPad that would have been often. EliOS apps now switch this guess off (`QT_WAYLAND_FRAME_CALLBACK_TIMEOUT=-1`), since our compositor tells them when they are hidden.
A test stops the compositor twice for 0.7 seconds; the film has to go on. It fails without the change.

**Tested on the PC:** by touch, with pages from this machine; the hint with a real https page. A PDF of a page is read by our own helper.
**Not tested:** Canvas after a login; how long a long page takes on the iPad.

### D99. Videos: choice of the sound track
- Films with several tracks of sound (languages, a commentary) get a button with the one that is heard; a tap goes to the next. The choice is remembered by name and used in the next film that has it.
- The new decoder is made before the old one goes, and the film goes on from the same place through the way that seeking already takes. So there is no second way in which the threads have to agree.
- Two tracks with one name get a number.

**Tested on the PC:** three tracks with a tone each, AAC and Opus; nine taps in half a second; a choice during a pause; the next start.
**Also:** a binding loop in the browser's new hint (D98) and a test of the headphones that waited for something already true are repaired.

### D100. The clock never goes back
Found through a picture of a virtual iPad whose status bar and note showed different times.

- **At every start, EliOS would have set the iPad's clock back** to when it was last switched off. OpenRC's `swclock` does that without looking, for machines without a clock of their own. Orchard reports that the kernel sets the right time from the clock of this family of iPads (seen by them on others, not on ours). Until the internet corrects it, alarms and appointments would have been wrong, and secure websites could fail.
  Our own `elios-clock` only sets it forward, if it is behind the time it kept or the day the system was made.
- When the clock is set, the shell learns it at once from the kernel (`timerfd`, cancel on set): the status bar follows, and a running timer goes by the time that passes, not by the clock. It took up to a minute, and a timer could have rung at once.
- **Tested on the virtual iPad** (`clock_is_set`): a right clock stays, one that is behind is corrected; status bar and timer after a jump of 20 minutes. **Not tested:** the clock of a real iPad.

### D101. Benchmarks, and what they led to
- **`tools/bench`** measures what PROJECT.md section 8 asks for, on the iPad itself over the cable, and installs nothing: time to the first picture, start and memory of each app, processor, drawing, storage, battery. [docs/benchmarks.md](docs/benchmarks.md) keeps the results. The virtual iPad's times compare versions only; its processor is emulated.
- **No program of EliOS loads the GPU's libraries any more.** Qt and wlroots are linked to them, and Mesa brings a compiler of 190 MB: 3 MB of memory for each program and 31 MB to read. `nogpu/` builds libraries with the same names and nothing in them, which our programs name themselves, before Qt can ask. Other ways don't work: Qt's own search path comes before ours, and `QT_WAYLAND_DISABLE_HW_INTEGRATION` alone changes nothing.
  The browser and other people's apps keep the real ones. `LD_LIBRARY_PATH=/usr/lib` brings them back for trying the GPU.
- **Windows are told only what is new.** wlroots sends a window its size and state each time, new or not, and an app answers by painting all of its 12 MB. So every app painted itself again whenever a panel opened, and four times at its start. Now twice; the second one is Qt's own.
- **Lists stand still.** Qt's `ListView` lets a highlight grow that we don't show: Files, Monitor and Get Apps painted 60 pictures a second for their first 2.5 seconds.
- **Clock and Calendar make their forms when they are opened.** The wheels with numbers make them when they are first seen.
- **Result on the virtual iPad**, before and after: an app 60 to 100 MB, now 41 to 68; compositor 40, now 18; shell 108, now 87; start of Clock 2.3 s, now 1.2; Calendar 2.5, now 1.5; the others 5 to 30% less.
- **Two web engines at once** (as Canvas beside YouTube) in 965 MB, measured with pages of our own: 370 MB stayed free, 200 MB of swap in use, nothing was ended, the video kept its time.
- A test (`test_apps_paint_no_more_than_needed`) counts the pictures and looks for the libraries.
- **Not tested on a real iPad.** Not done: musl's memory allocator takes about a tenth of a start; another one would cost memory.

### D102. The browser, too, without the GPU's libraries
Its engine draws on the processor already and WebGL is off, yet each of its processes loaded Mesa and LLVM. Now `elios-web` takes the stand-ins (D101) and hands them on to the engine's processes by `LD_LIBRARY_PATH`: 337 MB became 235 for one simple page on the PC. It starts no other programs, so nobody else inherits that. All browser tests pass as before.

### D103. Calculator for school
- **Functions, powers, roots, factorial, π and e**, degrees or radians, the last results above (a tap takes one). In a narrow window a button changes between numbers and functions.
- `200 + 10%` is 220, as on phones; it was 200.1. `−3²` is −9; `2^3^2` is 2^9; `1÷2π` is (1÷2)×π, as `2(3)` was before. Brackets may stay open at the end.
- **Fixed:** with a real keyboard the calculator took no keys at all.
- Clock and Calendar were changed on the same day (D101); a number wheel at 0 stood at its very end, found by a test.

### D104. Files over Wi-Fi
Files came onto the iPad only through websites or the cable. Files has a button for it now: it shows an address, a code and a QR code, and any phone or computer in the same network takes the chosen files or sends some with its browser. Nothing has to be installed there.

- **Only while the page is open**, and only with the code: 8 random characters, new each time; after 40 wrong ones it stops.
- **The server is our own** (`shell/exchange`, 270 lines), since Qt's web server isn't in the image and would bring much more. It runs in a sandbox that has the network, the offered files read-only, and an empty folder. Files itself moves what arrives to Downloads and gives it a clean, free name: whoever takes the server over can't touch what is there.
- What is broken off or doesn't fit is not kept. 300 MB stay free.
- **Not encrypted.** A browser would warn of a certificate that we make ourselves, and people would learn to ignore that. The page says so. For files that matter there are Canvas and other websites with https.
- It works over the USB cable as well, since that is a network, too.
- New in the image: `libqrencode`, 50 KB. An independent reader (OpenCV) reads the code from a screenshot.
- **Not tested:** a real phone, and Wi-Fi that keeps its devices apart, as many schools' networks do; there it can't work.

### D105. The browser remembers
- **What was open comes back.** Memory is short, so a browser that isn't seen is the first to be ended, and all of its pages were gone. Now it opens them again, and loads each only when it is looked at. Canvas and other sites as apps come back the same way when they were ended, and start at their beginning when they were closed.
- If one of the pages is the reason for the end, there is no third try: the browser counts until it has lived for 20 seconds.
- **Visited pages**: the last 300, on the browser's first page and as suggestions under the address line, those kept first. "Forget them" clears the list. Nothing of it leaves the iPad: there are no suggestions from a search engine. Addresses longer than 300 characters are not listed, since those often carry a key. Apps such as Canvas list nothing.
- What was typed into a page is lost with it, as before, and so is the place in it.

### D106. Common websites with one tap
- **Get Apps offers 21 websites** as apps, among them Google Docs, Classroom, Gmail, Microsoft 365, Khan Academy, Quizlet, Kahoot!, Desmos and WhatsApp. Another tap takes one away. Each was opened on the PC in our browser on 2026-12-26 and drew its page; **nobody logged in anywhere**.
- **Left out:** Discord answered with "no authorisation" in the test. Spotify's page opens, but its songs need copy protection, which our engine doesn't have (known, not tried).
- **Their icons carry letters of the name** ("GC", "Gma"): several equal ones couldn't be told apart. We copy no logos.
- **Fixed:** the first website that was ever added appeared on the home screen only after a restart, because its folder didn't exist yet and so wasn't watched. `test_a_website_as_an_app` now looks at the home screen, too.
- **Get Apps no longer jumps.** With the longer list Qt's `ListView` lost its place whenever an app was installed or removed, and hid an error half under the title. It is a plain column now, and an error stays in sight above it.

### D107. The search finds more than apps
On the home screen it now shows, below the apps: a sum (`12*7`), pages of Settings (also by other words: "wallpaper", "pin"), appointments of the next year, notes by their text, files by their name, and last the web.

- **No index.** A thread reads the disk 0.15 s after the last letter, and stops at the next one. An index would cost memory and battery all day for a tablet with few files. Limits: 30,000 files, notes up to 2 MB. Hidden folders are left out.
- **Nothing typed here leaves the iPad by itself.** "Search the web" is a line one has to tap or go to with the arrows; Return alone never opens it, even if nothing else was found.
- **An app that is open is told what to show**, instead of being started twice: the shell leaves the word in a file in the runtime folder, and the app takes it when it comes to the front. Apps in the sandbox don't see that folder. After a minute it no longer counts.
- Return that comes before the disk has answered waits for the answer. Found by the test on a busy PC, where it did nothing.
- The names of the pages of Settings are in one table now, for Settings and the search.
- Checked by touch and keys on the PC (`test_search_finds_more_than_apps`) and in the unit tests. **Not measured on the iPad:** how long a search takes there.

### D108. A video's sound goes on, and can be paused from outside
What a page plays went on behind the home screen already, but nothing outside its app could stop it, and with the screen off the iPad would have gone to sleep in the middle of a lecture: only Music counted as playing.

- **Browser, YouTube, Canvas and all websites as apps now count, too**: title and Pause/Play in the control center and on the lock screen, the headphones' button, silence during an alarm, and no sleep while something is heard.
- **One at a time.** Whoever begins to play pauses the others, as on phones: YouTube silences Music, and the other way round.
- **How:** the sandbox gives a browser no session bus, and that stays so. It already listens in its own folder for addresses; there the shell asks what is heard. The folder belongs to the app, so the shell follows no links on the way,
  takes titles of 200 characters at most, and never gives it more than the words Play and Pause.
- A page counts after three seconds of sound, so that no chime of a website stops the music. Paused, it stays in the control center for ten minutes.
- Heard in the background, a browser is no longer the first to be ended when memory is short (300 instead of 800, as Music).
- Tried with the real YouTube on the PC: its sound goes on behind the home screen, stops and goes on again. Test: `test_sound_of_a_page_is_steered_from_outside`, with sound in a page within the page, as courses have it.
- **Not tested:** headphones' buttons with a website, and how long the battery lasts.

### D109. The headphones' volume travels on a channel of its own, and that may be missing
`headphones` on the virtual iPad failed now and then, first taken for the PC's load. Repeated on purpose: 2 of 8 failed beside other tests, 2 of 8 with nothing else running, none of 4 under full load. Two faults, both of which fit one cause:

- After a crash of the sound server the slider moved without effect (BlueZ: "Unable to set volume: Socket not connected"; its channel for the volume was not connected).
- From the start, the sound server made the sound quiet itself (level 0.0221 = 0.3451 × 0.4³) instead of telling the headphones: 1 of 8, and once in the release's rehearsal. The harmless side, but the headphones' own volume then counts on top.

BlueZ and the headphones both open that channel; when both do so at the same moment, neither may succeed [assumed, not seen].

- The shell now watches the channel (`MediaControl1`) and asks for it after 4 s, twice at most.
- **No sound goes to the headphones until the channel is there or was asked for in vain** (12 s). If it came while music plays, they could announce their own full volume and be loud for a moment.
- After it: 8 of 8, each time also with the channel closed on purpose; the shell brought it back.
- In the test both ends share one Bluetooth service, so real headphones may never have done this.

### D110. Study cards from a note
Lines like "mitosis – division of a cell" (also with "=", ": " or a tab, as copied from a table) are cards. As soon as a note has two, a button in Notes lays them on the table: think, turn the card, "Not yet" or "I knew it".

- What wasn't known comes back after three others, until it is; at the end those can be repeated alone. Meaning first or word first.
- **No app of its own, no files of its own, no plan of days:** the note stays the only place, and can be written on a PC or come from Canvas. Whoever wants more has Quizlet in Get Apps.
- With a keyboard: Space turns the card, then 1 or 2, or the arrows.

### D111. "Over Wi-Fi" where the file is
The button was only in Files, so sending a photo or the essay just made meant finding it there again. Pictures has it beside the trash can, Reader below the contents and after "Saved as a new PDF", Notes after "Saved in Downloads".

- One dialog for all (`shell/apps/OverWifi.qml`), with the same server, code and sandbox as before (D104). It ends with the page.
- Reader's bar is full, so there it isn't in the bar.

### D112. A backup of one's own things
There was none, and installing EliOS anew loses every note. Settings, Storage: "Back up" writes `EliOS backup 2026-12-26.zip` into Downloads; "Put back" takes one from there.

- **An ordinary zip:** `Documents` (with the notes and the calendar) and `Pictures` as they are, so any computer can read it without EliOS. The folder `EliOS` in it holds the settings, places in books, writing on PDFs, learned words, followed calendars and websites.
- **Not in it:** logins of websites, passwords of Wi-Fis, the PIN; music and videos (large, and they came from a computer).
- **Putting back replaces nothing.** A file with other contents goes beside with a number; a setting counts only where the user has changed nothing yet. Doing it twice changes nothing more.
- **A backup can come from anywhere,** so it is unpacked in the sandbox, links are dropped, and no file of its folder `EliOS` goes to its place as it is: every value is read, checked and written anew. The tools for developers, and apps that see all files, must be allowed again.
- Not encrypted; the page says so. A password that is forgotten would lose what the backup is for.

### D113. Pictures become one PDF
Photos of written work reach the iPad over Wi-Fi (D104), and Canvas mostly wants one PDF. Files makes it: hold a picture, tap the others in the order of the pages, "PDF".

- A page each, upright or across as the picture is, on Letter or A4 like the notes, at 200 dots an inch: small writing stays readable. Two noisy test photos of 7.1 and 3.8 MB became pages of 1.2 and 1.7 MB (measured on the PC).
- Pictures are decoded in their sandbox as everywhere; the PDF is written beside the first one.
- **A picture that can't be read ends it,** with its name in the message. A page missing in something handed in must not go unnoticed.
- No cutting to size and no straightening: that would need a camera's view of the page, and phones do it already.

### D114. The search converts measures
"5 mi in km", "72 F in C", "1/2 cup in ml", "5'11\" in cm": length, weight, volume, area, speed, time, temperature, energy, pressure, power, data, angles. Only when the unit it is wanted in is typed, so nothing else is taken for one. Worked out on the iPad; money isn't in it, since rates would have to come from somewhere.

- Cups, gallons and tons are those of the United States, like the paper sizes there (letter.h).
- **Fault found and fixed: "1,000 + 500" gave 501.** Every comma was a decimal sign. Now commas before groups of three digits part thousands; "1,5" is still 1.5. ("1,000" as one with three decimals can't be written any more; that is how the interface's language reads it.)

### D115. A dictionary that needs no network
An app, Dictionary, and a row in the search: a single word that is known, or "define ...", "meaning of ...", "what does ... mean". English only, like the interface. Each meaning has a button that writes "word – meaning" into the note "Words", where it is a study card (D110).

- **WordNet 3.1** (Princeton), because its license allows use, change and distribution with the notice, which lies beside it and is named under each word. Wiktionary has more, but needs its own parser and share-alike. WordNet has no articles, pronouns or prepositions ("the", "with"), and no pronunciation.
- `tools/meanings` makes one sorted text file of it: 151,550 lines, 22.1 MB, at most 6 meanings for each kind of word. It is kept uncompressed on the root image so that it can be mapped and searched by halving: 0.003 ms a word on the PC with the file in memory (measured); nothing is loaded at the start. With zstd -19 the file is far smaller, which is what counts for an update package.
- "mice" finds "mouse" through WordNet's list of exceptions, "worries" finds "worry" by its rules. "studied" is a word of its own there and shows only that.
- In the search the meaning stands after apps, settings, appointments, notes and files. Return waits for the disk before it opens the dictionary, or a note that comes later would lose to it.
- Tested on the PC: every line of the file is in order and has the right key; every 97th is found by its key; the app by touch and keys. Not on the iPad: how long the first look takes from its flash.

### D116. Look up a word where it is read
Reader: hold a word on a PDF, a book, or a Word or PowerPoint file. Notes, Text and every field: "Look up" in the menu of a selection. Browser (so Canvas, too): hold a word, "...", Look up. The meaning lies on top of the app; "Done", Back or Esc closes it. It can be kept as a study card, except in the Browser, whose sandbox has no notes.

- The helper in Reader's sandbox answers with up to three things to look up, best first: the word with the next one ("carbon dioxide"), or joined over a hyphen at the end of a line, and the word alone. Punctuation between two words parts them.
- "Look up" is only offered for what the dictionary has. In Reader the finger can't know before, so there an unknown word gets an answer that says so.
- In the Browser the engine's own small menu comes first, and "..." leads to ours. Replacing it would save one tap, but its handles belong to it.
- **Fault found and fixed (Notes):** a note that lay open in Notes was not read again when another app had written into it, so the next letter typed there would have undone that. A card from Dictionary would have been lost. Now it is read again when Notes comes to the front, and the cursor stays.
- **Fault found and fixed (D113):** "Make a PDF" was offered for every file whose type begins with "image/", such as DjVu. Now only for those that Pictures opens.
- Tested on the PC: `test_look_up_a_word`, `test_dictionary`, `test_looking_up_a_word_of_a_page`.

### D117. Notes marks misspelled words
A line under each English word that is in neither the keyboard's word list (40,000 words with all their forms) nor the dictionary (D115). Hold it: up to three others, "It's right", and "..." for the usual menu. Settings, Keyboard, "Mark misspelled words" turns it off; it is off by itself when the word suggestions are set to another language.

- No new list and no hunspell: the two that are there caught all 13 common mistakes that were tried, and of 14 right words, some from biology, they missed one ("endoplasmic").
- A rare word's form counts if the dictionary has its base ("catabolized"). A common word's form must stand in the list, so "childs" and "runned" are wrong.
- Not marked: the word that is being written, names inside a sentence, anything with digits or signs (addresses, file names), capitals such as "DNA". A line of four or more words of which more than half are unknown is taken for another language.
- "It's right" is kept in `~/.local/share/elios/spelling` and goes into the backup. The words that the keyboard learns by itself don't count, or a mistake made twice would be right.
- 0.5 ms for 1,100 words on the PC (measured); above 300,000 characters a note isn't checked. The file is never changed by it.
- It checks words, not sentences: "their" for "there" stays unnoticed.
- Tested on the PC: unit checks and `test_misspelled_words`.

### D118. Published on GitHub, with what an installation needs
The owner had the project uploaded to the public repository `elilew4509/EliOS` on 2026-12-26 and asked for everything that an installation needs.

- In the repository: all sources with their history, `LICENSE` (GPL version 2; the sources say "or later"), and `docs/install.md`, the way from the box to the home screen.
- **The system image is not in Git** but belongs into a release: 318 MB, and Git on GitHub takes files up to 100 MB. `tools/publish` gathers the files under the names that the installer looks for, checks them against the manifest, and adds `PACKAGES.tsv`: every Alpine package with version, license and the commit of its recipe, because the image holds GPL and LGPL programs whose source code must be findable.
- **Apple's firmware, the kernel and the boot loader are not in it.** Orchard's installer fetches them from Apple and Orchard; Apple's may not be passed on.
- Not published: the signing key, `.work/`, `out/`, the tags of the earlier looks.
- Looked through before (history and image): no private keys, passwords, saved networks, or names and paths of the PC. Accounts in the image are locked.
- The release is the one built from `4423d77` (`root.blocks.zst` 04cba0d0...). Its rehearsal on the virtual iPad passed (`tools/test release`), the image equals its archive file by file (`tools/unpacked`), and the newest installer, Orchard tools 0.4.57, reads and plans it. **Still never run on a real iPad.**

### D119. The first start on the iPad is tried from this PC
The owner has the iPad now and chose this PC (AMD) over looking for an Intel one first. Nobody has reported a result from an AMD computer, but the test start writes nothing to the iPad's storage, so trying costs little.

- Orchard's command line 0.4.57 is installed on the PC, in `~/.local/bin`, without its window: the guides use the commands. This is the version that read and planned the release (D118).
- `orchard doctor` lacks one thing: the rule that gives it access to the iPad over USB (`orchard setup usb`). It also advises stopping fwupd and ModemManager.
- Nothing has been done with the iPad yet.

### D120. The owner's iPad is the cellular model
It is an iPad Air Wi-Fi + Cellular: A1475 (sales number MF529LL/B, Orchard's board J72, iPad4,2) with iOS 12.5.8, read by the owner in Settings on 2026-12-26. PROJECT.md, the guides and the rehearsals assume the Wi-Fi model A1474 (J71). We go on with it.

- Orchard lists J72 as supported, tested by five people; one start from Linux x86-64 is reported (mrg1988, 2026-12-05). Wi-Fi was missing at the first start on one J72 (orchard#643). Mobile data doesn't work.
- Searched: no code of EliOS names the board. Only `tests/test_install.py` and `tests/orchard_installer` do, with J71's device tree. **So the installation was never rehearsed with J72's.** Orchard chooses device tree and firmware by the connected iPad.
- Apple signs iOS 12.5.8 for iPad4,2 (ipsw.me, 2026-12-26).
- The guides stay as they are until EliOS has started on it.

### D121. First try to start the iPad from the AMD PC: failed at the exploit
2026-12-26, runs of 13:22 and 13:25 (the second one is described here), `orchard run examples/hardware-check --device j72 --wait 180`, orchard 0.4.57, A1475 with iOS 12.5.8, Ubuntu 26.04.1, Ryzen 5 5600G, port on the processor's own USB controller (07:00.4), no hub seen by the PC. Nothing was written to the iPad.

- DFU mode: entered and stable. Then the ibss route: gaster's stage SETUP didn't get through in 33,500 attempts, and Orchard stopped it after 120 s. The iPad was still in DFU mode.
- **Corrects the hardware assessment ("nobody has reported a result from an AMD computer"):** OrchardLinux/orchard#412 is the same model on an AMD X670 PC, with the same failure at SETUP (closed without a solution); orchard#990 is an iPad 7 that never got past checkm8 on an AMD A620 desktop.
- A contributor in #990: on a Ryzen desktop the exploit got through 0 of 6 times with an idle computer and 7 of 7 with the other cores busy (`--busy-cpu`). An iPhone 5s, also an A7, started from Linux with `--checkra1n --busy-cpu` (#618).
- Next, in this order: that pair; a port on another USB controller; a USB 2.0 hub; an Intel computer.

### D122. Linux started on the iPad from the AMD PC
2026-12-26, 13:34, `orchard run examples/hardware-check --device j72 --wait 180 --checkra1n --busy-cpu`, from memory only. The first try with these two options worked, without a replug: 40 s from DFU mode to Linux. **So every start from this PC is to use `--checkra1n --busy-cpu`** until a series of starts says otherwise; one success is not a rate.

Orchard's hardware check on the A1475 (32 GB, kernel 7.4.0-orchard-apple-4k), tested on iPad, with Orchard's system and not with EliOS:

- Passed: storage (1 GiB read in 3 s, everything read-only), Bluetooth controller, accelerometer, gyroscope, battery gauge, display, backlight.
- Wi-Fi: the check says FAIL because it doesn't start the A7's radio. Started with Orchard's `a7-wifi-start`, the one that `elios-wifi` calls, it came up at once and saw 36 networks. Joining one is untested.
- GPU: no driver, as expected; EliOS draws with the processor.
- On the PC's port the battery discharges (0.23 A at 58%, with the port's limit of 500 mA). Charge it from a wall charger before the installation.
- Not tested yet: touch, buttons, sound; iOS after the test start.

### D123. EliOS runs on the iPad from a file on the PC first, before anything is installed
After the test start the owner reports: `hardware-check touch` passed, iOS starts normally, 20 GB free (32 GB iPad).

- Orchard can install into a disk file on the computer and serve it to the iPad over the cable (`orchard install ... --disk`, then `orchard launch --disk`; its docs/live-root.md). The iPad's storage and iOS stay as they are. So the first start of EliOS, and most of device-day.md section 4, need no change to the iPad. This comes before section 3.
- Command: `orchard install out/publish/index.toml --disk --ssh --boot checkra1n --busy-cpu --device j72`. Not yet run with EliOS.
- Not to be used that way: sleep (the USB link stops, and with it the disk). Turning off may hang: OpenRC's `killprocs` can end the program that carries the disk before the root is read-only. ext4's journal covers that. Speed over USB 2 says nothing about the internal storage.
- For the real installation later: Orchard now shrinks iOS on the A7 from Apple's restore system, through checkra1n and Pongo (tools#414, default since 0.4.53). Its author tested one J71 from a Mac; J72 and a Linux computer are named there as untested.

### D124. The start from this PC gets through one time in four; the start and the installation are now separate steps
2026-12-26, all with `--checkra1n --busy-cpu` and the same Pongo: 13:34 worked; 14:16, 14:25 and 14:33 failed. The exploit succeeded each time ("Checkmate!"), then PongoOS never appeared on USB and iOS started about 40 s later. In the good run it appeared after 9 s. A replug on a cue 14 s after "Booting PongoOS" (orchard#190) changed nothing in one try.

- `orchard run --bare` brings the iPad to m1n1; the installer takes a device that waits there without another DFU round (tools 0.4.31). So a failed start costs no password and no waiting.
- iOS can't be reached from the PC (usbmuxd: lockdown error -8, every time), so the installer doesn't recognize the iPad while iOS runs. From DFU mode it does, with `--device j72 --ios 12.5.8`.
- Next: DFU mode from recovery mode instead of from running iOS. Orchard's tools 0.4.41 name this for an iPhone 8, and the J71 reports used it (tools#33).

### D125. Next: the ibss route with a busy processor
2026-12-28. Two days ago ibss was tried only with an idle processor (D121), and `--busy-cpu` only with checkra1n (D124), never both together. orchard#660 reports success on an iPad Air (J71, Intel PC, Linux) with tools 0.4.65, "keep CPU busy" and the default route.

- Orchard's command line is updated from 0.4.57 to 0.4.66; the old one is kept as `.work/device-day/orchard-0.4.57`. The installation was read and planned with 0.4.57 only (D118).
- The host setting that made ibss work on another J72 (orchard#934, `old_scheme_first`) is in Orchard's USB rule, for the iPad's port only, and that rule is installed here.
- `.work/device-day/start.py` waits for DFU mode, starts m1n1 from memory and shows pop-ups.

**Result, 2026-12-28, 19:22:** worked on the first try, `orchard run --bare --device j72 --ibss --busy-cpu`, DFU mode from running iOS, no replug, 19 s from DFU mode to m1n1. One of one; from now on the default for this PC.

### D126. EliOS runs on the real iPad
2026-12-28, 19:26, the first time ever: release from `4423d77`, on the A1475 (J72), from a disk file on the PC (`orchard install ... --disk --ssh --busy-cpu --ios 12.5.8`, with the iPad waiting in m1n1). Installed in 47.5 s; iOS and the iPad's storage untouched. Kernel package 20261229.0058, newer than the one of the rehearsals (0.4.5).

Read over the cable, tested on iPad:
- Compositor, shell and sandboxed apps run. Memory right after the start: 103 MB used, 731 MB available, no swap in use (measured, `free -m`).
- Wi-Fi: radio up, a network joined, address received. Clock: set from the iPad's own clock, right. Speakers: card found, switched on, `Speaker` at 167 of 198 (limit 192). Battery: 96 %.
- Not checked yet: everything that needs eyes and fingers (device-day.md, section 4). Speed of the storage says nothing here: it is a file behind USB 2.

Faults found:
- `rc-status` shows `elios-wifi` and `elios-sound` as "crashed" though both did their work: they end after it, and OpenRC takes that for a crash. Cosmetic.
- `Home.qml:112`: the picture `glyph/tile-blank` can't be made. Seen once, effect unknown.
- The full report is in `.work/device-day/report-2026-12-28-first-start.txt` (not for publishing: it names the network's addresses).

### D127. First day on the iPad: upside down, and Wi-Fi without websites
2026-12-28, both reported by the user from the A1475.

- **Portrait was upside down.** The sensor's y axis points the other way than assumed: with the Home button at the bottom Orchard's J72 data has y = -66121. `Device::transformFor` had it
  the wrong way round; landscape was right. The pretend iPad's sensor had the same mistake, so no test could see it; it has the measured signs now. **To be confirmed on the iPad by hand.**
- **No website loaded, though Wi-Fi was connected.** `tools/image.py` made an empty `/etc/resolv.conf`; openresolv writes only into a file whose first line is its own mark, and refused, so there
  were no names. The image's file has that line now. An iPad with the old image is put right when the screen's service starts (`init.d/elios`). The virtual iPad hid it: `tools/vm` writes the file itself.
  New: `names` in `tests/test_vm.py`. **Tested on iPad:** after the update names are found and https://example.com loads.
- **The files for release v0.1.0 (`out/publish`, 2026-12-26) have both faults.** They should not be published; a new release is to be made.
- Settings, Appearance, Home screen "Plain" asked for a picture that doesn't exist (`tile-blank`, D126). Harmless; fixed.

### D128. The lock screen slides away
The user's wish: a swipe as on iOS. The lock screen follows the finger, the app or home screen shows below it, and it slides up the rest of the way or falls back.

- **The compositor moves it**, the shell draws nothing meanwhile (`lift` in the protocol; `compositor/lock.c`). It is still locked until it is gone. With a PIN it can't be lifted, and slides away only after the right one.
  A PIN set while it is lifted brings it down. Locking while it slides locks. `test_a_cover_is_no_way_around_a_pin` covers these.
- From the bottom edge the compositor follows the finger itself. A finger that rests no longer opens the screen; letting go does.
- 100 points open it, or 50 with a quick flick.
- **Tested on iPad** (landscape, over the control socket, not by finger): the slide of 260 ms has 12 to 15 pictures, at most 27 ms each.

### D129. A river on the home screen
The user's wish. `Pond` with a course: from the right above the clock, down on its left, between it and the apps, down on their right, away below them. Fish of half the size swim down it, one behind the
other; a touch makes them dart off. Settings, Appearance, "River on the home screen"; on by default.

- It stands still behind apps, panels, the lock screen, while searching, turning pages or moving an app, and in the dark.
- **Cost, measured on the iPad**, percent of one core: compositor 5 to 9, shell 17 to 21, in both orientations (the pond of the lock screen: 12 and 39). At first the compositor took 25: opaque things above the water cut the
  changed area into more than 20 pieces, and then all is drawn. So the clock, search field and dock have an opacity of 0.996 here too (D64). Battery life with it: not measured.
- Found by the way: upside down, pixman needed 22 ms for a whole screen on the PC. `compositor/turn.c` now also copies upright and upside-down pictures itself, 60,000 random pictures equal to pixman's.
- **Fault of the first version, on the iPad for half an hour:** the river's bed was laid anew with every step of the layout, so opening the search cost 0.5 s of the PC's processor, and on the virtual iPad the shell
  didn't answer for many seconds. Only the tests there showed it (`bluetooth_keyboard`, `app_limits`). Now it is laid once before the next picture, only while it is seen, and with a fraction of the distances:
  0.05 to 0.08 s with everything else. `test_river_on_the_home_screen` measures it. Turning the iPad costs the shell about 0.6 s of processor time in all (measured on the iPad).
- Two tests on the virtual iPad took a bright or dark spot for an open app; fish and water pass there now. They wait for the app's title line instead.
- Tests of the final version: all suites on the PC, and every test on the virtual iPad (`app_limits` once ran out of its 60 s while the PC was building; it has 150 s now, and passed 5 times of 5 since).
  Four tests were made independent of the PC's load, of the fish, and of the tests that run beside them.

### D130. No river on the home screen
The user, 2026-12-28, after having seen it: remove it. D129's river, its setting and its test are gone; `Pond`, `Home.qml` and the settings are as before it. A leftover `homeRiver` in a settings file does nothing.
What came of it stays: the copying of upright pictures in `turn.c`, and the tests made firmer.
The home screen costs the iPad about 1 % of one core again (measured there).

### D131. The fish of the lock screen are koi
Asked for by the user. The old ones were meant as koi, but in one color nobody could see it. Koi are known by their colors, so these have their own, whatever the phosphor's color: Kohaku (white and red), Sanke (black spots
besides), Showa (more black), Tancho (a red disc on the head) and Ogon (gold), mixed in one pond; wider fins, a longer tail, and barbels beside the mouth. Still characters only (D68 stays). Water, leaves and text keep the
phosphor's color, and what is behind something to read is faint as before.
Cost on the iPad: compositor 12 to 13 %, shell 42 to 44 % of one core while the lock screen is lit (before: 12 and 39).

### D132. An app follows the finger off the screen
The user wants to leave an app by swiping up from the lower edge, as on iOS. The gesture existed, but nothing moved with the finger, and it only counted within 14 points of the edge and after 56 points of way.
- The app (or both of two, and the on-screen keyboard) now goes up with the finger, with a line below it and the home screen behind. Let go: it goes the rest of the way in 0.24 s, or falls back. Resting still opens the overview.
- It begins within 26 points of the edge, unless the on-screen keyboard is open (its lowest keys must answer at once); and a quick flick of 24 points is enough.
- From the moment of letting go the home screen counts; an app shown meanwhile is where it belongs. Only places change, no app draws anything: 12 pictures in 0.24 s on the iPad.
- One movement for the lock screen and the apps now: `compositor/slide.c`.
- Whether the first touch near the edge is felt early enough on the real screen: for the user to try.

### D133. Turning follows sooner
"The portrait orientation is correct but it rotates slow." The turning itself takes about 50 ms (measured on the iPad). Noticing it took up to 1.4 s: the tilt was read every 0.7 s, and two readings have to agree. Now it is
read every 0.15 s (1 ms each on the iPad), so about 0.3 s; and it turns at 37 degrees from upright instead of 32.
All suites pass on the PC. D127's directions in portrait: confirmed by the user on the iPad; so are YouTube and with it the Wi-Fi repair.
D130 to D133 together: every test on the virtual iPad passed too (`installed` was skipped: it needs an installed disk).

### D134. The koi in the theme's color, with white spots
The user, 2026-12-29, about D131: the fish in the theme's color, but keep the white spots. So the body, fins and barbels have the phosphor's color again, and only the spots (and eyes) are white: Kohaku, Sanke and Showa (dark
spots besides), Tancho (a white disc on the head). Ogon, which has no spots, is gone. Tested on the PC: all suites.

### D135. The fish have their own page in Settings
The user, 2026-12-29: bring back the fish as they were, and a section in Settings with size, color, speed, number and types. "As they were" is taken as D131, the koi in real koi colors; D134's look is now one of the choices.
- Settings, Fish (after Screen lock; the menu's rows are 46 points high instead of 50, so that all 14 fit): on or off; size 50 to 180 %; speed 25 to 250 %; number 1 to 12; color: real fish, like the theme (white spots stay
  white), or one's own; nine types: seven koi (`kohaku`, `sanke`, `showa`, `tancho`, `ogon`, and new `asagi` and `butterfly`), goldfish and minnows; shy of fingers; ripples; water lilies; reset. At least one type stays chosen.
- A piece of the pond on the page shows each change at once. Fish that swim stay where they are when something about them changes.
- The page Screen lock leads there instead of having the switch itself.
- On a lit screen ("Dark letters") white fish are gray, because white could not be seen there; D131 and D134 had missed that.
- Cost on the iPad, percent of one core: usual pond, shell 37 and compositor 9; all at the most (12 fish, 180 %, 250 %), shell 52 and compositor 12, still 8 pictures a second.
- New test `test_fish_settings`. All suites pass on the PC. On the iPad as 0.1.0_p202612290716.
- Every test on the virtual iPad passes with it; `headphones` first tapped the old place of a menu row, was corrected and repeated alone.

### D136. A fast restart: EliOS starts EliOS
The user, 2026-12-29: "try the fast restart and get sleep mode working". An iPad that starts by itself always starts iOS, so EliOS needed a computer and DFU mode after each restart. Now "Restart" loads the next Linux from the running one and
jumps into it (kexec); the iPad's own start never gets its turn.
- **Tested on iPad** (J72, kernel 20261229.0058): 5 of 5, one after the other, each back on the home screen after 13 to 14 s; Wi-Fi has its address after about 15 s. Both cores, touchscreen, display, Wi-Fi, Bluetooth, speakers,
  sensors, cameras and the iPad's own storage are found again. Orchard had this only on the iPad 5, and not merged; the kernel's drivers for the A7 already stop as they have to.
- `libexec/elios/restart` prepares it from Orchard's boot entry; `helpers/kernel.c` loads and jumps; `init.d/elios-end` is the last step of the shutdown, with the root read-only. Wi-Fi's power driver is stopped first, or it would
  not find the radio as at a cold start.
- While the disk is a file on the computer, the next Linux takes over the program that serves it and the iPad's name on USB; the running `orchard` on the computer goes on by itself.
- **An older fault with it:** the shutdown killed that same program, and with it the disk (`conf.d/killprocs` spares it now). "Turn off" and "Start iOS" let the disk go properly, so that `orchard` ends. These two: not yet tested on the iPad.
- The power menu has "Restart" (EliOS again) and "Start iOS". If a fast restart can't be prepared, everything goes on and a message says why.
- What stays: after "Turn off", an empty battery or a crash of the kernel, a computer is needed. The internal installation should work the same way (its storage is found again), but that is untested.
- Not done: Orchard's notes also speak of a GPU handover; EliOS doesn't use the GPU, its module is unloaded.

### D137. Sleep: what was wrong, and how it is tested
- After "Sleep" the screen still counted as lit, so waking the iPad with the Power button would have switched it off again. Now the screen goes dark first; the button that wakes it lights it.
- The cable wakes the iPad when it comes or goes (this model's charger does that). It then stayed awake in the dark. Now it goes back to sleep: after 30 s if it was sent to sleep, else after the chosen delay.
- `tools/sleep-test` goes in steps that come back by themselves (the kernel's `pm_test`), so a fault shows before a whole sleep. **Tested on iPad:** freezer, devices, platform, also after a fast restart. The disk on the
  computer goes away for those seconds and comes back, no request is lost; Wi-Fi reconnects. The step `core` does not exist for this kind of sleep.
- The clock chip's driver can't wake the iPad at a time, so alarms still keep it awake (D14).
- **Tested on iPad** by the user, 2026-12-29: "the sleep and reset both work" (whole sleep from the power menu, and Restart there). So the iPad now sleeps by itself, 5 minutes after the screen went dark, unless changed in Settings,
  Display. This ends D14. How much battery a night takes is not measured.

### D138. EliOS goes onto the iPad's own storage; iOS keeps as little as it can
The user, 2026-12-29: "push this to main and then install on the ipad", then "i want as little for ios as possible, you can delete ios data in order to acheive this". This is the explicit approval that PROJECT.md (section 12) asks for, for:
shrinking iOS, erasing what the user has in it, and its system snapshot. It is not taken as approval to remove iOS itself.
- iOS is shrunk to the smallest size Orchard allows: what iOS uses and 2 GB more. The rest is EliOS's, about 18 of 32 GB (estimated). The user then decided, the same day: "skip the erase for now, 18 GB is enough". So what is in iOS
  is not erased. More later means: files saved, iOS erased, resized and EliOS installed again.
- iOS stays because it is the way back (it starts without a computer) and because PROJECT.md asks for it. Orchard could also remove it ("Use the whole iPad instead"): some 7 to 9 GB more (estimated), and then the iPad
  stops in recovery mode when it starts by itself, and only a restore with a Mac or Windows PC brings iOS back.
- The risk: Orchard's record of this way of shrinking on an iPad Air is one, from a Mac, none from Linux; it begins with the checkra1n route, which got through about one time in four on this PC (D124).
- The user's files in EliOS (from the disk file on the PC) are copied to `.work/device-day` and go back after the installation.
- The kernel package will be Orchard's newest, not the one that sleep and the fast restart were tested with: test both again afterwards.
- Rehearsal of the installation with the release of 2026-12-29, tested on PC (virtual iPad): everything passed but `rights`. That was the test's fault: it expected "no boot entry" from Restart, and an installed system has one. There the restart
  gets as far as loading the kernel, which the virtual iPad's kernel can't do, says so and the system runs on. Test corrected; it passes on a plain and on an installed disk.
- With the disk on the PC, `orchard install --disk` has ended by itself once the iPad was back in iOS (tested on iPad).

### D139. The PC's usbmuxd was stuck; it is restarted before the next try to install
2026-12-29. Two installation runs ended without a change to the iPad. From the logs of Orchard and of the PC's kernel:
- 10:16: the iPad was in DFU mode while Orchard still downloaded its parts, and left it after a minute, before the exploit began. The parts are in the cache now.
- 10:21: checkra1n's exploit failed at its first stage (`Failed issuing transaction abort`), the first time in six runs with a busy processor. After that the installer did nothing with the iPad's next DFU mode at 10:25.
- **Found:** `usbmuxd` on the PC, running since 2026-12-26 12:08, takes no connections (measured: queue 6 of 5, connect gives EAGAIN, 45 min of processor time). Every program that asks it for the iPad gets nothing. This is the likely cause of
  "iOS can't be reached from the PC (lockdown error -8)" in D124, which was taken for a property of this PC, and of the installer standing still. The resize talks to the iPad through the same service, so it could not have worked either.
- Next: the user restarts it (`sudo systemctl restart usbmuxd`), then a read-only test whether iOS answers, then the installation. fwupd is masked until the next restart of the PC, since it comes back by itself.
- **Result, 23:45:** after the restart iOS answers over the cable (three of three, version 12.5.8), and Orchard names the iPad while it runs iOS. D124's "iOS can't be reached from the PC" was the stuck service, no property of this PC. The old service didn't end
  when asked and was killed by systemd after 90 s.

### D140. EliOS is installed on the iPad's own storage
2026-12-29, 23:55, tested on iPad: `orchard install ... --split --ramdisk --ssh --busy-cpu --ios 12.5.8`, orchard 0.4.66, release of 2026-12-29 (0.1.0_p202612290851), kernel package 20261230.0306. From iOS, over recovery mode into DFU mode.
- Apple's restore system started through checkra1n and Pongo from this Linux PC, and the resize worked: for Orchard's records, a J72 and a Linux computer (its own notes name one J71 from a Mac).
- iOS used 5.4 GB. The system snapshot was removed; before that iOS could have given up 0.3 GB only. Resized in 1:11 min: iOS 8 GB, EliOS 24 GB (root 21.5 GB, 20.5 free). Written in 38.7 s.
- It runs from `asp0n1p3`; no program on the PC serves it any more. The user's 430 files from the disk-file system are back, except the sign-in key, which the new system has of its own.
- Orchard refused the sign-in at first: its `known_hosts` still had the key of the disk-file system. That line was removed by hand (copy in `.work/device-day`).
- Not checked yet: iOS starts, sleep and the fast restart by finger from the own storage, `orchard launch`, Wi-Fi (its password has to be typed again).

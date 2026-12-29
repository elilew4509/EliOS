# Architecture

EliOS is a root filesystem for Orchard Linux: Alpine Linux underneath, and our own compositor, shell
and apps on top. Orchard supplies the kernel, firmware, boot chain and installer.

## The six layers

| Layer (PROJECT.md section 4) | What does it | Ours? |
|---|---|---|
| 1. Tablet shell | `elios-shell`: home screen, dock, search, status bar, control center, notifications, overview (also puts two apps beside each other), power menu | yes, Qt Quick |
| 2. Application framework | `.desktop` files for launching; the compositor for app lifecycle; `EliOS.Ui` for the look | yes |
| 3. System services | OpenRC services in `system/overlay`; iwd, BlueZ, ALSA, udev, seatd | glue only |
| 4. Graphics and input | `elios-compositor` on wlroots; libinput | yes, C |
| 5. Kernel | Orchard's `linux-orchard-apple-4k`, updated as a package | no |
| 6. Boot and hardware | Orchard: checkm8, PongoOS, m1n1, device trees | no |

## How a session runs

    BusyBox init > OpenRC > elios service > supervise (root)
      > session (user "tablet"): session bus, elios-compositor
          > elios-shell: draws the interface, talks to iwd, BlueZ, sysfs, ALSA
              > every app

- **Apps survive the shell.** The compositor owns the apps' windows and starts the shell again if it
  crashes. The screen's light comes back on too if the shell had switched it off.
- **A session that cannot start gives way to a console** after five tries, with Orchard's touch keyboard
  and buttons. SSH over USB does not depend on the session.
- **The session has three privileges**, each a small helper in `/usr/libexec/elios` with fixed arguments: `power`
  (`poweroff`, `reboot`, `restart`, `suspend`, and trials of sleep), `pin` (check, set, clear) and `apps` (install or remove an app from the
  catalogue). `doas` is the only setuid program in the image.
- **The lock is the compositor's.** Locked, it shows and feeds only the lock screen, whatever happens to the shell.
- Compositor and shell talk over a small text socket: [compositor-protocol.md](compositor-protocol.md).

## Why these parts

**Alpine, not Arch or Debian.** Alpine's idle system is the smallest (musl, BusyBox, OpenRC), its packages
are split finely, and Orchard already supports it with a kernel package. Arch Linux ARM is what Orchard's
desktop uses, but rolls and brings systemd; Debian brings systemd and older Qt and wlroots. The price: programs
built only for glibc do not run directly, and Orchard tests its Alpine image mainly on the iPad 6.

**Our own compositor, not labwc, Phosh or Plasma Mobile.** One app fills the screen, edges belong to
gestures, and apps are ranked for the out-of-memory killer. Existing compositors are built around movable
windows or a phone. With wlroots doing the hard work, ours is about 3000 lines of C.

**Qt Quick with its software renderer.** It draws only what changed, needs no GPU, and one library serves
the shell and all apps. GTK 4 and a shell made of web pages were ruled out by judgement and size, not measured.

**One program for shell and apps** (`elios`, by its name `elios-settings`, `elios-files`, ...), so that all of
them share one copy of the code in memory.

**ALSA directly for the speakers, PipeWire only for Bluetooth headphones.** The speakers' safe limit sits in the
hardware mixer, so nothing may come between. While headphones are paired and Bluetooth is on, the shell runs PipeWire
and WirePlumber (`/usr/libexec/elios/headphones`, about 12 MB) in a sandbox of their own. While headphones are
connected it writes `~/.config/alsa/asoundrc`, which sends every app's default output to them.
Through the speakers only one app can play at a time.

## Where the everyday apps keep things

Plain files that other programs can read, so nothing is locked in:

| App | Place |
|---|---|
| Notes | `~/Documents/Notes`, one text file each; the first line is the title, `☐` and `☑` are the boxes. Word and PDF files made of them (`shell/src/paper.cpp`) go to `~/Downloads` |
| Calendar | `~/Documents/Calendar.ics` (iCalendar). What EliOS doesn't know in it is kept |
| Calendars that are followed | `~/.local/share/elios/calendars`, for the user alone: `list.json` (with the addresses, which are secrets), `state.json`, and what was fetched. `elios-calendar --update` fetches, a process of a few seconds; the shell starts it every three hours while the screen is on |
| Sketch | `~/Pictures/Sketches`, PNG |
| Clock | settings. The **shell** watches the time and rings (`shell/src/alarms.cpp`), so the app may be closed |

Music reads `~/Music` and `~/Downloads`; what the songs' tags say is kept in `~/.cache/elios/music.json`. Its decoders are
in `/usr/libexec/elios/sounds`, Pictures' in `/usr/libexec/elios/pictures`: helpers in a sandbox without network and files, which are handed
one open file at a time (`shell/src/helper.h`). It speaks MPRIS on the session bus: the shell shows and steers it from
there (control center, lock screen, buttons on headphones), pauses it for alarms, and does not sleep while it plays.

Files copies and packs with `cp` and `bsdtar`, and unpacks in a sandbox (`shell/src/filework.cpp`); what isn't finished is called `.elios-part`.
"Over Wi-Fi" (`shell/src/exchange.cpp`) starts a small web server, `/usr/libexec/elios/exchange`, in a sandbox with the network, the offered files to read, and an empty folder for what arrives; Files moves that to Downloads.
"Back up" in Settings (`shell/src/backup.cpp`) packs `~/Documents`, `~/Pictures` and a folder `EliOS` with JSON files of the settings and the like into one zip file.
"Put back" unpacks it in the same sandbox as any archive. The user's files are moved to their places, never over others; what is in the folder `EliOS` is read, checked and written anew.

Reader shows the PDFs, EPUBs, Word and PowerPoint files in `~/Documents` and `~/Downloads` and remembers the page in `~/.local/share/elios/reader.json`. The files
themselves are read by `/usr/libexec/elios/pages` in a sandbox without network and files; it is handed the open document and
answers with pictures of pages. What it answers is checked, and if it crashes over a page, only that page stays empty.

What is written on a PDF (`shell/src/marks.cpp`) is kept in `~/.local/share/elios/marks`, by a hash of what the PDF holds; the PDF stays as it is.
"Save as PDF" draws the writing into a PDF of its own, and `/usr/libexec/elios/stamp`, in the same sandbox, puts that onto the pages of a copy with libqpdf.

Word and PowerPoint files become simple HTML (`shell/pages/office.cpp`) and are then treated like a book. An EPUB is laid out by the same helper (`shell/pages/book.cpp`, with Qt's own text engine), on pages in the shape of the iPad's screen. Its
styles are kept but tamed: no colours or sizes of its own, so that night mode and A-/A+ work. Copy-protected books are recognised and refused.

**Words.** The on-screen keyboard's suggestions come from word lists in `/usr/share/elios/words` (`shell/src/words.cpp`; mapped, not loaded).
Words of the user's own are kept after the second use, in `~/.local/share/elios/words`, readable by the user alone; Settings can empty it.
Beside them lies the dictionary, `en.meanings`, one sorted line a word (`tools/meanings` makes it from WordNet, `shell/src/meanings.cpp` finds in it; mapped as well). `LookUp.qml` shows a meaning on top of any app; Reader asks its page helper which word is under the finger (`word`).
Nothing is suggested or learned in password fields, in the terminal, or in fields whose app asks for that.

**The clipboard.** The compositor keeps the last copied text (`compositor/clipboard.c`), so it survives the app it came from.

**Real keyboards** go through libinput like any other. Cmd or Alt with Tab changes the app, Cmd+H goes home, Cmd+W closes, Cmd+Space searches; Cmd with a
letter reaches apps as Ctrl. While one is connected the on-screen keyboard stays away.

The bells are computed (`shell/src/chime.cpp`) and go to the speakers even with headphones connected, loud enough to be
heard but never above the speakers' safe limit.

## Apps that are not part of EliOS

The shell starts them with bubblewrap (`Applications::sandbox` in `shell/src/applications.cpp`):

| An app sees | It does not see |
|---|---|
| the system, read-only | other apps' and the user's files, passwords, the session's D-Bus |
| its private home, `~/.local/share/elios/apps/ID` | other programs' processes |
| a file the user opens with it, read-only | the control socket, screenshots, a virtual keyboard, clipboard contents while in the background |
| sound devices for playing | microphones; changes to sound controls are refused, so the speakers' safe limit holds |
| half of the memory, 256 processes | what the shell and other apps need: at its limit the kernel ends only this app |
| the network, unless switched off in Settings | Documents, Pictures and Downloads, unless switched on |

"Get Apps" installs from a fixed list, `system/overlay/usr/share/elios/catalogue`. To add an app, install and open it
on the virtual iPad first, then add a line.

## Videos

`elios-video` (`shell/video`) plays films with FFmpeg's decoders, in the sandbox, with no network and the user's folders only to read. Three threads: one reads the file, one plays the sound and sets the time, one
decodes the pictures and scales them to the pixels that are there; late ones are left out. While it plays, the compositor asks for half the resolution, as for the browser.

## The web, YouTube and Canvas

`elios-web` (`shell/web`) is a program of its own on Qt WebEngine, which is Chromium. It is the browser, and with `--app` one site as an app: YouTube, Canvas,
and any address added under Get Apps. Each has its own icon, window, home folder and login. It is not part of the one program `elios`, so nobody pays for the engine who has no page open.

- It runs like every app from elsewhere: in the sandbox above, plus Downloads, and in a control group with more memory. Chromium's own sandbox stays on inside.
- An app shows only its site. On any other page, as for logging in, a bar at the top says which site it is.
- Pages get no camera, microphone, place or notifications. A wrong certificate can't be waved through.
- The A7 has no video decoder that Linux can use. `youtube.js` tells YouTube that only H.264 up to 480 lines and 30 pictures a second is supported, the cheapest to decode.
- One engine per app: started again with an address, `elios-web` hands it to the one that is open (`doorbell.h`). `Applications.visit` starts it so, and brings it to the front.
- YouTube is told that this is an Android tablet and answers with its lighter touch site. "Open App" on it leads nowhere.
- **While a video plays**, three things happen. The app keeps the screen on. The compositor asks it for half the resolution and doubles the pixels in the same step that turns the
  picture (`turn.c`), since the engine is slowest at enlarging. And `video.js` shows the pictures on a canvas of exactly the screen's size, which the engine passes on without enlarging.
  Together that is 75% of one of the PC's cores instead of 165% (D80). Not possible, and left to the engine: a video that goes full screen by itself, and one whose own controls show.
- The keyboard comes up for text fields only. Qt says of every page that text can be typed; what tells a field is a cursor with a size (`typing.c`).
- A site that can't be reached is asked again every 4 seconds while it is in front, and opens by itself.
- Fonts for emoji and for Asia's scripts are in the image for web pages.
- Pages that are not in front are frozen, unless they are heard.
- **Sound goes on behind the home screen and with a dark screen**, and the control center, the lock screen and the headphones' button steer it. A browser has no way to the session bus, so the shell asks
  at the browser's own socket in its folder (`src/websound.cpp`), without following links; what it gets back is only a title to show. Whoever begins to play silences the others.
- The engine is Alpine's package. Its security corrections come with Alpine's, so the image needs renewing for them.

## Memory

Measured on the virtual iPad with 965 MB visible to Linux. The iPad's own drivers and firmware come on top.

| State | In use |
|---|---|
| Home screen | 190 to 200 MB |
| Each app of EliOS | 41 to 68 MB, much of it shared |
| The browser alone, a simple page | about 400 MB, much of it the engine's files, which can be dropped |

What keeps it low: programs that don't load the GPU's libraries (`nogpu/`), windows that paint only when something changed, compressed swap in memory (zram, lz4), no transparent huge pages, panels created only
while open, pictures of background apps instead of live windows, and background apps first in line for the
out-of-memory killer (score 800, the app in front 200).

## Drawing cost

Tested on PC (Ryzen 5 5600G, `tests/bench.py`, 1536 x 2048). Only the ratios carry over to the A7.

| Scrolling a list, per frame | Upright | Landscape |
|---|---|---|
| Compositor | 1.2 ms | 2.8 to 3.1 ms |
| App | 3.4 ms | 3.3 ms |

The panel is upright, so landscape turns every frame in software and makes the compositor about 2.5 times as
expensive, with our own vector code (`compositor/turn.c`; pixman's took 3.6 ms). **This is the first thing to measure
on the iPad.**

## Known limits

- **Storage is not encrypted.** The PIN stops a person with the iPad in hand, not a computer that reads the flash.
- Alarms, timers and reminders need a running iPad: they cannot wake it from sleep. While an alarm or timer is set,
  EliOS does not fall asleep by itself, and the power menu says what would be missed.
- EliOS's own apps and the terminal run with the user's full rights.
- Company Wi-Fi (802.1X) is shown but cannot be joined from Settings.
- English only. No camera app. No films from services with copy protection (Netflix and others): there is no Widevine for this system. Bluetooth headphones play, but their microphone is not used, and
  what is already playing changes between them and the speakers only when it starts again. X11 programs do not run.

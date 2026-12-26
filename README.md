# EliOS

A light, touch-first Linux tablet system for the first iPad Air (2013), based on Orchard Linux and Alpine
Linux. Not affiliated with Apple or Orchard Linux.

**State: runs on a virtual iPad. Never yet run on a real one.**

**To put it on an iPad: [docs/install.md](docs/install.md).** Nothing needs to be built for that. None of the commands below installs anything on a device.

## Try it

Needs an x86-64 Linux PC with bubblewrap, curl, Python 3 and about 7 GB of space. No administrator rights:
everything stays in this folder, under `.work/` and `out/`.

    tools/setup          # once: build environment, a large download
    tools/build          # for this PC
    tools/test           # all tests that need no virtual iPad, under a minute

    tools/try            # EliOS in a window of this PC, with the real websites; the mouse is the finger
    tools/build arm64    # for the iPad
    tools/image          # out/elios-rootfs.tar.gz
    tools/vm disk        # a virtual iPad's disk from it
    tools/vm run         # start it; look and touch with a VNC viewer at 127.0.0.1:5907
    tools/test vm        # test the whole system in it; switches it off at the end

    tools/ramtest        # is this PC's memory sound? Must say 0 errors before a release is used
    tools/ramhold CMD    # until it is repaired: run CMD while the bad places found in the memory are kept out of use
    tools/twice          # build the image from nothing until two builds are equal; then tools/release --as-is
    tools/packaged       # are the files from Alpine as Alpine packed them? tools/release asks this too
    tools/release        # out/release, for Orchard's installer; builds everything first. Needs Podman
    tools/publish        # gather in out/publish what a release on GitHub needs; uploads nothing
    tools/update         # bring this project onto an iPad that runs EliOS, over USB; tools/update back returns
    tools/bench          # measure an iPad that runs EliOS: starts, memory, drawing, battery
    tools/report         # fetch logs and hardware data from that iPad into .work/reports
    tools/test release   # rehearse the installation on a virtual disk, about 3 minutes
    tools/test installer # let Orchard's own installer code read the release
    . tools/env.sh; in_devroot python3 tests/soak.py 30   # endurance: does anything grow?

The look: `docs/pictures/phosphor.png`. The one before it is the git tag `gui-classic` (project_log.md, D52).
Typing, suggestions, books and a Bluetooth keyboard: `docs/pictures/typing-and-books.png`.
Pictures of the apps in that earlier look: `docs/pictures/apps.png` and `docs/pictures/music-reader.png`.

Gestures: up from the bottom edge for home, and hold for the open apps; in from the left or right edge for back; down
from the top left for notifications, from the top right for the control center.

Two apps beside each other: in the overview, the button with two boxes on an app's card puts it beside the one used before it, for example Notes beside Canvas.
Move the line between them to give one more room; push it to an edge to have one alone. The same button parts them, too.

Calendar can follow a school's or a team's calendar by its address (the check list button): in Canvas, Calendar, Calendar Feed. What is due then shows in Calendar and on the home screen.
On the home screen: hold an app and move it to arrange apps and dock; hold and let go for its menu.
The search on the home screen finds apps, settings, notes, appointments and files, and works out sums and measures ("5 mi in km", "72 F in C").
Settings, Storage saves your documents, notes, pictures and settings as one zip file ("Back up"), and puts them back after a new installation.
With a keyboard: Cmd for home, type to search, Cmd+Tab to change apps, Cmd+W to close, Esc for back.

## What it can do

| App | |
|---|---|
| Browser, YouTube, Canvas | Chromium's engine; any other website becomes an app of its own (Get Apps, where 21 common ones need one tap). A tap on the message opens what was downloaded. Finds words in a page and saves pages as PDFs: More, or hold a finger on an empty place. What is heard goes on behind the home screen, and the control center pauses it. Open pages come back; the address line knows what you visited |
| Dictionary | 150,000 English words without the internet: meanings, examples, words that mean the same. Any meaning becomes a study card in the note "Words". In Reader hold a word, elsewhere choose it and tap Look up. The search on the home screen knows them, too ("define osmosis") |
| Reader | PDF, EPUB, and the text of Word, PowerPoint and Excel files. Write on a PDF with your finger or the keyboard, and save it as a new one |
| Notes | plain text files, lists with boxes; makes Word and PDF files to hand in, and study cards of lines like "word – meaning". Marks misspelled English words; hold one for others |
| Files | copy, move, rename, trash; packs zip files, unpacks zip, 7z, rar and tar. Makes one PDF of several pictures (hold one, choose more in the order of the pages, PDF). "Over Wi-Fi" (the two arrows): a phone or computer in the same Wi-Fi takes files or sends some, with its browser. Pictures, Reader and Notes have the same button |
| Videos, Music, Pictures | films with subtitles and a choice of languages; songs with covers and headphones; photos, WebP, SVG |
| Calculator | with functions, powers and roots |
| Calendar, Clock, Sketch, Text, System Monitor, Settings, Terminal | |

Screenshots: a volume button together with the power button, the camera in the control center, or Cmd+Shift+3. They are in Pictures.
Apps from elsewhere run in a sandbox, and so do the programs that read films, songs, pictures and documents.

## Where things are

| Folder | Contents |
|---|---|
| `compositor/` | the Wayland compositor, C and wlroots |
| `shell/` | shell and apps, Qt Quick with C++ services |
| `helpers/` | the program that checks the PIN, C |
| `system/` | package list, services and settings of the image |
| `nogpu/` | stand-ins for the GPU libraries that Qt asks for and EliOS doesn't use |
| `tools/`, `tests/` | build, image, virtual iPad; tests and benchmark |
| `docs/` | [installing](docs/install.md), [hardware and recovery](docs/hardware-assessment.md), [architecture](docs/architecture.md), [device day](docs/device-day.md), [roadmap](docs/roadmap.md), [protocol](docs/compositor-protocol.md) |
| `project_log.md` | every decision, with its reason |

License: GPL-2.0-or-later ([LICENSE](LICENSE)). Orchard Linux is a trademark of its owners; EliOS is an independent system based on it.

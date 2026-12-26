# Roadmap

State on 2026-12-26. "Done" means tested on the PC or the virtual iPad, never on a real one.

| Phase (PROJECT.md) | State |
|---|---|
| 1. Research and environment | **Done**: assessment, build environment, this roadmap |
| 2. First Linux on the iPad | **Waiting for the iPad**: [device-day.md](device-day.md) steps 1 to 3 |
| 3. Base system | **Done on the virtual iPad**: starts, networks, recovers, switches off cleanly |
| 4. Tablet shell | **First version done**: home, dock, search, overview, control center, notifications, gestures, lock screen |
| 5. System apps | **First version done**: Settings, Files, Text, Pictures, Calculator, System Monitor, Get Apps, Clock, Notes, Calendar, Sketch, Music, Reader, Videos, Web, YouTube, Canvas; foot as terminal |
| 6. Optimization | Memory and starts improved on the virtual iPad ([benchmarks.md](benchmarks.md)); `tools/bench` is ready for the numbers from the iPad |
| 7. Distribution | **Done on the PC**: `tools/release` makes a release for Orchard's installer; installation rehearsed on a virtual disk |

## Next, without the iPad

Nothing that the first test on the iPad waits for. Company Wi-Fi (802.1X) needs a change in Orchard's kernel first (project_log.md, D35).

Done on 2026-12-24: lock screen with PIN, faster landscape drawing, sandboxed apps, "Get Apps", Bluetooth headphones,
memory limits for apps, our own on-screen keyboard, seven everyday apps.
Done on 2026-12-25: real keyboards (Bluetooth and USB), selecting text by touch, word suggestions in ten languages, EPUB books,
any colour for the glow, a review of all of our code, fish on the lock screen, a lock screen without a PIN, a home screen to arrange with
appointments and alarms, updates over the cable that keep files and settings, storage management, and a page for
developers with measurements and a report.
Done on 2026-12-26: a browser, YouTube and Canvas, and any website as an app. Open: a login at Google and at a school, which needs somebody's account.
Also: `tools/try` (EliOS in a window of the PC), and calendars that are followed by their address, such as Canvas's; and Videos, a player for films. Screenshots. Files copies, moves, packs and unpacks. Reader opens Word, PowerPoint and Excel files; Videos shows subtitles. Notes makes Word and PDF files. Reader writes on PDFs. Two apps beside each other. Pages of the web are saved as PDFs. A tap opens a download. Pictures and songs are decoded in the sandbox.

## With the iPad

1. A start from memory, nothing written.
2. Decision about installing beside iOS.
3. The checklist in [device-day.md](device-day.md) step 4, results into the log and the assessment.

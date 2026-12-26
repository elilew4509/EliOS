# Benchmarks

Made with `tools/bench`, which asks a running EliOS over the cable and installs nothing. Restart just before, unlock, and leave the iPad
alone for three minutes. `tools/bench OLDER.json` shows an older result beside the new one; they are kept in `.work/bench`.

## The real iPad

Not measured yet: [device-day.md](device-day.md), step 4.

## The virtual iPad

2026-12-26, on a Ryzen 5 5600G. Its arm64 processor is emulated, so the times say nothing about the iPad: they compare versions.
Memory and pictures do carry over. "Memory" of a program is its share (PSS), helpers included.

| | before D101 | with D101 |
|---|---|---|
| seconds from the kernel to the first picture | 29.22 | 27.33 |
| home screen, processor % | 3.4 | 2.7 |
| home screen, memory in use MB | 204 of 965 | 194 of 965 |
| compositor, memory MB | 40 | 18 |
| shell, memory MB | 108 | 87 |
| storage in use MB | 983 | 983 |
| calculator: first start s, second, memory MB | 1.67, 1.26, 63 | 1.38, 1.13, 42 |
| clock: first start s, second, memory MB | 2.28, 2.19, 69 | 1.18, 1.10, 42 |
| calendar: first start s, second, memory MB | 2.54, 2.47, 72 | 1.51, 1.52, 46 |
| files: first start s, second, memory MB | 1.57, 1.31, 59 | 1.22, 1.17, 44 |
| text: first start s, second, memory MB | 1.41, 1.18, 75 | 1.08, 1.04, 42 |
| notes: first start s, second, memory MB | 1.39, 1.55, 65 | 1.17, 1.20, 44 |
| reader: first start s, second, memory MB | 1.63, 1.63, 101 | 1.57, 1.50, 68 |
| music: first start s, second, memory MB | 1.41, 1.49, 78 | 1.29, 1.29, 51 |
| viewer: first start s, second, memory MB | 1.05, 1.11, 74 | 0.92, 0.97, 41 |
| sketch: first start s, second, memory MB | 1.30, 1.41, 94 | 1.12, 1.13, 61 |
| monitor: first start s, second, memory MB | 1.52, 1.52, 60 | 1.51, 1.41, 44 |
| store: first start s, second, memory MB | 1.47, 1.44, 65 | 1.28, 1.24, 44 |
| settings: first start s, second, memory MB | 1.45, 1.41, 65 | 1.24, 1.23, 43 |
| video: first start s, second, memory MB | 2.05, 1.82, 93 | 1.48, 1.14, 62 |
| web: first start s, second, memory MB | 7.17, 4.96, 202 | 7.64, 5.11, 210 |
| moving text, pictures a second | 63.6 | 62.5 |
| moving text, ms for each: the app, the compositor, its longest | 7.4, 7.6, 12.0 | 7.0, 8.3, 13.3 |
| moving text, processor % | 59.7 | 60.1 |
| home screen, pictures a second |  | 0.4 |

Two web engines beside each other, a page with much text and data and a video of 480 lines: 370 of 965 MB free, 200 MB in swap, nothing ended.

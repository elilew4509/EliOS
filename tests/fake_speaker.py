# SPDX-License-Identifier: GPL-2.0-or-later
"""Takes 16 bit stereo at the pace of a real sound card, and writes down each tenth of a second:
the time, the loudness and the tone (by zero crossings) of the left channel. fake_speaker.py LOG"""
import array, sys, time
RATE = 44100
log = open(sys.argv[1], "a", buffering=1)
print("open", file=log)
due = time.time()
while data := sys.stdin.buffer.read(RATE // 10 * 4):
    left = array.array("h", data[:len(data) // 4 * 4])[::2]
    tone = sum(a < 0 <= b for a, b in zip(left, left[1:])) * 10
    print(f"{time.time():.2f} {max(map(abs, left), default=0)} {tone}", file=log)
    due = max(due + 0.1, time.time() - 0.2)
    time.sleep(max(0, due - time.time()))
print("closed", file=log)

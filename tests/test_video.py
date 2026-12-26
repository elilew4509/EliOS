# SPDX-License-Identifier: GPL-2.0-or-later
"""Videos, on films made here: each second has its own colour, so that a picture tells the time."""
import os, signal, subprocess, sys, time
from harness import BUILD, pixel, run_all
from shellenv import ShellSession, write
from test_shell import Speaker, qml, ready

COLOURS = {"red": (255, 0, 0), "lime": (0, 255, 0), "blue": (0, 0, 255), "yellow": (255, 255, 0), "white": (255, 255, 255)}


def film(path, colours="red lime blue yellow", each=2, size="640x360", sound=True, codec=("libx264", "-preset", "ultrafast"), more=(), rate=30):
    parts = colours.split(); args = ["ffmpeg", "-v", "error", "-y"]
    for c in parts: args += ["-f", "lavfi", "-i", f"color={c}:s={size}:r={rate}:d={each}"]
    if sound: args += ["-f", "lavfi", "-i", f"sine=440:d={each * len(parts)}"]
    args += ["-filter_complex", "".join(f"[{i}:v]" for i in range(len(parts))) + f"concat=n={len(parts)}[v]", "-map", "[v]"]
    if sound: args += ["-map", f"{len(parts)}:a", "-ac", "1"]
    subprocess.run([*args, "-c:v", *codec, "-pix_fmt", "yuv420p", *more, path], check=True)


class Videos(ShellSession):
    def __init__(self, speaker=True, **more):
        super().__init__(**more)
        os.symlink(f"{BUILD}/shell/elios-video", f"{self.home}/bin/elios-video"); os.makedirs(f"{self.home}/Videos")
        if speaker: self.speaker = Speaker(self)
        ready(self)
    def colour(self, x=1024, y=768, name=None):
        p = pixel(self.shot(name), x, y); return min(COLOURS, key=lambda c: sum(abs(a - b) for a, b in zip(COLOURS[c], p))) if max(p) > 100 else "black"
    def until(self, colour, timeout=8, **at): return self.wait(lambda: self.colour(**at) == colour, colour, timeout)
    def play(self, path): self.run("elios-video", path); self.wait(lambda: self.apps, "the window")


def test_a_film_in_its_time():
    for sound in (True, False):
        with Videos() as s:
            film(f"{s.home}/Videos/a.mp4", sound=sound); s.play(f"{s.home}/Videos/a.mp4")
            s.until("red"); start = time.time(); s.until("lime"); s.until("blue"); s.until("yellow"); took = time.time() - start
            assert (4.5 if sound else 5.2) < took < 6.6, f"six seconds took {took:.1f}"  # the pretended speaker takes a second in advance
            if sound: assert abs(s.speaker.tones()[-1] - 440) < 20, s.speaker.tones()
            s.pump(3); s.shot("video-end"); s.tap(38, 730); s.until("red")                              # from the beginning
            assert not qml(s), qml(s)


def test_pause_seek_and_going_on():
    with Videos() as s:
        path = f"{s.home}/Videos/long film.mkv"; film(path, each=60); s.play(path)
        s.until("red"); s.pump(0.5); s.tap(38, 730); s.pump(0.5); a = s.shot("video-controls"); s.pump(1.5); assert pixel(a, 1024, 768) == pixel(s.shot(), 1024, 768)
        s.tap(600, 730); s.until("blue"); s.pump(0.5); s.shot("video-paused")      # a little past the middle, still paused
        s.ok(f"close {s.active}"); s.wait(lambda: not s.apps, "it to close")
        s.run("elios-video"); s.wait(lambda: s.apps, "the list"); s.pump(0.8); s.shot("video-list")
        s.tap(400, 28 + 98); s.until("blue")                                       # goes on where it was
        s.pump(4); assert pixel(s.shot("video-bare"), 100, 60) == (0, 0, 0), "the controls are still there"
        s.swipe(1, 400, 260, 400); s.pump(0.8); s.shot("video-back"); assert s.apps and max(pixel(s.shot(), 1024, 768)) < 60, "Back shows the list"
        assert not qml(s), qml(s)


def test_shapes():
    """A film on its side as phones write it, an upright one, and pictures wider than their pixels."""
    with Videos() as s:
        film(f"{s.home}/plain.mp4", "red lime", each=20)
        subprocess.run(["ffmpeg", "-v", "error", "-display_rotation", "90", "-i", f"{s.home}/plain.mp4", "-c", "copy", f"{s.home}/turned.mp4"], check=True)
        s.play(f"{s.home}/turned.mp4"); s.until("red"); s.tap(500, 400); s.pump(0.4); shot = s.shot("video-turned")
        assert pixel(shot, 1024, 300)[0] > 200 and pixel(shot, 400, 768) == (0, 0, 0), "it isn't upright"
        s.ok(f"close {s.active}"); s.wait(lambda: not s.apps, "it to close")
        assert not qml(s), qml(s)


def test_subtitles():
    """In the film and beside it, chosen by touch, and remembered for the next film."""
    with Videos() as s:
        home = f"{s.home}/Videos"; film(f"{home}/plain.mp4", "red blue", each=30)
        cues = lambda *texts: "".join(f"{i + 1}\n00:00:{at:02}.000 --> 00:00:{at + 28:02}.000\n{t}\n\n" for i, (at, t) in enumerate(texts)).replace(".000", ",000")
        write(f"{home}/in.srt", cues((0, "<i>Inside</i>"), (30, "Later")))
        subprocess.run(["ffmpeg", "-v", "error", "-i", f"{home}/plain.mp4", "-i", f"{home}/in.srt", "-map", "0", "-map", "1", "-map", "1", "-c", "copy", "-c:s", "srt",
                        "-metadata:s:s:0", "language=ger", "-metadata:s:s:1", "title=Loud", f"{home}/talk.mkv"], check=True); os.remove(f"{home}/in.srt")
        write(f"{home}/talk.en.srt", cues((0, "Beside the film\nin two lines"), (30, "Later")))
        s.play(f"{home}/talk.mkv"); s.until("red"); s.pump(0.6)
        white = lambda: sum(pixel(shot, x, y) == (255, 255, 255) for shot in [s.shot()] for x in range(700, 1350, 3) for y in range(1240, 1500, 3))
        assert not white(), "subtitles without being asked"
        tap = lambda: (s.tap(960, 30), s.pump(0.5))
        tap(); s.shot("video-subtitles"); two = white(); assert two > 50, two
        tap(); s.shot("video-subtitles-2"); one = white(); assert 20 < one < two, (one, two)
        tap(); s.pump(4); s.shot("video-subtitles-3"); assert white()
        s.ok(f"close {s.active}"); s.wait(lambda: not s.apps, "it to close")
        s.play(f"{home}/talk.mkv"); s.until("red"); s.pump(0.6); assert white(), "forgotten"
        tap(); s.pump(0.3); s.shot("video-subtitles-off"); assert not white(), "still there"
        assert not qml(s), qml(s)


def test_the_track_of_the_sound():
    """Each has its own tone. Chosen by touch, from the same place on, and remembered for the next film."""
    with Videos() as s:
        home = f"{s.home}/Videos"; film(f"{home}/plain.mp4", "red lime", each=30, sound=False)
        tone = lambda hz: ["-f", "lavfi", "-i", f"sine={hz}:d=60"]
        subprocess.run(["ffmpeg", "-v", "error", "-i", f"{home}/plain.mp4", *tone(440), *tone(880), *tone(1320), "-map", "0:v", "-map", "1", "-map", "2", "-map", "3", "-c:v", "copy", "-c:a:0", "aac", "-c:a:1", "libopus", "-c:a:2", "aac",
                        "-metadata:s:a:0", "language=eng", "-metadata:s:a:1", "language=ger", "-metadata:s:a:2", "language=eng", f"{home}/two.mkv"], check=True); os.remove(f"{home}/plain.mp4")
        s.play(f"{home}/two.mkv"); s.until("red"); s.speaker.plays(440); s.shot("video-voices")
        tap = lambda: s.tap(960, 30)
        tap(); s.speaker.plays(880, 10); s.shot("video-voices-2"); assert s.colour() == "red", "another place"
        for _ in range(9): tap(); s.pump(0.05)  # around three times, faster than any of them begins
        s.speaker.plays(880, 10); tap(); s.speaker.plays(1320, 10); s.shot("video-voices-3")
        s.ok(f"close {s.active}"); s.wait(lambda: not s.apps, "it to close"); s.speaker.silent()
        s.play(f"{home}/two.mkv"); s.speaker.plays(1320, 10); s.tap(38, 730); s.speaker.silent(); tap(); s.pump(1); s.speaker.silent()  # chosen in a pause
        s.tap(38, 730); s.speaker.plays(440, 10)
        assert not qml(s), qml(s)


def test_what_cannot_be_played():
    with Videos(speaker=False) as s:
        write(f"{s.home}/no.mp4", "no film\n" * 500); s.play(f"{s.home}/no.mp4"); s.pump(1.2); s.shot("video-broken")
        s.ok(f"close {s.active}"); s.wait(lambda: not s.apps, "it to close")
        film(f"{s.home}/a.webm", codec=("libvpx-vp9", "-deadline", "realtime", "-cpu-used", "8"), more=("-c:a", "libopus")); data = open(f"{s.home}/a.webm", "rb").read()
        open(f"{s.home}/cut.webm", "wb").write(data[:len(data) * 6 // 10])
        s.play(f"{s.home}/cut.webm"); s.until("red"); s.until("lime"); s.pump(1); s.shot("video-no-sound")   # without a sound device
        s.pump(6); assert s.apps, "a film cut short ends the app"
        assert not qml(s), qml(s)


def test_a_busy_compositor_is_no_reason_to_pause():
    with Videos() as s:
        film(f"{s.home}/Videos/a.mp4", each=5); s.play(f"{s.home}/Videos/a.mp4"); s.until("red"); s.pump(1)
        for _ in range(2): s.proc.send_signal(signal.SIGSTOP); time.sleep(0.7); s.proc.send_signal(signal.SIGCONT); s.pump(0.5)
        s.until("lime", 6); s.until("blue", 7)


def test_beside_another_app():
    with Videos() as s:
        path = f"{s.home}/Videos/a.mp4"; film(path, each=8); s.play(path); s.until("red"); s.pump(0.5); video = s.active
        other = s.start("elios-calculator"); s.pump(1); s.ok(f"show {video}"); s.pump(0.6)
        s.ok(f"beside {video}"); s.wait(lambda: s.beside == other["id"], "both"); s.pump(0.8); s.shot("video-beside")
        # The film was paused behind the calculator. It goes on, and does so while the other one is used.
        s.tap(700, 400); s.pump(0.4); s.tap(560, 730); s.pump(0.6)
        s.tap(200, 700); s.wait(lambda: s.active == other["id"], "the calculator"); s.until("lime", 12, x=1536); s.until("blue", 12, x=1536); s.shot("video-beside-goes-on")
        # Nobody sees it on the lock screen.
        s.ok("cover"); s.pump(1.5); s.ok("open"); s.pump(0.8); a = s.colour(x=1536); s.pump(9); assert s.colour(x=1536) == a == "blue", (a, s.colour(x=1536))
        assert not qml(s), qml(s)


def test_damaged_films_and_a_restless_finger():
    import random
    dice = random.Random(7)
    with Videos() as s:
        film(f"{s.home}/good.mp4", each=5); good = open(f"{s.home}/good.mp4", "rb").read()
        for n in range(6):
            bad = bytearray(good)
            for _ in range(40): bad[dice.randrange(len(bad))] = dice.randrange(256)
            open(f"{s.home}/bad.mp4", "wb").write(bad)
            s.play(f"{s.home}/bad.mp4"); s.pump(0.8)
            for _ in range(4): s.tap(500, 400); s.tap(dice.randrange(200, 880), 730); s.pump(0.15)
            assert s.apps, f"file {n} ended the app"
            s.ok(f"close {s.active}"); s.wait(lambda: not s.apps, "it to close")
        s.play(f"{s.home}/good.mp4"); s.until("red")
        for _ in range(25): s.tap(dice.randrange(200, 880), 730); s.pump(dice.random() * 0.15)
        s.tap(170, 730); s.until("red"); s.until("lime", 8)
        assert not qml(s), qml(s)


if __name__ == "__main__":
    run_all([v for k, v in list(globals().items()) if k.startswith("test_")])

#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""What a video in the browser costs, by thread, in percent of one core of this PC. Only the ratios carry over to the iPad.
   bench_web.py WIDTH HEIGHT RATE CSS-WIDTH [STYLE]    a video of WIDTH x HEIGHT, shown CSS-WIDTH points wide (1024 is the whole screen)"""
import glob, subprocess, sys, tempfile, time
import test_web
from test_web import LARGE, PAGES, Site, Web


def film(w, h, rate):
    path = f"{tempfile.mkdtemp()}/film.mp4"
    subprocess.run(["ffmpeg", "-v", "error", "-f", "lavfi", "-i", f"mandelbrot=s={w}x{h}:r={rate}", "-t", "10", "-c:v", "libx264", "-preset", "veryfast", "-b:v", "900k",
                    "-pix_fmt", "yuv420p", "-movflags", "+faststart", path], check=True)
    return open(path, "rb").read()


def threads():
    total = {}
    for stat in glob.glob("/proc/[0-9]*/task/[0-9]*/stat"):
        try:
            text = open(stat).read(); kind = open(stat.split("/task")[0] + "/cmdline").read().replace("\0", " ")
        except OSError:
            continue
        where = "page" if "--type=renderer" in kind else "browser" if kind.startswith("elios-web") else "compositor" if "elios-compositor" in kind else None
        if where:
            name, rest = text[text.index("(") + 1:text.rindex(")")], text.rsplit(")", 1)[1].split()
            total[where, name] = total.get((where, name), 0) + int(rest[11]) + int(rest[12])
    return total


if __name__ == "__main__":
    w, h, rate, css = map(int, sys.argv[1:5]); style = sys.argv[5] if len(sys.argv) > 5 else ""
    PAGES["/bench"] = LARGE + f"""<style>body{{background:#000;overflow:hidden}}video{{display:block;{style}}}</style><video id=v src=/film.mp4 loop autoplay muted playsinline width={css}></video><script>
        let shown = 0; const count = () => {{ shown++; v.requestVideoFrameCallback(count); }}; v.requestVideoFrameCallback(count);
        setInterval(() => {{ const q = v.getVideoPlaybackQuality(); fetch('/hit?shown=' + shown + '&lost=' + q.droppedVideoFrames); }}, 1000);</script>"""
    with Site(film(w, h, rate)) as site, Web() as s:
        s.browse(site.address + "/bench"); s.hit(site, "shown="); s.pump(4)
        frames = lambda: int([h for h in site.hits if "shown=" in h][-1].split("shown=")[1].split("&")[0])
        before, f0, t0 = threads(), frames(), time.monotonic(); s.pump(8); after, f1, took = threads(), frames(), time.monotonic() - t0
        cost = sorted(((after[k] - before.get(k, 0)) / took, k) for k in after)[::-1]
        print(f"{w}x{h} at {rate}, {css} wide {style}: {sum(c for c, _ in cost):.0f}% for {(f1 - f0) / took:.0f} pictures a second;",
              ", ".join(f"{k[0]} {k[1]} {c:.0f}%" for c, k in cost if c >= 1))

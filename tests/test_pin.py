# SPDX-License-Identifier: GPL-2.0-or-later
"""The PIN program on its own (the build that takes its directory from the environment)."""
import os, subprocess, tempfile, time
from harness import BUILD, run_all

BOOT = open("/proc/sys/kernel/random/boot_id").read().strip()


class Pin:
    def __init__(self):
        self.dir = tempfile.mkdtemp(prefix="elios-pin-")

    def __call__(self, command, *lines, raw=None):
        text = raw if raw is not None else "".join(line + "\n" for line in lines)
        r = subprocess.run([f"{BUILD}/helpers/pin-test", command], input=text.encode(), stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
                           env={"ELIOS_PIN_DIR": self.dir}, timeout=20)
        answer = r.stdout.decode().strip()
        assert (r.returncode == 0) == (answer == "ok"), (r.returncode, answer)  # the compositor trusts the status
        return answer

    def tries(self, text=None):
        path = f"{self.dir}/pin-tries"
        if text is None:
            return open(path).read().split() if os.path.exists(path) else None
        open(path, "w").write(text)


def test_set_check_change_clear():
    pin = Pin()
    assert pin("check", "0000") == "ok"  # none is set
    assert pin("set", "", "2468") == "ok"
    text = open(f"{pin.dir}/pin").read()
    assert text.startswith("$6$rounds=") and "2468" not in text and oct(os.stat(f"{pin.dir}/pin").st_mode)[-3:] == "600"
    assert pin("check", "2468") == "ok" and pin.tries() is None
    assert pin("check", "2469") == "wrong" and pin.tries()[0] == "1"
    assert pin("set", "1111", "9999") == "wrong" and pin("set", "", "9999") == "wrong" and pin("clear", "") == "wrong"
    assert pin("set", "2468", "135790") == "ok" and pin("check", "135790") == "ok"
    assert pin("clear", "135790") == "ok" and not os.path.exists(f"{pin.dir}/pin")


def test_bad_input():
    pin = Pin()
    for bad in ("", "123", "1234567890123", "12a4", "1234 ", "١٢٣٤"):
        assert pin("set", "", bad) == "invalid", bad
    assert pin("set", "", "2468") == "ok"
    for raw in ("", "2468", "24680", "2468" * 5000 + "\n", "2468\0\n\n"):
        assert pin("check", raw=raw) != "ok" or raw == "2468\0\n\n", raw[:20]
    assert pin("nonsense", "2468") != "ok"


def test_waits_grow_and_survive_a_restart():
    pin = Pin()
    pin("set", "", "2468")
    assert [pin("check", "1111") for _ in range(5)] == ["wrong"] * 4 + ["wait 30"]
    assert pin("check", "2468").startswith("wait ")  # even the right one has to wait
    assert pin("set", "2468", "9999").startswith("wait ") and pin("clear", "2468").startswith("wait ")
    now = int(time.clock_gettime(time.CLOCK_BOOTTIME))
    pin.tries(f"5 {BOOT} {now - 31}\n")
    assert pin("check", "1111") == "wait 60" and pin.tries()[0] == "6"
    pin.tries("6 another-start 5\n")  # restarted: the whole time again, not less and not for ever
    assert pin("check", "2468") in ("wait 60", "wait 59")
    pin.tries(f"40 {BOOT} {now - 899}\n")
    assert pin("check", "2468").startswith("wait ")
    pin.tries(f"40 {BOOT} {now - 901}\n")
    assert pin("check", "2468") == "ok" and pin.tries() is None


def test_ending_it_early_still_counts():
    pin = Pin()
    pin("set", "", "2468")
    for n in range(1, 4):
        p = subprocess.Popen([f"{BUILD}/helpers/pin-test", "check"], stdin=subprocess.PIPE, stdout=subprocess.DEVNULL, env={"ELIOS_PIN_DIR": pin.dir})
        p.stdin.write(b"1111\n"); p.stdin.flush()
        end = time.monotonic() + 5
        while (pin.tries() or ["0"])[0] != str(n) and time.monotonic() < end:
            time.sleep(0.001)
        p.kill(); p.wait()
        assert pin.tries()[0] == str(n)


def test_many_at_once_are_all_counted():
    pin = Pin()
    pin("set", "", "2468")
    all_ = [subprocess.Popen([f"{BUILD}/helpers/pin-test", "check"], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, env={"ELIOS_PIN_DIR": pin.dir}) for _ in range(12)]
    for p in all_:
        p.stdin.write("1111\n"); p.stdin.close()
    answers = [p.stdout.read().strip() for p in all_]
    assert answers.count("wrong") == 4 and pin.tries()[0] == "5", answers


run_all([v for k, v in list(globals().items()) if k.startswith("test_")])

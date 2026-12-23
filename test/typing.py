#!/usr/bin/env python3
"""Types at a shell on the serial port, as a person would, and prints what the screen shows.

    test/typing.py tools/run.sh settle init=/bin/sh
    test/typing.py tools/linux.sh bin/sh
"""
import os, re, select, subprocess, sys, time

p = subprocess.Popen(sys.argv[1:], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
seen = b""

def wait(text, seconds=10):
    """Read until `text` shows up after what was seen before."""
    global seen
    start, end = len(seen), time.monotonic() + seconds
    while text not in seen[start:]:
        left = end - time.monotonic()
        if left <= 0 or not select.select([p.stdout], [], [], left)[0]: return False
        data = os.read(p.stdout.fileno(), 4096)
        if not data: return False
        seen += data
    return True

def type_(keys):
    # A program that just started may still be changing the terminal's settings.
    time.sleep(0.2)
    os.write(p.stdin.fileno(), keys)

ok = wait(b"# ")
for keys, answer in [(b"echo $((6 * 7))\r", b"\n42\r"), (b"echo wrpmg\x7f\x7f\x7f\x7fight\r", b"\nwight\r"), (b"cat\r", b"cat\r\n"), (b"back\r", b"\nback\r"),
                     (b"\x04", b"# "), (b"stty -a 2>&1 | head -1; echo $?\r", b"\n0\r"), (b"exec 2>&1; exit 3\r", b"")]:
    type_(keys)
    ok = wait(answer) and ok
end = time.monotonic() + 5
while p.poll() is None and time.monotonic() < end:
    if select.select([p.stdout], [], [], 0.1)[0]: seen += os.read(p.stdout.fileno(), 4096)
p.kill()
text = seen.decode(errors="replace")
print(re.sub(r"\r", "", text[text.find("#") - 2:] if "#" in text else text))
print("typing: " + ("every answer came" if ok else "an answer is missing"))
sys.exit(0 if ok else 1)

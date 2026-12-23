#!/usr/bin/env python3
"""Times from starting the virtual machine to the first program's first line and to the end of a shell script.

Boots every kernel in turn, several rounds, and prints one JSON line per boot. The clock starts right before QEMU
does and reads the serial port, so firmware, loading and unpacking count for everyone alike.
"""
import json, os, select, subprocess, sys, time

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(HERE, "out")
KERNELS = {
    "bernel": ("bernel", "quiet {init}"),
    "linux-ubuntu": ("vmlinuz", "console=ttyS0 quiet loglevel=0 panic=-1 {rdinit}"),
    "linux-small": ("vmlinux-small", "console=ttyS0 quiet loglevel=0 panic=-1 {rdinit}"),
}

def boot(kernel, cpus, mem, script):
    image, line = KERNELS[kernel]
    program = "/bin/sh -- /boot.sh" if script else "/first"
    line = line.format(init="init=" + program, rdinit="rdinit=" + program)
    args = ["qemu-system-x86_64", "-nodefaults", "-no-user-config", "-no-reboot", "-display", "none", "-serial", "stdio",
            "-machine", "q35", "-accel", "kvm", "-cpu", "host", "-smp", str(cpus), "-m", mem,
            "-device", "isa-debug-exit,iobase=0xf4,iosize=0x04",
            "-kernel", os.path.join(OUT, image), "-initrd", os.path.join(OUT, "boot.cpio"), "-append", line]
    marks, seen, start = {}, b"", time.monotonic()
    p = subprocess.Popen(args, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    fd = p.stdout.fileno()
    while time.monotonic() - start < 30:
        if not select.select([fd], [], [], 1)[0]:
            continue
        data = os.read(fd, 65536)
        now = (time.monotonic() - start) * 1000
        if not data:
            break
        seen += data
        for name in ("FIRST", "LAST"):
            if name not in marks and name.encode() + b"-MARK" in seen:
                marks[name] = now
        if "LAST" in marks:
            break
    p.kill()
    p.wait()
    memory = [l for l in seen.decode(errors="replace").splitlines() if l.startswith("memory-free-kb")]
    return {"kernel": kernel, "cpus": cpus, "mem": mem, "what": "script" if script else "first",
            "first_ms": marks.get("FIRST"), "last_ms": marks.get("LAST"),
            "used_kb": int(mem[:-1]) * (1 << 20 if mem[-1] == "G" else 1 << 10) - int(memory[0].split()[1]) if memory else None}

def main():
    rounds = int(sys.argv[1]) if len(sys.argv) > 1 else 5
    # KERNELS=a,b picks some. bernel-NAME is out/bernel-NAME, to compare two builds.
    picked = os.environ.get("KERNELS", "bernel,linux-ubuntu,linux-small").split(",")
    for k in picked:
        KERNELS.setdefault(k, (k, "quiet {init}"))
    kernels = [k for k in picked if os.path.exists(os.path.join(OUT, KERNELS[k][0]))]
    shapes = [(1, "512M"), (2, "512M"), (16, "512M"), (1, "8G"), (2, "8G"), (16, "8G")]
    if len(sys.argv) > 2:
        shapes = [tuple([int(s.split(",")[0]), s.split(",")[1]]) for s in sys.argv[2:]]
    for r in range(rounds):
        for cpus, mem in shapes:
            for script in (False, True):
                for i in range(len(kernels)):
                    # Another one first each round, so no kernel always follows the same neighbour.
                    print(json.dumps(boot(kernels[(i + r) % len(kernels)], cpus, mem, script)), flush=True)

main()

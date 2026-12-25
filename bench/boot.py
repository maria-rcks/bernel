#!/usr/bin/env python3
"""Times from starting the virtual machine to the first program's first line and to the end of a shell script.

Boots every kernel in turn, several rounds, and prints one JSON line per boot. The clock starts right before QEMU
does and reads the serial port, so firmware, loading and unpacking count for everyone alike.
KERNELS=bernel,bernel-base,linux-tiny,linux-tiny-elf selects builds in out/. Use bench/table.py on the JSON lines.
For example, linux-tiny and linux-tiny-elf can be the bzImage and PVH vmlinux from the same Linux build.
"""
import json, os, select, signal, subprocess, sys, time

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(HERE, "out")
# The share of all processors' time the host may take during a boot that counts.
TAKEN = float(os.environ.get("TAKEN", "0.005"))
KERNELS = {
    "bernel": ("bernel", "quiet {init}"),
    "linux-ubuntu": ("vmlinuz", "console=ttyS0 quiet loglevel=0 panic=-1 {rdinit}"),
    "linux-small": ("vmlinux-small", "console=ttyS0 quiet loglevel=0 panic=-1 {rdinit}"),
    # Doesn't start with 1 GiB this way.
    "asterinas": ("asterinas", "earlycon console=ttyS0 loglevel=3 {rdinit}"),
    # One process and no fork, so no script.
    "unikraft": ("unikraft", 'vfs.fstab=[ "initrd0:/:extract:::" ] -- {program}'),
    # A process on this machine, not a kernel to boot.
    "gvisor": ("gvisor/runsc", "kvm"),
}

def host():
    """Ticks the host took from this machine, and all ticks. A busy host slows some kernels more than others."""
    v = [int(x) for x in open("/proc/stat").readline().split()[1:9]]
    return v[7], sum(v)

def boot(kernel, cpus, mem, script):
    stolen, ticks = host()
    image, line = KERNELS[kernel]
    program = "/bin/sh -- /boot.sh" if script else "/first"
    line = line.format(init="init=" + program, rdinit="rdinit=" + program, program=program)
    args = ["qemu-system-x86_64", "-nodefaults", "-no-user-config", "-no-reboot", "-display", "none", "-serial", "stdio",
            "-machine", "q35", "-accel", "kvm", "-cpu", "host", "-smp", str(cpus), "-m", mem,
            "-device", "isa-debug-exit,iobase=0xf4,iosize=0x04",
            "-kernel", os.path.join(OUT, image), "-initrd", os.path.join(OUT, "boot.cpio"), "-append", line]
    if kernel == "gvisor":
        args = ["sudo", "taskset", "-c", "0-%d" % (cpus - 1), os.path.join(OUT, image), "--platform=" + line, "--network=none", "do"]
        args += [os.path.join(OUT, "boot", "first")]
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
    os.kill(p.pid, signal.SIGKILL)
    # Reap this boot alone. Linux reports the peak RSS of the host process in KiB.
    _, status, usage = os.wait4(p.pid, 0)
    p.returncode = os.waitstatus_to_exitcode(status)
    serial = seen.decode(errors="replace").splitlines()
    memory = [l for l in serial if l.startswith("memory-free-kb")]
    now = host()
    return {"stolen": now[0] - stolen, "ticks": now[1] - ticks, "kernel": kernel, "cpus": cpus, "mem": mem, "what": "script" if script else "first",
            "peak_rss_kb": usage.ru_maxrss, "serial": serial, "first_ms": marks.get("FIRST"), "last_ms": marks.get("LAST"),
            "used_kb": int(mem[:-1]) * (1 << 20 if mem[-1] == "G" else 1 << 10) - int(memory[0].split()[1]) if memory else None}

def main():
    rounds = int(sys.argv[1]) if len(sys.argv) > 1 else 5
    # KERNELS=a,b picks some. bernel-NAME is out/bernel-NAME, to compare two builds.
    picked = os.environ.get("KERNELS", "bernel,linux-ubuntu,linux-small,asterinas,unikraft,gvisor").split(",")
    for k in picked:
        line = KERNELS["linux-small" if k.startswith("linux-") else "bernel"][1]
        KERNELS.setdefault(k, (k, line))
    kernels = [k for k in picked if os.path.exists(os.path.join(OUT, KERNELS[k][0]))]
    if "KERNELS" in os.environ and kernels != picked:
        sys.exit("missing kernel images: " + ", ".join(k for k in picked if k not in kernels))
    shapes = [(1, "512M"), (2, "512M"), (16, "512M"), (1, "8G"), (2, "8G"), (16, "8G")]
    if len(sys.argv) > 2:
        shapes = [tuple([int(s.split(",")[0]), s.split(",")[1]]) for s in sys.argv[2:]]
    for r in range(rounds):
        for cpus, mem in shapes:
            for script in (False, True):
                for i in range(len(kernels)):
                    if script and kernels[(i + r) % len(kernels)] in ("unikraft", "gvisor"): continue
                    # Another one first each round, so no kernel always follows the same neighbour.
                    # A boot the host took time from is done again, judged by that alone and alike for every kernel.
                    for again in range(6):
                        result = boot(kernels[(i + r) % len(kernels)], cpus, mem, script)
                        result["round"] = r + 1
                        result["again"] = again
                        if result["stolen"] <= result["ticks"] * TAKEN or again == 5: break
                        print(json.dumps(result), file=sys.stderr, flush=True)
                    print(json.dumps(result), flush=True)

main()

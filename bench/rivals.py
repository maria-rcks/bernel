#!/usr/bin/env python3
"""Runs test/programs/bench.c, the same file, on every kernel that is there, and prints one table.

Usage: bench/rivals.py [rounds]. Needs out/programs.cpio and an idle machine. Takes the kernels it finds in out/:

    bernel
    vmlinuz         a distribution's Linux
    vmlinux-small   Linux made for virtual machines
    asterinas       the ELF file of its `make kernel RELEASE_LTO=1 BOOT_PROTOCOL=pvh`
    unikraft        the kernel in the package unikraft.org/base for qemu/x86_64
    gvisor/         its release, unpacked

All but gVisor boot in the same QEMU machine. gVisor has no kernel to boot: it runs as a process on this machine, so
with one layer of virtualization less than the others. Unikraft only loads programs that can lie anywhere, so it gets
the same source built that way.

KERNELS=bernel,bernel-base,linux-tiny selects builds by name. Extra bernel-* and linux-* images go in out/.
Every round starts with another kernel, because who follows whom changes some rows. A boot the host took time from is
done again, up to four times, whatever it said. Only complete boots contribute timings. A wrong answer on any
attempt disqualifies that row for the kernel. A failed round or wrong answer makes the command exit nonzero.
"""
import collections, json, os, re, statistics, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "out")
CPUS, MEM = os.environ.get("CPUS", "2"), os.environ.get("MEM", "4G")
# Ticks of 10 ms the host may take during a boot that counts.
TAKEN = int(os.environ.get("TAKEN", "2"))
LINUX = "console=ttyS0 quiet loglevel=0 panic=-1 rdinit=/bench"
KERNELS = {
    "bernel": ("bernel", "quiet init=/bench"),
    "Ubuntu's Linux": ("vmlinuz", LINUX),
    "same, mitigations off": ("vmlinuz", LINUX + " mitigations=off"),
    "small Linux": ("vmlinux-small", LINUX),
    "Asterinas": ("asterinas", "earlycon console=ttyS0 loglevel=3 rdinit=/bench"),
    "Unikraft": ("unikraft", 'vfs.fstab=[ "initrd0:/:extract:::" ] -- /bench'),
    "gVisor, systrap": ("gvisor/runsc", "systrap"),
    "gVisor, KVM": ("gvisor/runsc", "kvm"),
}
# test/programs/bench.c emits exactly one bench or wrong line for each of these.
ROWS = (
    "getppid", "clock_gettime call", "unknown call", "mmap and munmap a page", "same, touching it",
    "page fault, 4 KiB", "unmap a touched page", "pipe, one byte in and out", "pipe, 64 KiB in and out",
    "signal to itself, handled", "thread, start and join", "pipe, to a thread and back", "fork, exit, wait",
    "vfork, exec, exit, wait", "fork with 64 MiB, exit, wait", "clock_gettime of the C library",
)

def stolen():
    return int(open("/proc/stat").readline().split()[8])

def command(name, dir):
    image, line = KERNELS[name]
    archive = os.path.join(dir, "movable.cpio") if image == "unikraft" else os.path.join(OUT, "programs.cpio")
    path = os.path.join(OUT, image)
    if image == "gvisor/runsc":
        cpus = "0-%d" % (int(CPUS) - 1)
        return ["sudo", "taskset", "-c", cpus, path, "--platform=" + line, "--network=none", "do", os.path.join(dir, "bench")]
    return ["qemu-system-x86_64", "-nodefaults", "-no-user-config", "-no-reboot", "-display", "none", "-serial", "stdio",
            "-machine", "q35", "-accel", "kvm", "-cpu", "host", "-smp", CPUS, "-m", MEM,
            "-device", "isa-debug-exit,iobase=0xf4,iosize=0x04",
            "-kernel", path, "-initrd", archive, "-append", line]

def run(name, dir, round_number):
    """Keep correctness failures even when host steal disqualifies an attempt for timing."""
    wrong = collections.Counter()
    rejected = collections.Counter()
    # bernel stops QEMU via isa-debug-exit with code 0x10.
    expected = 33 if name == "bernel" or name.startswith("bernel-") else 0
    for again in range(5):
        before = stolen()
        try:
            result = subprocess.run(command(name, dir), stdin=subprocess.DEVNULL, capture_output=True, timeout=60)
            done, error, status = result.stdout, result.stderr, result.returncode
        except subprocess.TimeoutExpired as e:
            done, error, status = e.stdout or b"", e.stderr or b"", "timeout"
        taken = stolen() - before
        serial = done.decode(errors="replace").splitlines()
        rows = {}
        errors = []
        for line in serial:
            if line.startswith("wrong "):
                row = line[6:].rstrip()
                wrong[row] += 1
                middle = None
            elif line.startswith("bench "):
                match = re.fullmatch(r"bench (.+?) +([0-9]+\.[0-9]) +([0-9]+\.[0-9]) *", line)
                if not match:
                    errors.append("malformed: " + line)
                    continue
                row, best, middle = match.groups()
                middle = float(middle)
                if not float(best) <= middle < float("inf"):
                    errors.append("invalid timings: " + line)
            else:
                continue
            if row not in ROWS or row in rows:
                errors.append("unexpected or duplicate: " + row)
            rows[row] = middle
        missing = [row for row in ROWS if row not in rows]
        if missing:
            errors.append("missing: " + ", ".join(missing))
        if status != expected:
            reason = "timeout" if status == "timeout" else f"exit {status} (expected {expected})"
        elif errors:
            reason = "incomplete"
        elif taken > TAKEN:
            reason = "stolen"
        else:
            reason = None
        if "KERNELS" in os.environ or reason or None in rows.values():
            print(json.dumps({"round": round_number, "kernel": name, "again": again, "stolen": taken,
                              "exit": status, "serial": serial, "rejected": reason, "errors": errors,
                              "stderr": error.decode(errors="replace")}), file=sys.stderr, flush=True)
        if not reason:
            return rows, wrong, rejected
        rejected[reason] += 1
        if taken <= TAKEN:
            break
    return {}, wrong, rejected

def main():
    rounds = int(sys.argv[1]) if len(sys.argv) > 1 else 5
    picked = os.environ["KERNELS"].split(",") if "KERNELS" in os.environ else list(KERNELS)
    for name in picked:
        if name == "linux-ubuntu":
            KERNELS[name] = ("vmlinuz", LINUX)
        elif name.startswith(("bernel-", "linux-")):
            KERNELS.setdefault(name, (name, LINUX if name.startswith("linux-") else KERNELS["bernel"][1]))
    names = [n for n in picked if n in KERNELS and os.path.exists(os.path.join(OUT, KERNELS[n][0]))]
    if names != picked and "KERNELS" in os.environ:
        sys.exit("missing kernel images: " + ", ".join(n for n in picked if n not in names))
    if not names or rounds < 1 or len(set(names)) != len(names):
        sys.exit("need at least one round and distinct kernel images")
    got = {row: {n: [] for n in names} for row in ROWS}
    wrong = {n: collections.Counter() for n in names}
    rejected = {n: collections.Counter() for n in names}
    failed = collections.Counter()
    with tempfile.TemporaryDirectory() as d:
        os.chmod(d, 0o755)
        if any(KERNELS[n][0] == "gvisor/runsc" for n in names):
            subprocess.run(["cpio", "-id", "--quiet", "bench"], cwd=d, stdin=open(os.path.join(OUT, "programs.cpio"), "rb"), check=True)
        if "Unikraft" in names:
            subprocess.run(["sh", "-c", 'mkdir m && musl-gcc -static-pie -fPIE -O2 -w -o m/bench "$0" && cd m && echo bench | cpio --quiet -o -H newc > ../movable.cpio',
                            os.path.join(ROOT, "test/programs/bench.c")], cwd=d, check=True)
        for r in range(rounds):
            for i in range(len(names)):
                name = names[(r + i) % len(names)]
                rows, bad, skipped = run(name, d, r + 1)
                wrong[name].update(bad)
                rejected[name].update(skipped)
                if not rows:
                    failed[name] += 1
                print(f"round {r + 1} {name}: {len(rows)} rows, wrong {dict(bad)}, rejected {dict(skipped)}",
                      file=sys.stderr, flush=True)
                for row, middle in rows.items():
                    if middle is not None:
                        got[row][name].append(middle)
    for n in names:
        reasons = ", ".join(f"{reason} ×{total}" for reason, total in rejected[n].items()) or "none"
        print(f"- {n} | failed rounds {failed[n]}/{rounds} | wrong answers {sum(wrong[n].values())} "
              f"| rejected attempts {reasons}")
    print()
    print("| ns | " + " | ".join(names) + " |\n|---|" + "---:|" * len(names))
    for row, by in got.items():
        cells = []
        for n, samples in by.items():
            count = f"n={len(samples)}/{rounds}"
            if wrong[n][row]:
                cells.append(f"wrong ×{wrong[n][row]} ({count})")
                samples.clear()  # bars.py must not rank the successful subset.
            elif len(samples) == rounds:
                cells.append(f"{statistics.median(samples):.0f} ({min(samples):.0f} to {max(samples):.0f}, {count})")
            elif samples:
                cells.append(f"incomplete ({count})")
            else:
                cells.append(f"failed ({count})")
        print(f"| {row} | " + " | ".join(cells) + " |")
    with open(os.path.join(OUT, "rivals.json"), "w") as out:
        # If every kernel missed a round, no list tells bars.py how many were requested.
        if failed:
            got["rounds"] = rounds
        json.dump(got, out)
    if failed or any(wrong.values()):
        sys.exit("benchmark failed: incomplete rounds or wrong answers")

main()

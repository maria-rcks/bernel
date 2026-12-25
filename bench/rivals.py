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
done again, up to four times, whatever it said.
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
    """The middle of each row, or nothing, and how often it was done again."""
    for again in range(5):
        before = stolen()
        try:
            result = subprocess.run(command(name, dir), stdin=subprocess.DEVNULL, capture_output=True, timeout=60)
            done, error, status = result.stdout, result.stderr, result.returncode
        except subprocess.TimeoutExpired as e:
            done, error, status = e.stdout or b"", e.stderr or b"", "timeout"
        taken = stolen() - before
        if "KERNELS" in os.environ:
            print(json.dumps({"round": round_number, "kernel": name, "again": again, "stolen": taken,
                              "exit": status, "serial": done.decode(errors="replace").splitlines(),
                              "stderr": error.decode(errors="replace")}), file=sys.stderr, flush=True)
        if taken <= TAKEN:
            rows = re.findall(r"^bench (.+?) +([\d.]+) +([\d.]+)\s*$", done.decode(errors="replace").replace("\r", ""), re.M)
            return {n: float(middle) for n, _, middle in rows}, again
    return {}, 5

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
    got = collections.defaultdict(lambda: collections.defaultdict(list))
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
                rows, again = run(name, d, r + 1)
                print(f"round {r + 1} {name}: {len(rows)} rows, done again {again} times", file=sys.stderr, flush=True)
                for row, middle in rows.items():
                    got[row][name].append(middle)
    print("| ns | " + " | ".join(names) + " |\n|---|" + "---:|" * len(names))
    for row, by in got.items():
        cells = [f"{statistics.median(by[n]):.0f} ({min(by[n]):.0f} to {max(by[n]):.0f})" if by[n] else "-" for n in names]
        print(f"| {row} | " + " | ".join(cells) + " |")
    json.dump(got, open(os.path.join(OUT, "rivals.json"), "w"))

main()

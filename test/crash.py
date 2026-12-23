#!/usr/bin/env python3
"""Cuts the power at every write of a run of test/programs/disk.c, and looks at each disk that would leave.

QEMU logs every write and flush in order. For each cut this builds the disk from the writes before it. With --torn, of
the writes since the last finished flush only some arrive: all but one or two blocks, or a part chosen by chance. The
disk is full of old bytes at the start and small, so freed blocks are soon used again. Each disk must then
  - be repaired by `e2fsck -p` with nothing to say but that it replayed the journal and finished deleted files,
  - be clean for `e2fsck -fn` after that,
  - and hold everything that was synced, as Linux reads it.
With --bernel, bernel mounts and checks the disk first instead of e2fsck, and e2fsck and Linux look at what it left.

Needs root for loop mounts, so run it in a machine made for this.
"""
import argparse, collections, os, random, re, shutil, struct, subprocess, sys, tempfile, time
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BLOCK, MARK = 4096, 0x6b72616d
seen = collections.Counter()   # what the checker met, to know that the cuts reach the interesting moments
FINE = re.compile(r'recovering journal|Clearing orphaned inode|Truncating orphaned inode|^\S+: (clean|\d+/\d+ files)|^\s*$')

def record(a, work, kernel):
    """Run the steps on a new disk. Returns the disk before, and the log's entries."""
    disk, log = f'{work}/disk', f'{work}/log'
    # Not zeros: old bytes that show up in a file must be told from a hole.
    with open(disk, 'wb') as f: f.write(b'\x5aold data' * ((a.size << 20) // 9 + 1)); f.truncate(a.size << 20)
    # The last 64 KiB stay outside the file system, for the marks.
    subprocess.run(['mkfs.ext4', '-q', '-b', '4096', '-E', 'nodiscard', *a.mkfs.split(), disk, f'{(a.size << 10) - 64}k'], check=True)
    with open(disk, 'rb') as f:
        # mkfs clears what it discards, and then nothing old could ever show up.
        if f.read().count(b'old data') < a.size << 14: sys.exit('the old bytes are gone from the new disk')
    shutil.copyfile(disk, f'{work}/start')
    open(log, 'wb').close()
    os.truncate(log, 0)
    drive = ['-blockdev', f'driver=file,node-name=d,filename={disk}', '-blockdev', f'driver=file,node-name=l,filename={log}',
             '-blockdev', 'driver=blklogwrites,node-name=w,file=d,log=l,log-sector-size=512', '-device', 'virtio-blk-pci,drive=w']
    args = f'-- crash {a.steps} {a.seed}'
    machine = ['qemu-system-x86_64', '-nodefaults', '-no-user-config', '-no-reboot', '-display', 'none', '-serial', 'stdio', '-machine', 'q35',
               '-accel', 'kvm', '-cpu', 'host', '-smp', str(a.cpus), '-m', '512M', '-initrd', f'{HERE}/out/programs.cpio']
    if kernel == 'linux': machine += ['-kernel', f'{HERE}/out/vmlinuz', '-append', f'console=ttyS0 quiet loglevel=0 panic=-1 rdinit=/disk {args}']
    else: machine += ['-device', 'isa-debug-exit,iobase=0xf4,iosize=0x04', '-kernel', f'{HERE}/out/bernel', '-append', f'init=/disk {args}']
    r = subprocess.run(machine + drive, stdin=subprocess.DEVNULL, capture_output=True, timeout=120)
    text = r.stdout.decode(errors='replace')
    if f'steps done {a.steps}' not in text: sys.exit('the run itself failed:\n' + text[-3000:] + r.stderr.decode(errors='replace')[-2000:])
    return entries(log)

def entries(log):
    out, data = [], open(log, 'rb').read()
    magic, version, count, sector = struct.unpack_from('<QQQI', data)
    assert magic == 0x6a736677736872 and sector == 512, 'not a log of writes'
    at = 512
    for _ in range(count):
        where, n, flags, _ = struct.unpack_from('<QQQQ', data, at)
        at += 512
        has_data = n and not flags & 4
        out.append((where * 512, data[at:at + n * 512] if has_data else b'', flags))
        if has_data: at += n * 512
    return out

def marks(log, size):
    """After each entry: the latest step whose mark was written by then."""
    last, out = 0, []
    for where, data, _ in log:
        if where == (size << 20) - BLOCK and len(data) >= 16:
            magic, n = struct.unpack_from('<QQ', data)
            if magic == MARK: last = n
        out.append(last)
    return out

def run(*args, timeout=60):
    r = subprocess.run(args, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=timeout)
    return r.returncode, r.stdout.decode(errors='replace')

def look(a, image, step, bernel):
    """What is wrong with a disk that was cut after `step` was safe: a list of lines."""
    wrong = []
    if bernel:
        code, text = run('env', f'DISK={image}', 'CPUS=1', 'MEM=256M', f'ARCHIVE={HERE}/out/programs.cpio', f'{HERE}/tools/run.sh', 'init=/disk', '--', 'check', str(step), str(a.seed))
        if code != 33 or f'check after step {step}: wrong 0' not in text: wrong.append(f'bernel, exit {code}:\n' + '\n'.join(x for x in text.splitlines() if ' to 0x' not in x)[-1500:])
    else:
        code, text = run('e2fsck', '-p', image)
        odd = [x for x in text.splitlines() if not FINE.search(x)]
        if code > 1 or odd: wrong.append(f'e2fsck -p, exit {code}:\n' + '\n'.join(odd or [text])[:1500])
    code, text = run('e2fsck', '-fn', image)
    if code: wrong.append(f'e2fsck -fn, exit {code}:\n' + text[:1500])
    at = image + '.at'
    os.mkdir(at)
    code, text = run('sudo', 'mount', '-o', 'loop,ro', image, at)
    if code: wrong.append('Linux mount: ' + text)
    else:
        code, text = run('sudo', f'{HERE}/out/disk', at, 'check', str(step), str(a.seed))
        for what in ('gone', 'there'): seen[what] += f'deleting' in text and f': {what}\n' in text
        if code or 'wrong 0' not in text: wrong.append(f'Linux reads, exit {code}:\n' + text[:1500])
        run('sudo', 'umount', at)
    os.rmdir(at)
    return wrong

def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('--steps', type=int, default=60)
    p.add_argument('--seed', type=int, default=1)
    p.add_argument('--size', type=int, default=32, help='MiB')
    p.add_argument('--cpus', type=int, default=2)
    p.add_argument('--mkfs', default='-J size=4', help='more options for mkfs.ext4')
    p.add_argument('--torn', action='store_true')
    p.add_argument('--bernel', action='store_true')
    p.add_argument('--kernel', default='bernel', choices=['bernel', 'linux'], help='who does the steps')
    p.add_argument('--cuts', type=int, default=0, help='only so many, spread evenly; 0 for every write')
    p.add_argument('--jobs', type=int, default=os.cpu_count())
    p.add_argument('--time', type=int, default=50, help='stop after so many seconds and say how far it got')
    p.add_argument('--keep', help='a folder for the first disks that are wrong')
    a = p.parse_args()
    begun = time.time()
    with tempfile.TemporaryDirectory(dir='/dev/shm') as work:
        log = record(a, work, a.kernel)
        known = marks(log, a.size)
        state = bytearray(open(f'{work}/start', 'rb').read())
        # Cuts before the first step is done say little: there, only being repairable counts.
        cuts = [(i, 0) for i, (_, data, _) in enumerate(log) if data] + [(len(log), 0)]
        # The moment before a flush is done is when the most can be lost, so it gets several tries.
        if a.torn: cuts = sorted(cuts + [(i, k) for i, (_, _, flags) in enumerate(log) if flags & 1 for k in range(6)])
        total = len(cuts)
        if a.cuts and a.cuts < total: cuts = [cuts[i * total // a.cuts] for i in range(a.cuts)]
        print(f'{len(log)} writes and flushes, {total} places to cut, {known[-1]} steps; recorded in {time.time() - begun:.0f} s', flush=True)
        # Writes that a finished flush made safe, as the image that all later cuts start from.
        flushed = [0] * (len(log) + 1)
        for i, (_, _, flags) in enumerate(log): flushed[i + 1] = i + 1 if flags & 1 else flushed[i]
        wrong, done = 0, 0
        applied = 0
        def apply(to, i, lost=()):
            where, data, _ = log[i]
            for o in range(0, len(data), BLOCK):
                if (i, o) not in lost: to(where + o, data[o:o + BLOCK])
        def losses(base, cut, turn):
            """Which blocks of the writes base..cut never arrive."""
            some = random.Random((a.seed * 1000003 + cut) * 8 + turn)
            late = [(i, o) for i in range(base, cut) for o in range(0, len(log[i][1]), BLOCK)]
            if not late: return set()
            if some.random() < 0.6: return set(some.sample(late, min(len(late), some.choice([1, 1, 2]))))
            share = some.choice([0.2, 0.5, 0.9])
            return {x for x in late if some.random() < share}
        def one(cut, turn, disk):
            image = f'{work}/{cut}-{turn}.img'
            with open(image, 'wb') as f: f.write(disk)
            step = known[cut - 1] if cut else 0
            try: r = look(a, image, step, a.bernel)
            except subprocess.TimeoutExpired as e: r = [f'no end after {e.timeout} s: {e.cmd[:4]}']
            if r and a.keep:
                os.makedirs(a.keep, exist_ok=True)
                if len(os.listdir(a.keep)) < 5: shutil.copyfile(image, f'{a.keep}/cut{cut}.img')
            os.unlink(image)
            return cut, step, r
        with ThreadPoolExecutor(a.jobs) as pool:
            waiting = []
            def take(f):
                nonlocal wrong, done
                cut, step, r = f.result()
                done += 1
                if r:
                    wrong += 1
                    if wrong <= 5: print(f'WRONG cut {cut} of {len(log)} after step {step}:\n  ' + '\n'.join(r).replace('\n', '\n  '), flush=True)
            for cut, turn in cuts:
                if time.time() - begun > a.time: break
                base = flushed[cut] if a.torn else cut
                def keep(at, b): state[at:at + len(b)] = b
                while applied < base: apply(keep, applied); applied += 1
                disk = bytearray(state)
                def add(at, b): disk[at:at + len(b)] = b
                if a.torn:
                    lost = losses(base, cut, turn)
                    for i in range(base, cut): apply(add, i, lost)
                waiting.append(pool.submit(one, cut, turn, disk))
                while len(waiting) > a.jobs * 2: take(waiting.pop(0))
            for f in waiting: take(f)
        print(f'cut {done} of {total} places{", with only some of the last writes" if a.torn else ""}, wrong {wrong}, in {time.time() - begun:.0f} s; in the middle of deleting a file: still there {seen["there"]}, gone {seen["gone"]}')
        sys.exit(1 if wrong else 0)

main()

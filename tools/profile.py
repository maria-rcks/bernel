#!/usr/bin/env python3
"""Shows where bernel spends its time, without changing it: QEMU says many times a second where each processor is.

    ARCHIVE=... DISK=... tools/profile.py [-n functions] [-r text] init=/fsbench -- ext4 10 16 1 b

The rest is what tools/run.sh takes. When the program prints lines that begin with "row", as test/programs/fsbench.c
does, each row gets a list of its own; -r shows only rows with that text. Processors that sleep are left out, and their
share is given. Asking stops a processor for some microseconds, so times under it are not to be trusted.
"""
import argparse, bisect, collections, json, os, re, socket, subprocess, sys, tempfile, threading, time
here = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
p.add_argument('-n', type=int, default=14)
p.add_argument('-r', default='')
p.add_argument('rest', nargs=argparse.REMAINDER)
a = p.parse_args()
names = []
for line in subprocess.run(['llvm-nm', '-n', f'{here}/out/bernel'], capture_output=True, text=True).stdout.splitlines():
    at, kind, name = line.split()
    if kind in 'tT': names.append((int(at, 16), re.sub(r'\$[0-9a-f]+(\..*)?$', '', re.sub(r'^blood\$[^.$]*\$?\.?', '', name))))
starts = [x for x, _ in names]
def where(at): return names[bisect.bisect(starts, at) - 1][1] if at >> 63 else 'the program'

sock = tempfile.mktemp(dir='/dev/shm')
env = dict(os.environ, QEMU_MORE=os.environ.get('QEMU_MORE', '') + f' -qmp unix:{sock},server=on,wait=off')
run = subprocess.Popen([f'{here}/tools/run.sh', *a.rest], env=env, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
row, counts, idle, lock = [''], collections.defaultdict(collections.Counter), collections.Counter(), threading.Lock()
pending = collections.Counter(); asleep = [0]
def sample():
    s = socket.socket(socket.AF_UNIX)
    for _ in range(200):
        try: s.connect(sock); break
        except OSError: time.sleep(0.01)
    f = s.makefile('rw')
    def ask(**k):
        f.write(json.dumps(k) + '\n'); f.flush()
        while True:
            r = json.loads(f.readline())
            if 'return' in r or 'error' in r: return r
    f.readline(); ask(execute='qmp_capabilities')
    while True:
        text = ask(execute='human-monitor-command', arguments={'command-line': 'info registers -a'})['return']
        with lock:
            for m in re.finditer(r'RIP=([0-9a-f]+) .*?HLT=(\d)', text):
                if m[2] == '1': asleep[0] += 1
                else: pending[where(int(m[1], 16))] += 1
def quiet():
    try: sample()
    except Exception: pass
threading.Thread(target=quiet, daemon=True).start()
def show(title):
    with lock: c, z = collections.Counter(pending), asleep[0]; pending.clear(); asleep[0] = 0
    n = sum(c.values())
    if a.r not in title or not n: return
    print(f'{title}\n    {n} samples, processors asleep {z * 100 // (n + z)}%')
    for name, k in c.most_common(a.n): print(f'    {k * 100 / n:5.1f}%  {name}')
for line in run.stdout:
    line = line.decode(errors='replace').rstrip()
    if line.startswith('row '): show(line)
    elif re.search('panic|FAILED|  at |  from ', line): print(line)
show('the rest')
run.wait()
try: os.unlink(sock)
except OSError: pass

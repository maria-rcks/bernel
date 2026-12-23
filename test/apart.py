#!/usr/bin/env python3
"""Programs with page tables of their own, the defense against Meltdown, forced on whatever processor this is. Run
tools/build.sh and tools/archive.sh first. About a minute.

1. Every place in the entry code that boot may overwrite holds what it should, before and after.
2. Seen from outside, through QEMU's monitor, a running program's tables don't reach the kernel's memory.
3. An NMI at any moment ends in a panic that can be read, also between the two tables.
4. So does a panic while other processors are still starting.
"""
import sys
# This folder has a typing.py, which is not Python's.
sys.path.pop(0)
import collections, json, os, random, re, socket, struct, subprocess, tempfile, threading, time

os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
TMP = tempfile.mkdtemp(prefix='apart-')
failed = 0
names = {l.split()[2]: int(l.split()[0], 16) for l in subprocess.run(['llvm-nm', 'out/bernel'], capture_output=True, text=True, check=True).stdout.splitlines() if len(l.split()) == 3}


def say(ok, text):
    global failed
    failed += not ok
    print(('ok   ' if ok else 'FAIL ') + text, flush=True)


def places():
    b = open('out/bernel', 'rb').read()
    first, count = struct.unpack_from('<Q', b, 32)[0], struct.unpack_from('<H', b, 56)[0]
    parts = [struct.unpack_from('<IIQQQQQQ', b, first + i * 56) for i in range(count)]
    def at(va, n): return next(b[o + va - v:][:n] for t, _, o, v, _, size, _, _ in parts if t == 1 and v <= va < v + size)
    inside = lambda va: names['k_entry'] <= va < names['k_entry_end']
    a, seen, ok = names['k_smap_sites'], collections.Counter(), True
    while a < names['k_smap_sites_end']:
        e = at(a, 16)
        va, new, kind = struct.unpack('<Q', e[:8])[0], e[8:15], e[15]
        if kind in (1, 3): ok &= at(va, 7) == b'\x0f\x1f\x80\0\0\0\0'
        else: ok &= at(va, 3) == b'\x0f\x1f\x00'
        if kind == 0: ok &= new[:3] in (b'\x0f\x01\xcb', b'\x0f\x01\xca')
        if kind == 1: ok &= new[:3] == b'\x0f\x00\x2d' and va + 7 + struct.unpack('<i', new[3:])[0] == names['k_data_selector']
        if kind == 2: ok &= new[:3] == b'\x0f\xae\xe8'
        if kind == 3: ok &= new[:1] == b'\xe9' and inside(va) and inside(va + 5 + struct.unpack('<i', new[1:5])[0])
        seen[kind] += 1
        a += 16
    say(ok and set(seen) == {0, 1, 2, 3}, f'places to overwrite: {dict(seen)}')


def start(name, options, program, cpus=1, memory='512M'):
    sock = f'{TMP}/{name}'
    e = {**os.environ, 'CPUS': str(cpus), 'MEM': memory, 'ARCHIVE': 'out/programs.cpio', 'QEMU_MORE': f'-qmp unix:{sock},server=on,wait=off'}
    p = subprocess.Popen(['tools/run.sh', *options.split(), *program], env=e, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    return p, sock


class Monitor:
    def __init__(self, path):
        end = time.time() + 10
        while True:
            try:
                self.s = socket.socket(socket.AF_UNIX)
                self.s.connect(path)
                break
            except OSError:
                if time.time() > end: raise
                time.sleep(.05)
        self.f = self.s.makefile('rw')
        self.f.readline()
        self('qmp_capabilities')

    def __call__(self, what, **args):
        self.f.write(json.dumps({'execute': what, 'arguments': args}) + '\n')
        self.f.flush()
        while True:
            r = json.loads(self.f.readline())
            if 'return' in r or 'error' in r: return r.get('return')

    def line(self, text): return self('human-monitor-command', **{'command-line': text})


def outside():
    where = {'all memory': 0xffff800001000000, 'data': names['k_vars'], 'code': names['bn_main'], 'entry': names['k_entry']}
    for name, options, wanted in (('shared', '', {'all memory', 'data', 'code', 'entry'}), ('apart', 'defend=all', {'entry'})):
        p, sock = start(name, options, ['init=/bin/busybox', '--', 'awk', 'BEGIN{for(;;)i=i+1}'])
        q = Monitor(sock)
        time.sleep(2)
        looks, reached = 0, collections.Counter()
        for _ in range(400):
            q('stop')
            # In a program: its code segment, with the lowest rights.
            if re.search(r'^CS =002b', q.line('info registers'), re.M):
                looks += 1
                for w, a in where.items(): reached[w] += 'annot' not in q.line(f'x /1gx {a:#x}')
            q('cont')
            if looks == 40: break
        q.f.write('{"execute":"quit"}\n'); q.f.flush(); p.wait()
        say(looks == 40 and {w for w in where if reached[w]} == wanted and all(reached[w] == 40 for w in wanted), f'{name} tables: in {looks} looks a program could reach {dict(+reached)}')


def nmi():
    where, good, lock = collections.Counter(), [0], threading.Lock()
    # Two million bytes, each read and written by itself: several seconds of nothing but system calls.
    def one(i):
        p, sock = start(f'nmi{i}', 'quiet defend=all', ['init=/bin/busybox', '--', 'dd', 'if=/bin/busybox', 'of=/copy', 'bs=1'], 2, '256M')
        q = Monitor(sock)
        time.sleep(.5 + random.random() * .5)
        q('inject-nmi')
        try: out = p.communicate(timeout=10)[0].decode('latin1')
        except subprocess.TimeoutExpired:
            p.kill()
            out = ''
        at = re.search(r'^  at \S+ ?(\S*)', out, re.M)
        with lock:
            good[0] += p.returncode == 35 and 'NMI, vector 2' in out and 'again while' not in out
            if at: where[at[1].split('+')[0] or 'a program'] += 1
    for r in range(10):
        ts = [threading.Thread(target=one, args=(r * 4 + j,)) for j in range(4)]
        for t in ts: t.start()
        for t in ts: t.join()
    say(good[0] == 40, f'{good[0]} of 40 NMIs ended in a panic to read; they hit {dict(where.most_common(6))}')


def early():
    ends, lock = collections.Counter(), threading.Lock()
    def some():
        for _ in range(50):
            p, _s = start(f'early{threading.get_ident()}', 'die=text defend=all', [], 6, '256M')
            out = p.communicate()[0]
            with lock: ends[(p.returncode, b'boot_common' in out)] += 1
    ts = [threading.Thread(target=some) for _ in range(6)]
    for t in ts: t.start()
    for t in ts: t.join()
    say(set(ends) == {(35, True)}, f'{ends[(35, True)]} of 300 panics during the start were printed whole')


places()
outside()
nmi()
early()
sys.exit(bool(failed))

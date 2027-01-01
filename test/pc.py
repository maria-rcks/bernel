#!/usr/bin/env python3
"""Starts bernel from its USB stick on virtual PCs, as a real one would: types on them, looks at what they print, and compares
what was written afterwards. Run tools/build.sh and tools/archive.sh first. Needs what tools/stick.sh and tools/pc.sh need.

    test/pc.py [type] [signs] [plug] [power] [look] [odd]        default: all of them, about three minutes
    MICROCODE=FILE test/pc.py microcode                  with a file of Intel's for signature 0x506e3 (06-5e-03)

Pictures and the text of each machine stay in out/pc/.
"""
import sys
# This folder has a typing.py, which is not Python's.
sys.path.pop(0)
import hashlib, json, os, re, shutil, signal, socket, struct, subprocess, tempfile, threading, time

os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
OUT = 'out/pc'
TMP = tempfile.mkdtemp(prefix='pc-')
failed = 0
said = threading.Lock()


def say(ok, text, more=''):
    global failed
    with said:
        failed += not ok
        print(('ok   ' if ok else 'FAIL ') + text + ('' if ok or not more else '\n' + more), flush=True)


class Qmp:
    """QEMU's own way to be told things."""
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
            if 'return' in r: return r['return']
            if 'error' in r: raise RuntimeError(f'{what}: {r["error"]["desc"]}')


KEYS = {' ': 'spc', '\n': 'ret', '/': 'slash', '-': 'minus', '.': 'dot', ';': 'semicolon', '=': 'equal', '|': 'shift+backslash',
        '$': 'shift+4', '(': 'shift+9', ')': 'shift+0', '!': 'shift+1', '+': 'shift+equal', '?': 'shift+slash'}


def keys(text): return [KEYS.get(c) or ('shift+' + c.lower() if c.isupper() else c) for c in text]


def machine(name, steps, env={}, args=[], has=(), hasnt=('panic',), exit=None, limit=50):
    """One PC. Steps: ('wait', text) ('sleep', s) ('type', text) ('keys', [names]) ('shot',) ('do', command, {arguments}).
    With `exit` it must end by itself with that status."""
    text, sock = f'{OUT}/{name}.txt', f'{TMP}/{name}'
    open(text, 'w').close()
    e = {**os.environ, 'SERIAL': f'file:{text}', **{k: str(v) for k, v in env.items()}}
    p = subprocess.Popen(['tools/pc.sh', '-qmp', f'unix:{sock},server=on,wait=off', *args], env=e, stdin=subprocess.DEVNULL,
                         stdout=open(f'{OUT}/{name}.err', 'w'), stderr=subprocess.STDOUT, start_new_session=True)
    read = lambda: open(text, 'rb').read().decode('latin1')
    begun, wrong = time.time(), []
    try:
        q = Qmp(sock)
        for what, *a in steps:
            if what == 'wait':
                while a[0] not in read():
                    if time.time() - begun > limit or p.poll() is not None: raise RuntimeError(f'never said {a[0]!r}')
                    time.sleep(.05)
            if what == 'sleep': time.sleep(a[0])
            if what in ('type', 'keys'):
                for k in keys(a[0]) if what == 'type' else a[0]:
                    q('send-key', keys=[{'type': 'qcode', 'data': x} for x in k.split('+')], **{'hold-time': 20})
                    time.sleep(.06)
            if what == 'shot': q('screendump', filename=os.path.abspath(f'{OUT}/{name}.png'), format='png')
            if what == 'do': q(a[0], **(a[1] if len(a) > 1 else {}))
        if exit is None:
            q('quit')
            p.wait(timeout=10)
    except Exception as x: wrong.append(str(x) or repr(x))
    if exit is not None and not wrong:
        try:
            got = p.wait(timeout=max(1, limit - (time.time() - begun)))
            if got != exit: wrong.append(f'exit {got}, wanted {exit}')
        except subprocess.TimeoutExpired: wrong.append('it never ended')
    if p.poll() is None:
        os.killpg(p.pid, signal.SIGKILL)
        p.wait()
    t = read()
    wrong += [f'missing {w!r}' for w in has if w not in t] + [f'says {w!r}' for w in hasnt if w in t]
    tail = '\n'.join('     | ' + l for l in t.replace('\r', '').split('\n')[-14:])
    say(not wrong, f'{name} ({time.time() - begun:.0f} s)' + ('' if not wrong else ': ' + '; '.join(wrong)), tail)


def together(*jobs):
    """Machines at the same time. More than five or so make each other late."""
    ts = [threading.Thread(target=machine, args=(j.pop('name'), j.pop('steps')), kwargs=j) for j in jobs]
    for t in ts: t.start()
    for t in ts: t.join()


def stick(name, options=None, archive='out/programs.cpio', **more):
    path = f'{TMP}/{name}.img'
    e = {**os.environ, 'IMAGE': path, 'ARCHIVE': archive, **more}
    if options is not None: e['OPTIONS'] = options
    subprocess.run(['tools/stick.sh'], env=e, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    return path


SHELL = 'init=/bin/busybox -- setsid -c /bin/busybox sh'
RESET = ('do', 'set-action', {'reboot': 'reset'})


def typing():
    i = stick('shell', 'quiet ' + SHELL)
    steps = [('wait', '# '), ('sleep', 2), ('type', 'echo Hello from the keyboard'), ('keys', ['backspace']), ('type', 'D!\n'), ('wait', 'Hello from the keyboarD!\r\n'),
             ('type', 'seq 1 200 | wc -l; echo sum=$((40+2))\n'), ('wait', 'sum=42'), ('type', 'sleep 50\n'), ('sleep', .5), ('keys', ['ctrl+c']), ('sleep', .3),
             ('type', 'echo back $?\n'), ('wait', 'back 130'), ('keys', ['up', 'ret']), ('wait', 'back 0'), ('shot',)]
    one = lambda n, **e: dict(name='type-' + n, env={'IMAGE': i, **e}, steps=steps)
    # Old controllers of 32 bits, with memory past 4 GiB: their keyboards still work.
    old = {'IMAGE': stick('shell-32', 'quiet usb=32 ' + SHELL), 'MEM': '5G'}
    together(dict(name='type-32-bits', env=old, steps=steps), dict(name='type-32-bits-hub', env={**old, 'KEYBOARD': 'hub'}, steps=steps))
    together(one('usb'), one('hub', KEYBOARD='hub'), one('ps2', KEYBOARD='ps2'), one('one-processor', CPUS=1), one('emulated', ACCEL='tcg', CPUS=2))
    # The first keys come with the prompt itself: none may be lost while devices are still being set up.
    soon = lambda n, **e: dict(name='soon-' + n, env={'IMAGE': i, **e}, steps=[('wait', '# '), ('type', 'echo typed=$((20+3))\n'), ('wait', 'typed=23')], limit=30)
    # With more memory the boot program puts the first files higher than a direct start can: they have to be found there too.
    together(soon('usb'), soon('hub', KEYBOARD='hub'), one('4-gb', MEM='4G'))
    # From when the keyboard works, while the stick is still being set up, and beside a stick that never answers a read.
    e = {'IMAGE': stick('shell-loud', SHELL)}
    text = 'echo typed=$((20+3))\n'
    dead = ['-blockdev', 'null-co,node-name=dead,size=67108864,latency-ns=12000000000', '-device', 'usb-bot,id=bot,bus=usb.0,port=4',
            '-device', 'scsi-hd,bus=bot.0,lun=0,drive=dead,cyls=8,heads=64,secs=32']
    down = lambda k, d: ('do', 'input-send-event', dict(events=[dict(type='key', data=dict(down=d, key=dict(type='qcode', data=k)))]))
    ready = [('wait', 'USB keyboard'), ('sleep', .1)]
    again = lambda w: [('keys', ['ctrl+u']), ('type', f'echo {w}\n'), ('wait', f'\r\n{w}')]
    held = [('wait', '# '), ('sleep', 1), down('a', True), ('wait', 'a' * 40), down('a', False), ('sleep', .3), *again('over')]
    # Unplugged with a key and shift down: nothing may go on typing.
    pulled = [('wait', '# '), ('sleep', 1), ('do', 'device_add', dict(driver='usb-kbd', id='k', bus='usb.0', port='3')), ('sleep', 1.5), down('shift', True), down('b', True), ('wait', 'B' * 9),
              ('do', 'device_del', {'id': 'k'}), ('sleep', 1.5), down('b', False), down('shift', False), *again('quiet')]
    together(dict(name='early', env=e, steps=ready + [('type', text), ('wait', 'typed=23')]), dict(name='early-dead-stick', env=e, args=dead, steps=ready + [('type', text), ('wait', 'typed=23')]),
             dict(name='held', env=e, steps=held), dict(name='pulled', env={**e, 'KEYBOARD': 'ps2'}, steps=pulled))


def plug():
    i = stick('plug', 'quiet ' + SHELL)
    add = lambda n, driver='usb-kbd', **k: ('do', 'device_add', dict(driver=driver, id=n, bus='usb.0', **k))
    def rounds(n, **port):
        s = []
        for k in range(n): s += [add(f'k{k}', **port), ('sleep', 1.6), ('type', f'echo {"abcde"[k] * 3}\n'), ('wait', f'\r\n{"abcde"[k] * 3}'), ('do', 'device_del', {'id': f'k{k}'}), ('sleep', .5)]
        return s
    start = [('wait', '# '), ('sleep', 1)]
    hub = add('h', 'usb-hub', port='3')
    pulled = [add('k9', port='3.4'), ('sleep', 1.6), ('do', 'device_del', {'id': 'h'}), ('sleep', .7), hub, ('sleep', 1.5), add('kx', port='3.1'), ('sleep', 1.6), ('type', 'echo again\n'), ('wait', '\r\nagain')]
    together(dict(name='plug', env={'IMAGE': i, 'KEYBOARD': 'ps2'}, steps=start + rounds(5)),
             dict(name='plug-hub', env={'IMAGE': i, 'KEYBOARD': 'ps2'}, steps=start + [hub, ('sleep', 1.5)] + rounds(4, port='3.2') + pulled))


def signs():
    """What systemctl and tree draw with shows as itself, lines connect, and a character without a drawing or cut off is a box."""
    drawn = '●○×→←↑↓↻↺•…✓°█─│┌┐└┘├┤┬┴┼'
    i = stick('signs', 'quiet stay init=/bin/busybox -- echo A' + drawn + '☃\udcf0A')
    machine('signs', [('wait', 'all ok'), ('sleep', .5), ('shot',), ('do', 'screendump', dict(filename=f'{TMP}/signs.ppm', format='ppm'))], env={'IMAGE': i})
    f = open(f'{TMP}/signs.ppm', 'rb').read()
    width, height = map(int, f.split(b'\n', 3)[1].split())
    dots = f[-width * height * 3:]
    size = max(1, min(width // 480, height // 360))
    def place(column, row):
        lit = lambda x, y: dots[((row * 10 + y) * size * width + (column * 6 + x) * size) * 3] > 60
        return tuple(''.join('#' if lit(x, y) else ' ' for x in range(6)) for y in range(10))
    lines = [[place(c, r) for c in range(len(drawn) + 4)] for r in range(height // size // 10)]
    line = next((l for l in lines if l[0] == l[-1] and len(set(l)) > 20), None)
    if line is None: return say(False, 'signs: the line is on the screen')
    of = dict(zip(drawn, line[1:]))
    say(len(set(of.values()) | {line[0], line[-2]}) == len(drawn) + 2 and line[-3] == line[-2], 'signs: each looks different, and only those without a drawing are boxes')
    right, left = {of[c][4][5] for c in '─┌└├┬┴┼'}, {of[c][4][0] for c in '─┐┘┤┬┴┼'}
    down, up = {of[c][9][2] for c in '│┌┐├┤┬┼'}, {of[c][0][2] for c in '│└┘├┤┴┼'}
    say(right == left == down == up == {'#'}, 'signs: lines go on from one place to the next')


def power():
    hello, shell, dies = stick('hello', 'init=/hello'), stick('shell2', SHELL), stick('dies', 'die=panic')
    late = stick('dies-again', 'die=panic panic=1')
    one = lambda n, i, steps, **k: dict(name='power-' + n, env={'EXIT': '', 'IMAGE': i, **k.pop('env', {})}, steps=steps, **k)
    together(one('off', hello, [], exit=0), one('off-emulated', hello, [], exit=0, env={'ACCEL': 'tcg'}),
             one('restart', shell, [RESET, ('wait', '# '), ('sleep', 1.5), ('type', 'busybox reboot -f\n'), ('wait', 'the last run ended well')]),
             one('cut', shell, [RESET, ('wait', '# '), ('sleep', .5), ('do', 'system_reset'), ('wait', 'the last run stopped without a word')]))
    together(one('panic', dies, [RESET, ('wait', 'bn_run'), ('sleep', .5), ('do', 'system_reset'), ('wait', 'the last run ended in a panic:'), ('wait', '\n    panic on processor 0: asked to')], hasnt=()),
             one('panic-restarts', late, [RESET, ('wait', 'the last run ended in a panic:')], hasnt=()))


DONE = [('wait', 'DONE.'), ('sleep', .4), ('shot',)]
GOOD = 'report is on the stick'
CARD = ['-netdev', 'user,id=e', '-device', 'e1000e,netdev=e']


def look():
    """What the stick for a real PC does, and that it writes nothing but its own report."""
    digest = lambda p: hashlib.md5(open(p, 'rb').read()).hexdigest()
    base = stick('look')
    drive = {'nvme': lambda d: ['-drive', f'file={d},if=none,id=n,format=raw', '-device', 'nvme,serial=NVME-1,drive=n'],
             'sata': lambda d: ['-drive', f'file={d},if=none,id=s,format=raw', '-device', 'ide-hd,bus=ide.1,serial=SATA-1,drive=s']}
    pulled = [('do', 'set_link', dict(name='e', up=False))]
    cases = {'full': (dict(VIDEO='VGA,edid=on,xres=1920,yres=1080', CPUS=8, MEM='4G'), ['nvme', 'sata'], CARD, [], ['1000 Mbit/s']),
             'no-cable': ({}, [], CARD, pulled, ['no cable']), 'hub': (dict(KEYBOARD='hub', CPUS=2), ['sata'], [], [], []),
             'emulated': (dict(ACCEL='tcg'), ['nvme'], [], [], [])}
    jobs, disks, sticks = [], {}, {}
    for n, (env, kinds, more, first, has) in cases.items():
        sticks[n], args = f'{TMP}/look-{n}.img', list(more)
        shutil.copy(base, sticks[n])
        for k in kinds:
            d = f'{TMP}/{n}-{k}.disk'
            with open(d, 'wb') as f:
                for _ in range(80): f.write(os.urandom(1 << 20))
            disks[d] = digest(d)
            args += drive[k](d)
        jobs.append(dict(name='look-' + n, env={**env, 'IMAGE': sticks[n], 'SNAPSHOT': 'off', 'EXIT': ''}, args=args, steps=first + DONE, has=[GOOD] + has, hasnt=['  NO  ', 'panic']))
    together(*jobs)
    for d, x in disks.items(): say(digest(d) == x, 'untouched: ' + os.path.basename(d))
    def report(image):
        subprocess.run(['mcopy', '-n', '-o', '-i', image + '@@1M', '::/bernel/report.txt', image + '.txt'], check=True)
        return open(image + '.txt', 'rb').read()
    a, r0 = open(base, 'rb').read(), report(base)
    at = a.find(r0[:4096])
    for n, s in sticks.items():
        b, r = open(s, 'rb').read(), report(s)
        changed = [i for i in range(0, len(a), 512) if a[i:i + 512] != b[i:i + 512]]
        say(bool(changed) and all(at <= i < at + len(r0) for i in changed) and len(r) == len(r0) and r[:31] == r0[:31] and b'looking at this machine' in r,
            f'stick of {n}: {len(changed)} sectors changed, all of them its report')


def odd():
    i = stick('odd')
    def one(n, args=[], has=[], **env): return dict(name='odd-' + n, env={'IMAGE': i, 'EXIT': '', **env}, args=args, steps=DONE, has=[GOOD] + has, hasnt=['  NO  ', 'panic'])
    together(one('sockets', ['-smp', '8,sockets=2,cores=2,threads=2'], ['8 of 8']), one('no-x2apic', CPU_FLAGS=',-x2apic'), one('no-deadline', CPU_FLAGS=',-tsc-deadline'),
             one('iommu', ['-device', 'intel-iommu']))
    together(one('no-huge-pages', CPU_FLAGS=',-pdpe1gb', MEM='9G'), one('two-controllers', ['-device', 'nec-usb-xhci,id=two', '-device', 'usb-kbd,bus=two.0'], ['2 controllers, 2 keyboards']),
             one('small', MEM='256M', CPUS=1), one('old', ACCEL='tcg', CPUS=2, CPU_FLAGS=',-x2apic,-tsc-deadline,-pdpe1gb,-smap,-smep,-fsgsbase'))
    together(one('32', CPUS=32, MEM='3G', has=['32 of 32']), one('4k', VIDEO='VGA,edid=on,xres=3840,yres=2160,vgamem_mb=64'), one('800x600', VIDEO='VGA,edid=on,xres=800,yres=600'),
             # Without ACPI's timer, and no KVM that says how fast the clock is.
             one('timer-chip', ACCEL='tcg', CPUS=2, IMAGE=stick('odd-chip', 'look clock=chip init=/bin/sh -- /script.sh a b')))


def microcode():
    """The right update is chosen from a file with several, and a damaged or cut one never. Only a real processor can load it."""
    f = open(os.environ['MICROCODE'], 'rb').read()
    number, broken = hex(struct.unpack_from('<I', f, 4)[0]), bytearray(f)
    broken[5000] ^= 1
    other = bytearray(f)
    # The same update for another processor: another signature, and the sum still right.
    struct.pack_into('<I', other, 12, 0x906e9)
    struct.pack_into('<I', other, 16, (struct.unpack_from('<I', f, 16)[0] + 0x506e3 - 0x906e9) & 0xffffffff)
    jobs = []
    for n, b, has, hasnt in (('right', bytes(other) + f, [f'the stick has {number})', 'programs apart from the kernel'], []), ('damaged', bytes(broken), [], ['the stick has']),
                             ('cut', f[:3000], [], ['the stick has']), ('other', bytes(other), [], ['the stick has'])):
        open(f'{TMP}/{n}.bin', 'wb').write(b)
        jobs.append(dict(name='microcode-' + n, env={'IMAGE': stick(n, MICROCODE=f'{TMP}/{n}.bin'), 'ACCEL': 'tcg', 'EXIT': '', 'CPU_FLAGS': ',vendor=GenuineIntel,family=6,model=94,stepping=3'}, steps=DONE, has=has, hasnt=['panic'] + hasnt))
    together(*jobs)


SETS = {'type': typing, 'signs': signs, 'plug': plug, 'power': power, 'look': look, 'odd': odd, 'microcode': microcode}
if __name__ == '__main__':
    os.makedirs(OUT, exist_ok=True)
    try:
        # Once alone, so the boot program is built before several sticks want it.
        stick('first', '')
        for s in sys.argv[1:] or [s for s in SETS if s != 'microcode' or os.environ.get('MICROCODE')]: SETS[s]()
    finally: shutil.rmtree(TMP)
    print(f'{failed} failed' if failed else 'all of it works')
    sys.exit(bool(failed))

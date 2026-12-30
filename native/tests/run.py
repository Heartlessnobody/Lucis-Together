#!/usr/bin/env python3
"""Cloud test suite: build.sh first, then run this. Needs wine, mono and mcs."""
import math, os, random, re, shutil, subprocess, sys, tempfile, time
from concurrent.futures import ThreadPoolExecutor
here = os.path.dirname(os.path.abspath(__file__)); root = os.path.dirname(os.path.dirname(here)); out = os.path.join(root, 'native/out')
tmp = tempfile.mkdtemp(prefix='lt-')
env = {'HOME': os.environ['HOME'], 'PATH': os.environ['PATH'], 'WINEDEBUG': '-all', 'WINEDLLOVERRIDES': 'dinput8=n,b'}
KEY = 'AAECAwQFBgcICQoLDA0ODw=='
INVITE = 'LT9-127.0.0.1-' + KEY
failed = []
def check(ok, what):
    print(('ok   ' if ok else 'FAIL ') + what); ok or failed.append(what)
class Game:
    def __init__(self, name, ini, *args):
        self.dir = os.path.join(tmp, name); os.makedirs(self.dir)
        for f in ('ffxv_s.exe', 'dinput8.dll'): shutil.copy(os.path.join(out, f), self.dir)
        if ini is not None: open(os.path.join(self.dir, 'LucisTogether.ini'), 'w').write('[LucisTogether]\nCheckGame=0\n' + ini.replace('LOCK', 'SecondCopy=0') + ('' if 'LOCK' in ini else '\nSecondCopy=1') + '\n')
        self.p = subprocess.Popen(['wine', './ffxv_s.exe'] + [str(a) for a in args], cwd=self.dir, env=env, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True)
    def done(self):
        self.text = self.p.communicate(timeout=150)[0]
        p = os.path.join(self.dir, 'LucisTogether.log'); self.log = open(p).read() if os.path.exists(p) else ''
        m = re.search(r'END (.*)', self.text)
        self.end = {k: float(v) for k, v in (x.split('=') for x in m.group(1).split())} if m else {}
        self.rows = [[float(x) for x in l.split()[1:]] for l in self.text.splitlines() if l.startswith('T ')]
        if not self.end or self.end['violations']: print(self.text[-600:], self.log[-1500:])
        return self
def traces():
    rng = random.Random(7); rows = []
    for case in range(60):
        px, py, pz, yaw = rng.uniform(-50, 50), 73.0, rng.uniform(-50, 50), 0.0; rx, ry, rz = px + 1, 73.0, pz; ms = case * 100000
        for i in range(60):
            mode = (case + i // 12) % 5
            if mode == 1: px += .3; pz += .1
            if mode == 2: px += .8
            if mode == 3: yaw += rng.choice([0, 3, 40]); py = 73.0
            if mode == 4: py = 73 + max(0, 1.05 * math.sin((i % 12) / 8 * math.pi))
            ms += 100 if rng.random() > .03 else 500
            rx += max(-.9, min(.9, px - rx)); rz += max(-.9, min(.9, pz - rz)); ry += max(-.5, min(.5, (py - ry) * .8))
            battle = int(rng.random() < .01)
            rows.append('%d %d %d %.4f %.4f %.4f 0 %.4f 0 %.4f %.4f %.4f %.4f %.4f %.4f' % (ms, i + 1, battle, px, py, pz, yaw, px + 2, 73, pz, rx, ry, rz))
    return '\n'.join(rows) + '\n'
def track(a, b, col):
    """Distance between a's companion and b's own character at matching wall-clock times."""
    errors = []
    for r in a.rows:
        q = min(b.rows, key=lambda x: abs(x[0] - r[0]))
        if abs(q[0] - r[0]) < 80: errors.append((r[0], math.hypot(r[6 + 0] - q[2], r[8] - q[4])))
    return errors

subprocess.run(['mcs', '-out:' + tmp + '/Peer.exe', '-r:System.Core.dll', here + '/Peer.cs', root + '/src/PartyLink.cs', root + '/src/Pose.cs'], check=True, stderr=subprocess.DEVNULL)
def mono(*a, **k): return subprocess.Popen(['mono', tmp + '/Peer.exe', *a], stdout=subprocess.PIPE, text=True, **k)

r = subprocess.run(['wine', out + '/rules.exe'], env=env, capture_output=True, text=True, timeout=60); check('PASS' in r.stdout, 'unit: ' + r.stdout.strip())
rows = traces()
native = subprocess.run(['wine', out + '/rules.exe', 'trace'], env=env, input=rows, capture_output=True, text=True, timeout=60).stdout.split('\n')
managed = subprocess.run(['mono', tmp + '/Peer.exe', 'trace'], input=rows, capture_output=True, text=True, timeout=60).stdout.split('\n')
def same(a, b):
    a, b = a.split(), b.split()
    if len(a) != len(b): return False
    return all(x == y or (x[-1:].isdigit() and y[-1:].isdigit() and abs(float(x) - float(y)) < 2e-4) for x, y in zip(a, b))
bad = [i for i, (a, b) in enumerate(zip(native, managed)) if not same(a.strip(), b.strip())]
kinds = {l.split()[-1] for l in managed if l.strip()}
check(len(native) == len(managed) > 3000 and not bad, 'movement decisions equal 1.9.1 on %d samples, covering %s' % (len(managed) - 1, sorted(kinds)))
if bad: print(bad[:5], native[bad[0]], managed[bad[0]])

def singles():
    g = {
        'probe': Game('probe', 'Mode=probe', '--seconds', 18, '--import', 1, '--ballast', 512),
        'unaligned': Game('unaligned', 'Mode=probe', '--seconds', 18, '--misalign', 1),
        'plain': Game('plain', None, '--seconds', 5),
        'locked': Game('locked', 'Mode=probe\nLOCK', '--seconds', 18), 'locked2': Game('locked2', 'Mode=probe\nLOCK', '--seconds', 18),
        'demo': Game('demo', 'Mode=demo', '--seconds', 30, '--walk', 0, '--reload', 12, '--battle', 20),
    }
    for x in g.values(): x.done()
    check('PROBE PASS' in g['probe'].log and g['probe'].end['commands'] == 0 and g['probe'].end['moved'] == 0, 'probe: 100 script round trips, companion never moved')
    check('-> 00000000' in g['probe'].text or 'DirectInput8Create -> ' in g['probe'].text, 'proxy forwards: ' + (re.search('DirectInput8Create.*', g['probe'].text) or [''])[0])
    print('    ', re.search('Scan .*', g['probe'].log)[0])
    check('PROBE PASS' in g['unaligned'].log, 'probe on unaligned slots')
    check(g['plain'].log == '' and g['plain'].end.get('challenges') == 0, 'no ini: DLL does nothing')
    check('STOP: the desktop overlay' in g['locked'].log + g['locked2'].log and g['locked'].end['challenges'] + g['locked2'].end['challenges'] == 100, 'only one bridge runs unless SecondCopy=1')
    d = g['demo']; check(d.end['moved'] > 3 and d.log.count('Live script found') >= 2 and ' BATTLE' in d.log, 'demo: companion walked %.1f units, recovered after reload and battle' % d.end['moved'])


def linked(): # one at a time, they share UDP port 41771
    def pair(name, hostArgs, joinArgs, seconds=45):
        h = Game(name + '-host', 'Mode=host\nInvite=' + INVITE, '--seconds', seconds, *hostArgs)
        j = Game(name + '-join', 'Mode=join\nInvite=' + INVITE, '--seconds', seconds, '--seed', 2, *joinArgs)
        return h.done(), j.done()
    h, j = pair('two', ['--jump', 30], [])
    check(j.end['joined'] == 1 and 'SWITCHED' in j.text, 'two games: joiner became Gladio')
    for a, b, who in ((h, j, "host's Gladio"), (j, h, "joiner's Noctis")):
        e = track(a, b, 0); late = [x for t, x in e if t > a.rows[-1][0] - 15000]; mid = sorted(late)[len(late) // 2] if late else 99
        end = math.hypot(a.rows[-1][6] - b.rows[-1][2], a.rows[-1][8] - b.rows[-1][4])
        check(mid < 1.0 and end < .15, '%s followed the other game: median error %.2f, final error %.2f units' % (who, mid, end))
    peak = max(r[7] for r in j.rows); check(peak > 73.4 and abs(j.rows[-1][7] - 73) < .1, "host's jump seen by joiner: peak +%.2f, landed" % (peak - 73))
    check(not h.end['violations'] and not j.end['violations'], 'no write outside the inbox in either game')

    for role in ('join', 'host'): # shipped C# link as the other player
        mine = 'host' if role == 'join' else 'join'
        c = None if role == 'join' else mono('host', KEY, '32')
        x = Game('interop-' + mine, 'Mode=%s\nInvite=%s' % (mine, INVITE), '--seconds', 30, '--walk', 0)
        c = c or (time.sleep(3), mono('join', KEY, '26'))[1]
        x.done(); t = c.communicate(timeout=60)[0].strip()
        check(x.end['moved'] > 1 and int(re.search(r'received=(\d+)', t)[1]) > 60, 'DLL as %s with the 1.9.1 overlay code as %s: %s' % (mine, role, t))

with ThreadPoolExecutor() as pool:
    for f in [pool.submit(singles), pool.submit(linked)]: f.result()
print('\n%s (%s)' % ('FAILED: ' + '; '.join(failed) if failed else 'ALL PASSED', tmp)); sys.exit(bool(failed))

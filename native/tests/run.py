#!/usr/bin/env python3
"""Cloud test suite: build.sh first, then run this. Needs wine, mono, mcs, Xvfb, openbox, xdotool and ImageMagick."""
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
    def __init__(self, name, ini, *args, display=None):
        self.dir = os.path.join(tmp, name); os.makedirs(self.dir)
        for f in ('ffxv_s.exe', 'dinput8.dll'): shutil.copy(os.path.join(out, f), self.dir)
        if ini is not None: open(os.path.join(self.dir, 'LucisTogether.ini'), 'w').write('[LucisTogether]\nCheckGame=0\n' + ini.replace('LOCK', 'SecondCopy=0') + ('' if 'LOCK' in ini else '\nSecondCopy=1') + '\n')
        self.p = subprocess.Popen(['wine', './ffxv_s.exe'] + [str(a) for a in args], cwd=self.dir, env=dict(env, **({'DISPLAY': display, 'WINEPREFIX': tmp + '/wine' + display[1:]} if display else {})), stdout=open(self.dir + '/out.txt', 'w'), stderr=subprocess.DEVNULL)
    def sofar(self): return open(self.dir + '/out.txt').read()
    def done(self):
        self.p.wait(timeout=150); self.text = self.sofar()
        p = os.path.join(self.dir, 'LucisTogether.log'); self.log = open(p).read() if os.path.exists(p) else ''
        m = re.search(r'END (.*)', self.text)
        self.end = {k: float(v) for k, v in (x.split('=') for x in m.group(1).split())} if m else {}
        self.rows = [[float(x) for x in l.split()[1:]] for l in self.text.splitlines() if l.startswith('T ')]
        if not self.end or self.end['violations']: print(self.text[-600:], self.log[-1500:])
        return self
def traces():
    rng = random.Random(7); rows = []; now = 0
    for case in range(80):
        px, py, pz, yaw = rng.uniform(-50, 50), 73.0, rng.uniform(-50, 50), 0.0; rx, ry, rz = px + 1, 73.0, pz; ox, oz = px + 2, pz; now += 5000; skew = rng.randint(0, 9000)
        loss = [0, .1, .35, 0][case % 4]; quiet = 0
        for i in range(70):
            mode = (case + i // 12) % 6
            if mode == 1: px += .3; pz += .1
            if mode == 2: px += .7
            if mode == 3: yaw += rng.choice([0, 3, 40])
            slope = py if mode == 5 else 73.0
            if mode == 5: px += .5; slope = min(74.5, py + .12)       # running uphill is not a jump
            py = 73 + max(0, 1.05 * math.sin((i % 12) / 8 * math.pi)) if mode == 4 else slope
            if case % 10 == 9 and 30 < i < 50: ox = px + rng.choice([20, 40, 4000]); 
            now += 100 + rng.randint(-8, 12)
            if quiet: quiet -= 1
            elif rng.random() < .02: quiet = rng.choice([4, 8, 15])   # outages around the 400 and 1200 ms limits
            got = 0 if quiet or rng.random() < loss else 1
            if rng.random() < .004: got = 2                             # socket error
            rx += max(-.9, min(.9, px - rx)); rz += max(-.9, min(.9, pz - rz)); ry += max(-.5, min(.5, (py - ry) * .8))
            rows.append('%d %d %d %d %d %.4f %.4f %.4f 0 %.4f 0 %.4f %.4f %.4f %.1f %d %.4f %.4f %.4f' % (now, got, now - skew - rng.randint(20, 90) + 9000, i + 1, rng.random() < .01, px, py, pz, yaw, ox, 73, oz, i * 7 % 360 - 180, rng.random() < .01, rx, ry, rz))
            if mode != 4 and abs(ox - px) > 6 and case % 10 != 9: ox = px + 2
    return '\n'.join(rows) + '\n'
def track(a, b, col):
    """Distance between a's companion and b's own character at matching wall-clock times."""
    errors = []
    for r in a.rows:
        q = min(b.rows, key=lambda x: abs(x[0] - r[0]))
        if abs(q[0] - r[0]) < 80: errors.append((r[0], math.hypot(r[6 + 0] - q[2], r[8] - q[4])))
    return errors

subprocess.run(['mcs', '-out:' + tmp + '/Peer.exe', '-r:System.Core.dll', here + '/Peer.cs', root + '/src/PartyLink.cs', root + '/src/LinkWire.cs', root + '/src/Pose.cs'], check=True, stderr=subprocess.DEVNULL)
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
kinds = {l.split()[-1] if l[0] != 'n' else ' '.join(l.split()[:2]) for l in managed if l.strip()}
check(len(native) == len(managed) > 3000 and not bad, 'movement decisions equal src/PartyLink.cs on %d samples, covering %s' % (len(managed) - 1, sorted(kinds)))
if bad: print(bad[:5], native[bad[0]], managed[bad[0]])

def singles():
    g = {
        'probe': Game('probe', 'Mode=probe', '--seconds', 18, '--import', 1, '--ballast', 512),
        'unaligned': Game('unaligned', 'Mode=probe', '--seconds', 18, '--misalign', 1),
        'plain': Game('plain', 'Mode=off', '--seconds', 5),
        'locked': Game('locked', 'Mode=probe\nLOCK', '--seconds', 18), 'locked2': Game('locked2', 'Mode=probe\nLOCK', '--seconds', 18),
        'moves': Game('moves', 'Mode=moves', '--seconds', 72, '--walk', 0),
        'strong': Game('strong', 'Mode=moves', '--seconds', 72, '--walk', 0, '--lift', 270),
        'smooth': Game('smooth', 'Mode=smooth', '--seconds', 72, '--walk', 0),
        'demo': Game('demo', 'Mode=demo', '--seconds', 30, '--walk', 0, '--reload', 12, '--battle', 20),
    }
    for x in g.values(): x.done()
    check('PROBE PASS' in g['probe'].log and g['probe'].end['commands'] == 0 and g['probe'].end['moved'] == 0, 'probe: 100 script round trips, companion never moved')
    check('-> 00000000' in g['probe'].text or 'DirectInput8Create -> ' in g['probe'].text, 'proxy forwards: ' + (re.search('DirectInput8Create.*', g['probe'].text) or [''])[0])
    print('    ', re.search('Scan .*', g['probe'].log)[0])
    check('PROBE PASS' in g['unaligned'].log, 'probe on unaligned slots')
    check(g['plain'].log == '' and g['plain'].end.get('challenges') == 0, 'Mode=off: DLL does nothing')
    check('STOP: The old overlay is running' in g['locked'].log + g['locked2'].log and g['locked'].end['challenges'] + g['locked2'].end['challenges'] == 100, 'only one bridge runs unless SecondCopy=1')
    m = g['moves']; heads = re.findall(r'TURN (\S+) want=(\S+) got=(\S+) .* (\w+)\n', m.log); jumps = re.findall('JUMP.*', m.log); print('     ' + '\n     '.join(jumps))
    true = [r[9] for r in m.rows]
    check(len(heads) == 8 and all(h[3] == 'ok' for h in heads) and all(any(abs((float(h[2]) - y + 180) % 360 - 180) < 3 for y in true) for h in heads), 'moves: turns and walks end facing the right way, read from memory')
    check('MOVES DONE: turns PASS, jumps PASS' in m.log and ', 0 missed' in m.log and m.log.count('SHOT') == 18, 'moves: jumps reach the right height with the recorded FFXV response')
    peaks = [float(x) for x in re.findall(r'JUMP (?:jump|run)\S+ peak=(\S+)', g['strong'].log)]
    check(peaks[0] > 1.8 and all(.8 < p < 1.35 for p in peaks[2:]), 'moves: a stronger push than recorded is learned within two jumps: ' + ' '.join(map(str, peaks)))
    s = g['smooth']; legs = re.findall(r'SMOOTH (\S+) at .*', s.log); print('     ' + '\n     '.join(re.findall(r'SMOOTH \S+ at .*', s.log)))
    check(len(legs) == 6 and 'SMOOTH DONE: 6 of 6 legs even' in s.log and s.log.count('FILM') == 6, 'smooth: companion walks, jogs and runs at an even pace')
    d = g['demo']; check(d.end['moved'] > 3 and d.log.count('Live script found') >= 2 and ' BATTLE' in d.log, 'demo: companion walked %.1f units, recovered after reload and battle' % d.end['moved'])


def linked(): # one at a time, and before lobby(): they share UDP port 41771
    def pair(name, hostArgs, joinArgs, seconds=45):
        h = Game(name + '-host', 'Mode=host\nInvite=' + INVITE, '--seconds', seconds, *hostArgs)
        j = Game(name + '-join', 'Mode=join\nInvite=' + INVITE, '--seconds', seconds, '--seed', 2, *joinArgs)
        return h.done(), j.done()
    h, j = pair('two', ['--jump', 30], [])
    check(j.end['joined'] == 1 and 'SWITCHED' in j.text, 'two games: joiner became Gladio')
    for a, b, who in ((h, j, "host's Gladio"), (j, h, "joiner's Noctis")):
        e = track(a, b, 0); late = [x for t, x in e if t > a.rows[-1][0] - 15000]; mid = sorted(late)[len(late) // 2] if late else 99
        end = math.hypot(a.rows[-1][6] - b.rows[-1][2], a.rows[-1][8] - b.rows[-1][4])
        check(mid < 1.0 and end < .65, # he may rest up to .6 off rather than shuffle
              '%s followed the other game: median error %.2f, final error %.2f units' % (who, mid, end))
    peak = max(r[7] for r in j.rows); check(peak > 73.4 and abs(j.rows[-1][7] - 73) < .1, "host's jump seen by joiner: peak +%.2f, landed" % (peak - 73))
    check(not h.end['violations'] and not j.end['violations'], 'no write outside the inbox in either game')

    h, j = pair('stall', ['--walk', 0, '--stall', 25, '--for', 7], ['--walk', 0], 40) # the host opens a menu that stops the script
    lj = j.log.split('Friend is in a menu')
    back = h.log.split('Searching again')[1] # the guest's program ends first, so the peer goes quiet at the end
    back = back[:back.index('Peer quiet')] if 'Peer quiet' in back else back
    check(len(lj) == 2 and 'Friend is back' in lj[1] and 'Peer quiet' not in j.log and 'Peer quiet' not in h.log.split('Searching again')[0],
          'a menu that stops the script keeps the connection and tells the friend')
    check(back.count('peer=live') > 1 and not h.end['violations'], 'the host carries on after the menu')

    for role in ('join', 'host'): # shipped C# link as the other player
        mine = 'host' if role == 'join' else 'join'
        c = None if role == 'join' else mono('host', KEY, '32')
        x = Game('interop-' + mine, 'Mode=%s\nInvite=%s' % (mine, INVITE), '--seconds', 30, '--walk', 0)
        c = c or (time.sleep(3), mono('join', KEY, '26'))[1]
        x.done(); t = c.communicate(timeout=60)[0].strip()
        check(x.end['moved'] > 1 and int(re.search(r'received=(\d+)', t)[1]) > 60, 'DLL as %s with the overlay C# code as %s: %s' % (mine, role, t))
    # The script used for live checks, hosting for a DLL that joins.
    c = subprocess.Popen(['mono', tmp + '/Peer.exe', 'live', 'host', INVITE], stdout=subprocess.PIPE, text=True)
    x = Game('live-script', 'Mode=join\nInvite=' + INVITE, '--seconds', 58, '--walk', 0).done(); t = c.communicate(timeout=60)[0]
    peak = max(r[7] for r in x.rows); held = [round(r[9]) % 360 for r in x.rows]; yaws = {a for a, b in zip(held, held[8:]) if a == b} # headings kept for 0.8 s
    check('PEER DONE' in t and peak > 73.9 and len({0, 90, 180, 270} & {round(y / 10) * 10 % 360 for y in yaws}) >= 3, 'live check script: jump +%.2f, headings %s' % (peak - 73, sorted(yaws)))

OPEN = 'F10' # opens the co-op menu
def lobby():
    """Two games on two virtual screens, played with a mouse and keyboard only. No ini settings beyond the test flags."""
    screens = [subprocess.Popen(['Xvfb', d, '-screen', '0', '1400x800x24'], stderr=subprocess.DEVNULL) for d in (':71', ':72')]
    def x(d, *a): subprocess.run(['xdotool', *map(str, a)], env={'DISPLAY': d, 'PATH': os.environ['PATH']}, check=True, stdout=subprocess.DEVNULL)
    def click(d, px, py): x(d, 'mousemove', px, py); time.sleep(.2); x(d, 'click', 1); time.sleep(.3)
    def shot(d, name): subprocess.run(['import', '-display', d, '-window', 'root', os.path.join(out, name + '.png')], check=False)
    def until(g, text, limit=25):
        end = time.time() + limit
        while time.time() < end:
            if text in g.sofar(): return True
            time.sleep(.2)
        return False
    try:
        # A Wine prefix has one desktop, so each screen needs its own.
        for d in ('71', '72'): subprocess.run(['cp', '-a', os.environ['HOME'] + '/.wine', tmp + '/wine' + d], check=True)
        time.sleep(1); screens += [subprocess.Popen(['openbox', '--sm-disable'], env=dict(env, DISPLAY=d), stderr=subprocess.DEVNULL) for d in (':71', ':72')] # focus needs a window manager
        h, j = (Game('lobby-' + n, 'Menus=1', '--seconds', 52, '--window', 720, '--seed', s, '--walk', 0, '--menus', 0, display=d) for n, d, s in (('host', ':71', 0), ('join', ':72', 2)))
        time.sleep(6)
        for d in (':71', ':72'): x(d, 'mousemove', 60, 650, 'click', 1) # the virtual desktop does not focus a new window by itself
        check(until(h, 'LOBBY open') and until(j, 'LOBBY open'), 'lobby opens by itself once the game has focus'); time.sleep(.5); shot(':71', 'lobby-start')
        click(':72', 200, 187); time.sleep(.3); shot(':72', 'lobby-no-invite'); x(':72', 'key', 'Escape')
        check('Joining' not in open(j.dir + '/LucisTogether.log').read(), 'join without an invite is refused')
        click(':71', 200, 250); x(':71', 'type', 'Nyx'); click(':72', 200, 250); x(':72', 'type', 'Crowe'); time.sleep(.3)
        x(':71', 'key', 'Return'); x(':71', 'key', 'Up', 'Up', 'Up'); x(':71', 'key', 'Return')                  # from the name to Host, with keys only
        check(until(h, 'INVITE LT9-', 5), 'arrow keys and Enter start a session'); code = re.findall('INVITE (LT9-\\S+)', h.sofar())[-1]
        x(':71', 'key', 'Return'); time.sleep(.3); shot(':71', 'lobby-hosting') # Copy invite has the focus
        click(':72', 200, 218); x(':72', 'type', 'Join me: ' + code + ' bye'); time.sleep(.3); click(':72', 200, 187)
        check(until(j, 'SWITCHED'), 'an invite with other words around it joins as Gladio'); time.sleep(6); shot(':71', 'lobby-linked')
        x(':72', 'key', OPEN); time.sleep(.6); shot(':72', 'panel-linked'); x(':72', 'key', OPEN); time.sleep(.6)
        check(j.sofar().count('LOBBY open') == 2, OPEN + ' opens and closes the lobby')
        click(':71', 200, 218); time.sleep(.5); shot(':71', 'lobby-leave'); check('Disconnected' not in open(h.dir + '/LucisTogether.log').read(), 'leaving asks for a second press')
        click(':71', 550, 402); time.sleep(1.5); shot(':71', 'lobby-disconnected'); shot(':72', 'panel-lost')
        saved = open(h.dir + '/LucisTogether.ini', 'rb').read(); check(b'Name=Nyx' in saved.replace(b'\0', b''), 'name is remembered')
        h.done(); j.done(); lh, lj = h.log, j.log
        check('Disconnected' in lh and 'Movement' not in lh and h.end['commands'] > 20 and j.end['commands'] > 20 and 'Peer live' in lj, 'linked through the lobby, then disconnected cleanly')
        check(code not in lh + lj and code.split('-')[2] not in lh + lj, 'invite never logged')
        check(not h.end['violations'] and not j.end['violations'], 'lobby games: no write outside the inbox and the session flag')
        flags = [re.findall(r'COOP%d (\d)' % i, g.text) for g in (h, j) for i in (0, 1)]
        check(flags[:2] == [['1', '0']] * 2 and flags[2:] == [['1']] * 2, "menus keep the game running while the session is open: %s" % flags)
    finally:
        for s in screens: s.terminate()
        for d in ('71', '72'): shutil.rmtree(tmp + '/wine' + d, ignore_errors=True)

def menus():
    """The co-op entry inside the game's own menus, on a third screen."""
    d = ':75'; screens = [subprocess.Popen(['Xvfb', d, '-screen', '0', '1400x800x24'], stderr=subprocess.DEVNULL)]
    def x(*a): subprocess.run(['xdotool', *map(str, a)], env={'DISPLAY': d, 'PATH': os.environ['PATH']}, check=True, stdout=subprocess.DEVNULL)
    def until(text, count=1, limit=30):
        end = time.time() + limit
        while time.time() < end:
            if g.sofar().count(text) >= count: return True
            time.sleep(.1)
        return False
    try:
        subprocess.run(['cp', '-a', os.environ['HOME'] + '/.wine', tmp + '/wine75'], check=True)
        time.sleep(1); screens.append(subprocess.Popen(['openbox', '--sm-disable'], env=dict(env, DISPLAY=d), stderr=subprocess.DEVNULL))
        g = Game('menus', 'Menus=1', '--seconds', 40, '--window', 720, '--walk', 0, '--menus', 18, '--steal', 31, display=d)
        time.sleep(6); x('mousemove', 60, 650, 'click', 1); check(until('LOBBY open'), 'menus: lobby opens'); x('key', OPEN); check(until('LOBBY closed'), 'menus: lobby closed')
        check(until('ENTRY shown'), 'menus: entry shows in the main menu'); shown = g.sofar(); check(shown.index('MENU open 1') < shown.index('ENTRY shown'), 'menus: not before the menu opens')
        subprocess.run(['import', '-display', d, '-window', 'root', out + '/entry-main.png'], check=False)
        check(until('ENTRY hidden', 1, 6) and until('ENTRY shown', 2, 6), 'menus: hidden on a sub page, back on the first page'); check(until('ENTRY hidden', 2, 6), 'menus: hidden when the menu closes')
        check(until('ENTRY shown', 3, 12) and 'MENU open 2' in g.sofar(), 'menus: entry shows in the Esc menu'); x('mousemove', 200, 346); time.sleep(.4)
        subprocess.run(['import', '-display', d, '-window', 'root', out + '/entry-esc.png'], check=False); x('click', 1)
        check(until('LOBBY open', 2, 5), 'menus: a click on the entry opens the lobby')
        check(until('STOLE', 1, 12), 'menus: the game takes the keyboard'); time.sleep(.6); x('key', 'Down'); time.sleep(.3); x('key', OPEN)
        check(until('LOBBY closed', 2, 4) and 'GAMEKEY 40' not in g.sofar(), 'menus: the lobby takes it back, so no key reaches the game'); g.done()
        check('Game menu: main, game paused' in g.log and 'Game menu: main, game running' in g.log and 'Game menu: Esc, game running' in g.log, 'menus: the log tells whether the game runs behind each menu')
        check(not g.end['violations'] and 'COOP' not in g.text, 'menus: nothing written without a session')
    finally:
        for s in screens: s.terminate()
        shutil.rmtree(tmp + '/wine75', ignore_errors=True)

if len(sys.argv) == 2 and sys.argv[1] in ('linked', 'lobby', 'menus'): globals()[sys.argv[1]](); print('FAILED' if failed else 'PASSED'); sys.exit(bool(failed))
with ThreadPoolExecutor() as pool:
    for f in [pool.submit(singles), pool.submit(lambda: (linked(), lobby(), menus()))]: f.result()
print('\n%s (%s)' % ('FAILED: ' + '; '.join(failed) if failed else 'ALL PASSED', tmp)); sys.exit(bool(failed))

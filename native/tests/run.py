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

def unit():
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
        'fight': Game('fight', 'Mode=fight\nFightDelay=5', '--seconds', 64, '--walk', 0, '--hits', 2, '--mod2', 1),
        'recovers': Game('recovers', 'Mode=fight\nFightDelay=5', '--seconds', 64, '--walk', 0, '--hits', 7, '--regen', 5, '--stubborn', 1, '--mod2', 1),
        'fightas': Game('fightas', 'Mode=fight\nFightDelay=5\nCharacter=Gladiolus', '--seconds', 66, '--walk', 0, '--hits', 2, '--mod2', 1),
        'nofight': Game('nofight', 'Mode=fight\nFightDelay=5', '--seconds', 14, '--walk', 0),
        'swap': Game('swap', 'Mode=swap', '--seconds', 90, '--walk', 0, '--mod2', 1),
        'direct': Game('direct', 'Mode=swap', '--seconds', 95, '--walk', 0, '--mod2', 1, '--requests', 0),
        'absent': Game('absent', 'Mode=swap', '--seconds', 60, '--walk', 0, '--mod2', 1, '--party', 11),
        'oldmod': Game('oldmod', 'Mode=swap', '--seconds', 14, '--walk', 0),
        'moves2': Game('moves2', 'Mode=moves', '--seconds', 72, '--walk', 0, '--mod2', 1),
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
    f = g['fight']; trials = re.findall(r'TRIAL (\S+) (\w+): (.*)', f.log); print('     ' + '\n     '.join(' '.join(t) for t in trials))
    check([t[0] for t in trials] == ['create', 'friend-damage', 'own-damage', 'battle', 'companion', 'last-hit', 'end', 'second'] and 'FIGHT DONE: PASS' in f.log and f.log.count('SHOT') == 5, 'fight: the one-PC check passes against the stand-in')
    check('FIGHT created=2 killed=1' in f.text and 'alive=0' in f.text and not f.end['violations'], 'fight: two enemies created, one beaten, one removed')
    x = g['recovers']; check('FIGHT DONE: PASS' in x.log and 'killed=1' in x.text and not x.end['violations'], 'fight: an enemy that keeps recovering health still falls to the friend\'s last hit')
    x = g['fightas']; check('Trial: playing Gladiolus, companion Noctis' in x.log and 'FIGHT DONE: PASS' in x.log and not x.end['violations'], 'fight: the same check passes while playing Gladiolus')
    check('Shared fight ready' not in g['nofight'].log and not g['nofight'].end['violations'], 'fight: a mod without the fight is left alone')
    x = g['swap']; print('     ' + '\n     '.join(re.findall('SWAPS? .*', x.log)))
    check('SWAPS DONE: 4 of 4 changes, 12 of 12 companions, 0 missed, PASS' in x.log and x.log.count('game request') == 4, 'swap: plays all four, and all 12 companions follow commands')
    x = g['direct']; check('SWAPS DONE: 4 of 4 changes, 12 of 12 companions, 0 missed, PASS' in x.log and x.log.count(', direct change') == 4 and x.text.count('ASK request') == 1, 'swap: finds the direct change when requests are ignored, then keeps using it')
    x = g['absent']; check('SWAP Prompto refused: Prompto is not in your party' in x.log and 'SWAPS DONE: 3 of 4 changes' in x.log, 'swap: a missing party member is refused')
    check('STOP: the 2.0 mod is not loaded' in g['oldmod'].log and g['oldmod'].end['commands'] == 0, 'swap: says when the old mod is loaded')
    check('MOVES DONE: turns PASS, jumps PASS' in g['moves2'].log, 'moves: same result with mod 2.0')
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
        check(mid < 1.0 and end < .15, '%s followed the other game: median error %.2f, final error %.2f units' % (who, mid, end))
    peak = max(r[7] for r in j.rows); check(peak > 73.4 and abs(j.rows[-1][7] - 73) < .1, "host's jump seen by joiner: peak +%.2f, landed" % (peak - 73))
    check(not h.end['violations'] and not j.end['violations'], 'no write outside the inbox in either game')

    def follows(a, b, what, last=8000):
        e = sorted(d for t, d in track(a, b, 0) if t > a.rows[-1][0] - last); mid = e[len(e) // 2] if e else 99
        check(mid < 1.0, '%s: median error %.2f units' % (what, mid))
    def cast(g): return tuple(int(v) for v in g.rows[-1][10:12]) # who this copy plays, and its companion, in the game's numbering
    def settled(name, a, b, want): check(cast(a) == want and cast(b) == want[::-1] and not a.end['violations'] and not b.end['violations'], '%s: host plays %d and joiner %d, each follows the other' % (name, *want))
    new = ['--mod2', 1]
    h = Game('cast-host', 'Mode=host\nCharacter=prompto\nInvite=' + INVITE, '--seconds', 40, *new); j = Game('cast-join', 'Mode=join\nCharacter=ignis\nInvite=' + INVITE, '--seconds', 40, '--seed', 2, *new)
    h.done(); j.done(); settled('chosen characters', h, j, (2, 3)); follows(h, j, "host's Ignis"); follows(j, h, "joiner's Prompto")
    h = Game('clash-host', 'Mode=host\nCharacter=ignis\nInvite=' + INVITE, '--seconds', 40, *new); j = Game('clash-join', 'Mode=join\nCharacter=ignis\nInvite=' + INVITE, '--seconds', 40, '--seed', 2, *new)
    h.done(); j.done(); check(cast(h)[0] == 3 and cast(j)[0] != 3 and cast(h)[1] == cast(j)[0] and cast(j)[1] == 3, 'both want Ignis: host keeps him, joiner plays %d' % cast(j)[0]); follows(h, j, 'after the clash')
    h = Game('menu-host', 'Mode=host\nInvite=' + INVITE, '--seconds', 45, '--menu-at', 22, '--menu-to', 2, *new); j = Game('menu-join', 'Mode=join\nInvite=' + INVITE, '--seconds', 45, '--seed', 2, '--menu-at', 30, '--menu-to', 2, *new)
    h.done(); j.done(); settled("the game's own menu: a free character is kept, the friend's is given back", h, j, (2, 1)); check('PLAYING 2' in j.text and j.text.rstrip().count('PLAYING') >= 3, 'joiner took Prompto in the menu and was switched back'); follows(h, j, 'after menu changes')
    h = Game('mixed-host', 'Mode=host\nCharacter=ignis\nInvite=' + INVITE, '--seconds', 40, *new); j = Game('mixed-join', 'Mode=join\nInvite=' + INVITE, '--seconds', 40, '--seed', 2)
    h.done(); j.done(); check(cast(h) == (3, 1) and cast(j) == (1, 0), 'a joiner with the 1.9.1 mod still links with a host on 2.0'); follows(h, j, 'mixed mods')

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

def lobby(new=()): # new: mod 2.0, and the characters are picked by clicking
    """Two games on two virtual screens, played with a mouse and keyboard only. No ini settings beyond the test flags."""
    A, B = (':73', ':74') if new else (':71', ':72')
    screens = [subprocess.Popen(['Xvfb', d, '-screen', '0', '1400x800x24'], stderr=subprocess.DEVNULL) for d in (A, B)]
    def x(d, *a): subprocess.run(['xdotool', *map(str, a)], env={'DISPLAY': d, 'PATH': os.environ['PATH']}, check=True, stdout=subprocess.DEVNULL)
    def click(d, px, py): x(d, 'mousemove', 300 + px, 129 + py); time.sleep(.2); x(d, 'click', 1); time.sleep(.3)
    def shot(d, name): name = 'picker-' + name if new else name; subprocess.run(['import', '-display', d, '-window', 'root', os.path.join(out, name + '.png')], check=False)
    def until(g, text, limit=25):
        end = time.time() + limit
        while time.time() < end:
            if text in g.sofar(): return True
            time.sleep(.2)
        return False
    try:
        # A Wine prefix has one desktop, so each screen needs its own.
        for d in (A[1:], B[1:]): subprocess.run(['cp', '-a', os.environ['HOME'] + '/.wine', tmp + '/wine' + d], check=True)
        time.sleep(1); screens += [subprocess.Popen(['openbox', '--sm-disable'], env=dict(env, DISPLAY=d), stderr=subprocess.DEVNULL) for d in (A, B)] # focus needs a window manager
        h, j = (Game(('picker-' if new else 'lobby-') + n, '', '--seconds', 75 if new else 52, '--window', 720, '--seed', s, '--walk', 0, *new, display=d) for n, d, s in (('host', A, 0), ('join', B, 2)))
        time.sleep(6)
        for d in (A, B): x(d, 'mousemove', 60, 650, 'click', 1) # the virtual desktop does not focus a new window by itself
        check(until(h, 'LOBBY open') and until(j, 'LOBBY open'), 'lobby opens by itself once the game has focus'); time.sleep(.5); shot(A, 'lobby-start')
        click(B, 500, 348); time.sleep(.3); shot(B, 'lobby-no-invite')
        check('Joining' not in open(j.dir + '/LucisTogether.log').read(), 'join without an invite is refused')
        click(A, 180, 172); x(A, 'type', 'Nyx'); click(B, 180, 172); x(B, 'type', 'Crowe'); time.sleep(.3)
        x(A, 'key', 'Down', 'Down'); x(A, 'key', 'Return')                  # from the name to Host, with keys only
        check(until(h, 'INVITE LT9-', 5), 'arrow keys and Enter start a session'); code = re.findall('INVITE (LT9-\\S+)', h.sofar())[-1]
        x(A, 'key', 'Return'); time.sleep(.3); shot(A, 'lobby-hosting') # Copy invite has the focus
        click(B, 500, 305); x(B, 'type', 'Join me: ' + code + ' bye'); time.sleep(.3); click(B, 500, 348)
        check(until(j, 'PLAYING 1' if new else 'SWITCHED'), 'an invite with other words around it joins as Gladio'); time.sleep(6); shot(A, 'lobby-linked')
        if new: # Prompto is the fourth tile here and player 2 in the game
            click(A, 577, 350); check(until(h, 'PLAYING 2', 15), 'picker: host clicks Prompto and becomes him'); time.sleep(2.5); shot(A, 'swapped')
            click(A, 261, 350); time.sleep(1); check(h.sofar().count('PLAYING') == 1, "picker: the friend's character cannot be taken")
            shot(B, 'joiner'); click(B, 103, 350); check(until(j, 'PLAYING 0', 15), 'picker: joiner takes Noctis once he is free'); time.sleep(3); shot(B, 'joiner-swapped')
            x(B, 'key', 'F8'); x(A, 'key', 'F8'); time.sleep(1)                # a guest's F9 asks the host
            x(B, 'key', 'F9'); check(until(h, 'ENEMY created') and until(j, 'ENEMY created'), "F9 on the guest's side starts the fight in both games")
            time.sleep(1.5); shot(A, 'panel-fight')
            check(until(h, 'ENEMY killed', 15) and until(j, 'ENEMY killed', 5), 'the shared enemy falls in both games')
            h.done(); j.done(); a, b = (tuple(int(v) for v in g.rows[-1][10:12]) for g in (h, j))
            check(a == (2, 0) and b == (0, 2) and not h.end['violations'] and not j.end['violations'], 'picker: both games agree on who plays whom: %s %s' % (a, b))
            spots = [re.search(r'ENEMY created (\S+ \S+ \S+),', g.text) for g in (h, j)]
            dealt = [int(m[1]) if (m := re.search(r'FIGHT created=1 killed=1 .*local=(\d+)', g.text)) else -1 for g in (h, j)]
            check(spots[0] and spots[1] and spots[0][1] == spots[1][1], 'the enemy stands at the same place in both games')
            check(min(dealt) > 200 and max(dealt) < 800 and 1000 <= sum(dealt) < 1100, 'both players shared the damage: %d and %d of 1000' % tuple(dealt))
            return
        x(B, 'key', 'F8'); time.sleep(.6); shot(B, 'panel-linked'); x(B, 'key', 'F8'); time.sleep(.6)
        check(j.sofar().count('LOBBY open') == 2, 'F8 opens and closes the lobby')
        click(A, 500, 410); time.sleep(.5); check('Disconnected' not in open(h.dir + '/LucisTogether.log').read(), 'leaving asks for a second press')
        click(A, 500, 410); time.sleep(1.5); shot(A, 'lobby-disconnected'); shot(B, 'panel-lost')
        saved = open(h.dir + '/LucisTogether.ini', 'rb').read(); check(b'Name=Nyx' in saved.replace(b'\0', b''), 'name is remembered')
        h.done(); j.done(); lh, lj = h.log, j.log
        check('Disconnected' in lh and 'Movement' not in lh and h.end['commands'] > 20 and j.end['commands'] > 20 and 'Peer live' in lj, 'linked through the lobby, then disconnected cleanly')
        check(code not in lh + lj and code.split('-')[2] not in lh + lj, 'invite never logged')
        check(not h.end['violations'] and not j.end['violations'], 'lobby games: no write outside the inbox')
    finally:
        for s in screens: s.terminate()
        for d in (A[1:], B[1:]): shutil.rmtree(tmp + '/wine' + d, ignore_errors=True)

MOD2 = ('--mod2', 1, '--hits', 6)
parts = {'unit': unit, 'singles': singles, 'linked': linked, 'lobby': lobby, 'picker': lambda: lobby(MOD2)}
if sys.argv[1:]: # only these parts
    for a in sys.argv[1:]: parts[a]()
    print('FAILED: ' + '; '.join(failed) if failed else 'PASSED: ' + ' '.join(sys.argv[1:])); sys.exit(bool(failed))
unit()
with ThreadPoolExecutor() as pool:
    for f in [pool.submit(singles), pool.submit(lambda: (linked(), lobby(), lobby(MOD2)))]: f.result()
print('\n%s (%s)' % ('FAILED: ' + '; '.join(failed) if failed else 'ALL PASSED', tmp)); sys.exit(bool(failed))

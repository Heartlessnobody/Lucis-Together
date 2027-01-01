#!/usr/bin/env python3
"""Cloud test suite: build.sh first, then run this. Needs wine, mono, mcs, Xvfb, openbox, xdotool and ImageMagick."""
import fcntl, math, os, random, re, shutil, socket, struct, subprocess, sys, tempfile, time
from concurrent.futures import ThreadPoolExecutor
here = os.path.dirname(os.path.abspath(__file__)); root = os.path.dirname(os.path.dirname(here)); out = os.path.join(root, 'native/out')
tmp = tempfile.mkdtemp(prefix='lt-')
env = {'HOME': os.environ['HOME'], 'PATH': os.environ['PATH'], 'WINEDEBUG': '-all', 'WINEDLLOVERRIDES': 'dinput8=n,b'}
if 'WINEPREFIX' in os.environ: env['WINEPREFIX'] = os.environ['WINEPREFIX']
KEY = 'AAECAwQFBgcICQoLDA0ODw=='
INVITE = 'LTX-127.0.0.1-' + KEY
failed = []
def check(ok, what):
    print(('ok   ' if ok else 'FAIL ') + what); ok or failed.append(what)
class Game:
    def __init__(self, name, ini, *args, display=None, points=None):
        self.dir = os.path.join(tmp, name); os.makedirs(self.dir)
        if points: open(self.dir + '/LucisTogether-points.txt', 'w').write(points)
        for f in ('ffxv_s.exe', 'dinput8.dll'): shutil.copy(os.path.join(out, f), self.dir)
        if ini is not None: open(os.path.join(self.dir, 'LucisTogether.ini'), 'w').write('[LucisTogether]\nCheckGame=0\n' + ini.replace('LOCK', 'SecondCopy=0') + ('' if 'LOCK' in ini else '\nSecondCopy=1') + '\n')
        self.p = subprocess.Popen(['wine', './ffxv_s.exe'] + [str(a) for a in args], cwd=self.dir, env=dict(env, **({'DISPLAY': display, 'WINEPREFIX': tmp + '/wine' + display[1:]} if display else {})), stdout=open(self.dir + '/out.txt', 'w'), stderr=subprocess.DEVNULL)
    def sofar(self): return open(self.dir + '/out.txt').read()
    def done(self):
        self.p.wait(timeout=560); self.text = self.sofar()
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
            if case % 10 == 9 and 30 < i < 50: ox = px + rng.choice([20, 40, 150, 4000]); 
            now += 100 + rng.randint(-8, 12)
            if quiet: quiet -= 1
            elif rng.random() < .02: quiet = rng.choice([4, 8, 15])   # outages around the 400 and 1200 ms limits
            got = 0 if quiet or rng.random() < loss else 1
            if rng.random() < .004: got = 2                             # socket error
            if case % 10 == 9 and i > 55: ox = px + 1700                 # inside the reach, but not yet rejoined
            if case % 10 == 8 and i == 5: rx += 30                       # left far behind
            if case % 20 in (7, 13): ox = px + 150                      # far enough out for the ground to end
            frozen = case % 5 == 3 and 10 < i < 60                      # stuck behind something
            if not frozen: rx += max(-.9, min(.9, px - rx)); rz += max(-.9, min(.9, pz - rz)); ry += max(-.5, min(.5, (py - ry) * .8))
            if case % 20 == 7 and i > 20: ry -= 3                       # falling, but still keeping up
            rows.append('%d %d %d %d %d %.4f %.4f %.4f 0 %.4f 0 %.4f %.4f %.4f %.1f %d %.4f %.4f %.4f' % (now, got, now - skew - rng.randint(20, 90) + 9000, i + 1, rng.random() < .01, px, py, pz, yaw, ox, 73, oz, i * 7 % 360 - 180, rng.random() < .01, rx, ry, rz))
            if mode != 4 and abs(ox - px) > 6 and case % 10 != 9 and case % 20 not in (7, 13): ox = px + 2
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
    # Into a file: a pipe is inherited by Wine's own services on a cold start, and stays open while any other game runs.
    with open(tmp + '/rules.txt', 'w') as f: subprocess.run(['wine', out + '/rules.exe'], env=env, stdout=f, stderr=subprocess.DEVNULL, timeout=60)
    said = open(tmp + '/rules.txt').read().strip(); check('PASS' in said, 'unit: ' + said)
    rows = traces()
    def same(a, b):
        a, b = a.split(), b.split()
        if len(a) != len(b): return False
        return all(x == y or (x[-1:].isdigit() and y[-1:].isdigit() and abs(float(x) - float(y)) < 2e-4) for x, y in zip(a, b))
    for script in ('trace', 'place'): # without and with the place command
        native = subprocess.run(['wine', out + '/rules.exe', script], env=env, input=rows, capture_output=True, text=True, timeout=60).stdout.split('\n')
        managed = subprocess.run(['mono', tmp + '/Peer.exe', script], input=rows, capture_output=True, text=True, timeout=60).stdout.split('\n')
        bad = [i for i, (a, b) in enumerate(zip(native, managed)) if not same(a.strip(), b.strip())]
        kinds = {l.split()[-1] if l[0] != 'n' else ' '.join(l.split()[:2]) for l in managed if l.strip()}
        check(len(native) == len(managed) > 3000 and not bad and ('Placing' in kinds) == (script == 'place'), script + ': movement decisions equal src/PartyLink.cs on %d samples, covering %s' % (len(managed) - 1, sorted(kinds)))
        if bad: print(bad[:5], native[bad[0]], managed[bad[0]])

def clock():
    """Mode=clock, the one-PC check of the time of day."""
    g = {
        'clock': Game('clock', 'Mode=clock', '--seconds', 66, '--walk', 0, '--clock', 1410, *new),
        'clock-deaf': Game('clock-deaf', 'Mode=clock', '--seconds', 66, '--walk', 0, '--clock', 1410, '--deaf-clock', 1, *new),
        'noclock': Game('noclock', 'Mode=clock', '--seconds', 25, '--walk', 0, *new)}
    for x in g.values(): x.done()
    x = g['clock']; print('     ' + '\n     '.join(re.findall('TRIAL clock.*', x.log)))
    check('CLOCK DONE: PASS' in x.log and x.log.count('TRIAL clock') == 9 and x.log.count('SHOT clock') == 4 and not x.end['violations'], 'clock: the one-PC check sets, stops, rushes and restores the clock')
    x = g['clock-deaf']; check('CLOCK DONE: FAIL' in x.log and 'TRIAL clock-noon FAIL' in x.log and 'TRIAL clock-stop PASS' in x.log, 'clock: the check says when the game ignores the new time'); check('STOP: this mod has no clock' in g['noclock'].log, 'clock: says when the mod is too old')

def short():
    """Mode=short, the one live check left before a release."""
    g = {
        'short': Game('short', 'Mode=short', '--seconds', 89, '--walk', 0, '--mod2', 1, '--out', 56),
        'short-stuck': Game('short-stuck', 'Mode=short', '--seconds', 79, '--walk', 0, '--mod2', 1, '--features', 11, '--out', 49, '--stuck', 130),
        'short-undo': Game('short-undo', 'Mode=short', '--seconds', 99, '--walk', 0, '--mod2', 1, '--out', 64, '--undo', 1),
        'short-back': Game('short-back', 'Mode=short', '--seconds', 78, '--walk', 0, '--mod2', 1, '--menu-at', 68, '--menu-to', 0),
        # As recorded with alpha 5: the game undoes its own switch and ignores the full change.
        'short-live': Game('short-live', 'Mode=short\nHeldKey=1', '--seconds', 89, '--walk', 0, '--mod2', 1, '--out', 49, '--live', 1, '--features', 59, '--stuck', 130),
        'short-undone': Game('short-undone', 'Mode=short', '--seconds', 89, '--walk', 0, '--mod2', 1, '--live', 1, '--features', 59, '--direct', 0),
        # The quest screen opens about 10 s after leaving Hammerhead and stops the script. It may start over, and Noctis may be back.
        'short-quest': Game('short-quest', 'Mode=short', '--seconds', 89, '--walk', 0, '--mod2', 1, '--out', 56, '--stall', 64, '--for', 9),
        'short-quest-new': Game('short-quest-new', 'Mode=short', '--seconds', 89, '--walk', 0, '--mod2', 1, '--out', 56, '--reload', 64),
        'short-quest-back': Game('short-quest-back', 'Mode=short', '--seconds', 99, '--walk', 0, '--mod2', 1, '--out', 56, '--stall', 64, '--for', 9, '--menu-at', 64, '--menu-to', 0),
        'short-party': Game('short-party', 'Mode=short\nWay=party', '--seconds', 89, '--walk', 0, '--mod2', 1, '--out', 59),
        'short-noparty': Game('short-noparty', 'Mode=short\nWay=party', '--seconds', 69, '--walk', 0, '--mod2', 1, '--features', 59, '--out', 56),
        'short-lost': Game('short-lost', 'Mode=short', '--seconds', 99, '--walk', 0, '--mod2', 1, '--menu-at', 68, '--menu-to', 0, '--deaf', 64)}
    for x in g.values(): x.done()
    x = g['short']; print('     ' + '\n     '.join(re.findall('(?:SWAPS DONE|SHORT|LEAVE.*(?:STANDS|WALKED|LOST)).*', x.log)))
    check('SWAPS DONE: 3 of 3 changes, 2 of 2 companions, 2 of 2 turns, 0 missed, PASS' in x.log and 'WALKED 12' in x.log and 'playing Gladiolus by party change' in x.log and x.text.count('ASK') == 3 and x.text.count('ASK party') == 3 and 'SHORT DONE: walked out' in x.log and not x.end['violations'], 'short: three changes, with one back to Noctis, then the walk out as Gladio')
    x = g['short-stuck']; check('STANDS STILL' in x.log and 'SHORT DONE' not in x.log and not x.end['violations'], 'short: says when Gladio stops answering')
    x = g['short-undo']; print('     ' + '\n     '.join(re.findall('(?:SWAPS DONE|SHORT|FFXV put|LEAVE.*(?:STANDS|WALKED|LOST|PUT|back)).*', x.log)))
    check('SHORT DONE: walked out' in x.log and not x.end['violations'], 'short: takes Gladio back another way when the game gives Noctis back')
    x = g['short-back']; check('PUT BACK as Noctis' in x.log and 'Gladiolus is back by' in x.log and 'LOST' not in x.log, 'short: takes Gladio back when Noctis returns much later')
    for n in ('short-quest', 'short-quest-new', 'short-quest-back'):
        x = g[n]; far = [float(v) for v in re.findall(r'walk-out: (\S+) from the start', x.log)]
        check('SHORT DONE: walked out' in x.log and x.log.count('SHORT: playing') == 1 and far == sorted(far) and ('Playing Noctis' in x.log.split('SHORT: playing')[1]) == (n == 'short-quest-back') and x.log.count('playing Gladiolus by') == 1, n + ': the walk goes on after the quest screen, without a new start')
    x = g['short-live']; check('SWAPS DONE: 3 of 3 changes, 2 of 2 companions, 2 of 2 turns, 0 missed, PASS' in x.log and 'UNDONE' not in x.log and 'does not answer. Taking him again' in x.log and 'SHORT DONE: walked out' in x.log and 'ASK switch' not in x.text and not x.end['violations'],
        'short: with the recorded game, both changes stay, and Gladio is taken again when he freezes outside')
    x = g['short-undone']; check('SWAP Ignis UNDONE: the game put Noctis back' in x.log and 'SWAP Ignis FAILED' in x.log and 'refused' not in x.log and 'SHORT DONE: NOT ALL' in x.log, 'short: says when the game undoes a change, and still asks for the next one')
    x = g['short-party']; check('SHORT: playing Gladiolus by party change' in x.log and 'SHORT DONE: walked out' in x.log and x.text.count('ASK party') == 3 and x.text.count('ASK') == 3 and not x.end['violations'], 'short: Way=party uses only the party change')
    x = g['short-noparty']; check('has no party change' in x.log and 'ASK party' not in x.text and 'by direct change' in x.log and not x.end['violations'], 'short: Way=party falls back with an older mod')
    x = g['short-lost']; check('Gladiolus was LOST, now playing Noctis' in x.log and 'SHORT DONE: NOT ALL' in x.log, 'short: says when Gladio cannot be taken back')

def ground():
    """Mode=ground: how far out the game keeps solid ground."""
    g = {
        'ground': Game('ground', 'Mode=ground', '--seconds', 130, '--walk', 0, '--loaded', 500, '--mod2', 1, points='250 73 200 73\n100 73 550 73\n900 73 200 73\n'),
        'nopoints': Game('nopoints', 'Mode=ground', '--seconds', 8, '--walk', 0, '--mod2', 1)}
    for x in g.values(): x.done()
    x = g['ground']; print('     ' + '\n     '.join(re.findall('(?:GROUND|POINT|PLAYER).*', x.log)))
    check('as Noctis solid at 2 of 3 points, farthest 350; as Gladiolus solid at 2 of 3, farthest 350; walked 2 and 2, player slipped 0, 0 missed' in x.log and not x.end['violations'], 'ground: finds how far the ground goes, as Noctis and as Gladiolus')
    check('STOP: LucisTogether-points.txt is missing' in g['nopoints'].log, 'ground: says when it has no points')

def singles():
    g = {
        'probe': Game('probe', 'Mode=probe', '--seconds', 18, '--import', 1, '--ballast', 512),
        'unaligned': Game('unaligned', 'Mode=probe', '--seconds', 18, '--misalign', 1),
        'plain': Game('plain', 'Mode=off', '--seconds', 5),
        'locked': Game('locked', 'Mode=probe\nLOCK', '--seconds', 18), 'locked2': Game('locked2', 'Mode=probe\nLOCK', '--seconds', 18),
        'moves': Game('moves', 'Mode=moves', '--seconds', 72, '--walk', 0, '--mod2', 1),
        'strong': Game('strong', 'Mode=moves', '--seconds', 72, '--walk', 0, '--lift', 270),
        'fight': Game('fight', 'Mode=fight\nFightDelay=9', '--seconds', 80, '--battle', 4, '--ordinary', 3, '--health', 1500, '--walk', 0, '--hits', 2, '--mod2', 1),
        'plainfight': Game('plainfight', 'Mode=fight\nFightDelay=9', '--seconds', 80, '--battle', 4, '--health', 1500, '--walk', 0, '--hits', 2, '--mod2', 1, '--lite', 1),
        'tipfight': Game('tipfight', 'Mode=fight\nFightDelay=5', '--seconds', 85, '--health', 1500, '--walk', 0, '--hits', 2, '--mod2', 1, '--stall', 20, '--for', 9),
        'world': Game('world', 'Mode=world', '--seconds', 75, '--walk', 0, '--hits', 2, '--mod2', 1, '--world', 1, '--wild', 0),
        'calm': Game('calm', 'Mode=fight\nFightDelay=5', '--seconds', 120, '--walk', 0, '--hits', 2, '--health', 4000, '--mod2', 1, '--shy', 2),
        'recovers': Game('recovers', 'Mode=fight\nFightDelay=5', '--seconds', 100, '--shy', 1, '--walk', 0, '--hits', 7, '--regen', 5, '--stubborn', 1, '--mod2', 1),
        'fightas': Game('fightas', 'Mode=fight\nFightDelay=5\nCharacter=Gladiolus', '--seconds', 80, '--walk', 0, '--hits', 2, '--health', 1500, '--mod2', 1),
        'nofight': Game('nofight', 'Mode=fight\nFightDelay=5', '--seconds', 14, '--walk', 0),
        'roam': Game('roam', 'Mode=roam', '--seconds', 200, '--walk', 0, '--wall', 160, '--loaded', 210, '--mod2', 1),
        'swap': Game('swap', 'Mode=swap', '--seconds', 125, '--walk', 0, '--mod2', 1),
        'request': Game('request', 'Mode=swap', '--seconds', 160, '--walk', 0, '--mod2', 1, '--parties', 0, '--direct', 0),
        'olddirect': Game('olddirect', 'Mode=swap', '--seconds', 125, '--walk', 0, '--mod2', 1, '--features', 11),
        'leave': Game('leave', 'Mode=leave\nHeldKey=1', '--seconds', 250, '--walk', 0, '--mod2', 1, '--leave', 80, '--stuck', 130, '--undo', 1),
        'leave1': Game('leave1', 'Mode=leave', '--seconds', 45, '--walk', 0, '--leave', 60, '--stuck', 130),
        'go': Game('go', 'Mode=go', '--seconds', 430, '--walk', 0, '--mod2', 1, '--features', 31231, '--scene', 20),
        'go-hidden': Game('go-hidden', 'Mode=go', '--seconds', 430, '--walk', 0, '--mod2', 1, '--features', 31231, '--keeps', 1),
        'go-stuck': Game('go-stuck', 'Mode=go', '--seconds', 390, '--walk', 0, '--mod2', 1, '--features', 6655, '--refuse', 2),
        'party': Game('party', 'Mode=party', '--seconds', 180, '--walk', 0, '--mod2', 1, '--features', 31487),
        'party1': Game('party1', 'Mode=party', '--seconds', 80, '--walk', 0, '--mod2', 1, '--features', 31487, '--party', 1),
        'picky': Game('picky', 'Mode=party', '--seconds', 240, '--walk', 0, '--mod2', 1, '--features', 31487, '--picky', 1),
        'party0': Game('party0', 'Mode=party', '--seconds', 14, '--walk', 0, '--mod2', 1),
        'absent': Game('absent', 'Mode=swap', '--seconds', 80, '--walk', 0, '--mod2', 1, '--party', 11),
        'oldmod': Game('oldmod', 'Mode=swap', '--seconds', 14, '--walk', 0),
        'moves1': Game('moves1', 'Mode=moves', '--seconds', 72, '--walk', 0),
        'all': Game('all', 'Mode=all', '--seconds', 460, '--walk', 0, '--mod2', 1, '--loaded', 210),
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
    m = g['moves']; heads = re.findall(r'TURN (\S+) want=(\S+) got=(\S+), .* (\w+)\n', m.log); jumps = re.findall('JUMP.*', m.log); print('     ' + '\n     '.join(jumps))
    true = [r[9] for r in m.rows]
    check(len(heads) == 8 and all(h[3] == 'ok' for h in heads) and all(any(abs((float(h[2]) - y + 180) % 360 - 180) < 3 for y in true) for h in heads), 'moves: turns and walks end facing the right way, as the script reports')
    check('MOVES DONE: turns PASS, jumps PASS' in m.log and ', 0 missed' in m.log and m.log.count('SHOT') == 18, 'moves: jumps reach the right height with the recorded FFXV response')
    peaks = [float(x) for x in re.findall(r'JUMP (?:jump|run)\S+ peak=(\S+)', g['strong'].log)]
    check(peaks[0] > 1.8 and all(1.1 < p < 1.95 for p in peaks[2:]), 'moves: a stronger push than recorded is learned within two jumps: ' + ' '.join(map(str, peaks)))
    f = g['fight']; trials = re.findall(r'TRIAL (\S+) (\w+): (.*)', f.log); print('     ' + '\n     '.join(' '.join(t) for t in trials))
    check([t[0] for t in trials] == ['create', 'friend-damage', 'own-damage', 'battle', 'companion', 'attack', 'steer', 'aim', 'last-hit', 'end', 'second'] and 'FIGHT DONE: PASS' in f.log and f.log.count('SHOT') == 7 and re.search('the party was hurt [1-9] more times', f.log) and 'by itself' in f.log, 'fight: the one-PC check passes against the stand-in')
    check('Ordinary enemy 3: character 5002, health 302' in f.log and 'Ordinary enemies listed: 3' in f.log, 'fight: the enemies of an ordinary battle are listed first')
    check('FIGHT created=2 killed=1' in f.text and 'alive=0' in f.text and not f.end['violations'], 'fight: two enemies created, one beaten, one removed')
    x = g['plainfight']; check([t[0] for t in re.findall(r'TRIAL (\S+) (\w+): (.*)', x.log)] == ['create', 'friend-damage', 'own-damage', 'battle', 'companion', 'steer', 'last-hit', 'end', 'second'] and 'FIGHT DONE: PASS' in x.log and 'without party health and targets' in x.log and not x.end['violations'], 'fight: the plain script, which has fewer vectors, passes too')
    x = g['tipfight']; check('The script goes on' in x.log and x.log.count('Live script found') == 1 and 'FIGHT DONE: PASS' in x.log and not x.end['violations'], 'fight: a tip that stops the script for 9 s does not need a new search')
    x = g['world']; print('     ' + '\n     '.join(re.findall('WORLD .*', x.log))); check(list(re.findall(r'WORLD ([\w-]+) PASS:', x.log)) == ['make', 'follow', 'battle', 'alive', 'attack', 'host-beats-it', 'host-loses-it', 'calm'] and 'WORLD DONE: PASS' in x.log and 'created=2' in x.text and not x.end['violations'], 'world: with a made-up host, the missing enemies are made, follow, fight, and go when the host\'s do')
    x = g['calm']; check('TRIAL attack FAIL: it never hurt anyone in the party' in x.log and 'Fight order 12' in x.log and 'FIGHT DONE: FAIL' in x.log and x.log.count(' FAIL: ') == 1, 'fight: an enemy that never attacks fails the check, and only that step')
    x = g['recovers']; check('FIGHT DONE: PASS' in x.log and 'only after we chose its target' in x.log and 'killed=1' in x.text and not x.end['violations'], 'fight: an enemy that keeps recovering health still falls to the friend\'s last hit')
    x = g['fightas']; check('Trial: playing Gladiolus, companion Noctis' in x.log and 'FIGHT DONE: PASS' in x.log and not x.end['violations'], 'fight: the same check passes while playing Gladiolus')
    check('Shared fight ready' not in g['nofight'].log and not g['nofight'].end['violations'], 'fight: a mod without the fight is left alone')
    r = g['roam']; done = (re.search('ROAM DONE.*', r.log) or ['missing'])[0]; print('     ' + done)
    check('place PASS' in done and 'meeting again PASS' in done and 'PLACED' in r.log and 'DIRECT 200 units: ok' in r.log and 'FALLING' in r.log and ', 0 missed' in done, 'roam: walked out past a wall, was placed at every mark and came back')
    x = g['swap']; print('     ' + '\n     '.join(re.findall('SWAPS? .*', x.log)))
    check('SWAPS DONE: 4 of 4 changes, 12 of 12 companions, 12 of 12 turns, 0 missed, PASS' in x.log and x.log.count(', party change') == 4 and x.text.count('ASK') == x.text.count('ASK party') == 4, 'swap: plays all four, and all 12 companions walk and turn on command')
    x = g['request']; check('SWAPS DONE: 4 of 4 changes, 12 of 12 companions, 12 of 12 turns, 0 missed, PASS' in x.log and x.log.count(', game switch') == 4 and x.text.count('ASK party') == x.text.count('ASK direct') == 1, 'swap: finds the game switch when the party and direct changes are ignored, then keeps using it')
    x = g['olddirect']; check('12 of 12 turns, 0 missed, PASS' in x.log and x.log.count(', direct change') == 4 and 'ASK switch' not in x.text, 'swap: a 2.0 script without the switch event still gets the direct change')
    x = g['leave']; print('     ' + '\n     '.join(re.findall('LEAVE.*(?:playing|STANDS|WALKED|NO CHANGE|PUT BACK|paused|DONE).*|.*again', x.log)))
    check(all(a in x.log for a in ('LEAVE: the game was paused', 'LEAVE 1 locked-switch: WALKED', 'LEAVE 2 full-change: WALKED', 'Gladiolus does not answer. Taking him again', 'LEAVE 3 direct-change: WALKED', 'LEAVE DONE')), 'leave: tries one way after each load, survives the tips, and takes a stuck character again')
    x = g['leave1']; check('LEAVE 1 1.9.1-join: WALKED' in x.log and 'LEAVE DONE' in x.log, 'leave: follows the 1.9.1 join')
    for name, end in (('party', 15), ('party1', 1), ('picky', 15)):
        x = g[name]; print('     ' + '\n     '.join(re.findall(r'PARTY.*', x.log))); check('PASS' in x.log and x.end['party'] == x.end['here'] == end and x.end['saving'] and not x.end['violations'], '%s: members go and come back, and the first party is there at the end' % name)
    check(g['picky'].log.count('the other way, ok') == 3 and 'the other way' not in g['party'].log, 'party: the second way brings back whoever the first did not')
    check('STOP: this mod cannot change the party' in g['party0'].log and 'SET' not in g['party0'].text, 'party: refuses a mod without the commands')
    x = g['go']; print('     ' + '\n     '.join(re.findall(r'GO.*', x.log))); check(x.end['trips'] == 4 and 'that is a stop' in x.log and x.log.count(', ok') == 3 and 'playing Gladiolus' in x.log and 'GO DONE' in x.log and not x.end['violations'], 'go: three trips on one PC, the last with a stop, then a change of character')
    check('CUT SHORT' not in x.text and x.log.index('SHOT go-0') < x.log.index('TRAVEL: going') and 'FREED' not in x.text and x.text.count('GOING') == 4 and 'waiting, FFXV shows a scene' in x.log and x.log.count('FFXV shows its displays,') == 4, "go: the first trip waits until FFXV has shown the loaded save")
    x = g['go-hidden']; check('GO DONE' in x.log and x.text.count('FREED') == 4 and x.log.count("with the mod's help") == 4 and 'STILL HIDES' not in x.log and not x.end['violations'], 'go: brings the displays and the menu back when FFXV leaves them hidden')
    x = g['go-stuck']; check('TRAVEL FAILED' in x.log and 'STOP: trip 1 found no ground' in x.log and 'GO 2' not in x.log and x.end['saving'] == 1, 'go: stops after a trip that fails')
    x = g['absent']; check('SWAP Prompto refused: Prompto is not in your party' in x.log and 'SWAPS DONE: 3 of 4 changes' in x.log, 'swap: a missing party member is refused')
    check('STOP: the 2.0 mod is not loaded' in g['oldmod'].log and g['oldmod'].end['commands'] == 0, 'swap: says when the old mod is loaded')
    check('MOVES DONE: turns NOT PROVEN, jumps PASS' in g['moves1'].log, 'moves: works with the 1.9.1 mod, which cannot report turns')
    x = g['all']; print('     ' + '\n     '.join(re.findall('(?:SWAPS|SMOOTH|MOVES|ROAM|ALL) DONE.*', x.log)))
    check(re.search('12 of 12 turns, 0 missed, PASS.*SMOOTH DONE: 6 of 6.*turns PASS, jumps PASS.*place PASS.*meeting again PASS, 0 missed.*ALL DONE', x.log, re.S) and not x.end['violations'], 'all: the four checks run in one launch')
    s = g['smooth']; legs = re.findall(r'SMOOTH (\S+) at .*', s.log); print('     ' + '\n     '.join(re.findall(r'SMOOTH \S+ at .*', s.log)))
    check(len(legs) == 6 and 'SMOOTH DONE: 6 of 6 legs even' in s.log and s.log.count('FILM') == 6, 'smooth: companion walks, jogs and runs at an even pace')
    d = g['demo']; check(d.end['moved'] > 3 and d.log.count('Live script found') >= 2 and ' BATTLE' in d.log, 'demo: companion walked %.1f units, recovered after reload and battle' % d.end['moved'])


def pair(name, hostArgs, joinArgs, seconds=45):
    h = Game(name + '-host', 'Mode=host\nInvite=' + INVITE, '--seconds', seconds, *hostArgs)
    j = Game(name + '-join', 'Mode=join\nInvite=' + INVITE, '--seconds', seconds, '--seed', 2, *joinArgs)
    return h.done(), j.done()
def follows(a, b, what, last=8000):
    e = sorted(d for t, d in track(a, b, 0) if t > a.rows[-1][0] - last); mid = e[len(e) // 2] if e else 99
    check(mid < 1.0, '%s: median error %.2f units' % (what, mid))
def cast(g): return tuple(int(v) for v in g.rows[-1][10:12]) # who this copy plays, and its companion, in the game's numbering
def settled(name, a, b, want): check(cast(a) == want and cast(b) == want[::-1] and not a.end['violations'] and not b.end['violations'], '%s: host plays %d and joiner %d, each follows the other' % (name, *want))
new = ['--mod2', 1]
def basics():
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
    check('The script goes on' in back and back.count('Live script found') == 0, 'the host finds the same script again without a new search')
    h, j = pair('blip', ['--walk', 0, '--stall', 25, '--blip', 700], ['--walk', 0], 34) # a short hitch, as seen on two real PCs
    check('Friend is in a menu' not in j.log and 'Searching again' not in h.log and 'Peer live, reconnects=0' in j.log and 'reconnects=1' not in j.log and not h.end['violations'], 'a hitch of 0.7 s is not called a menu and keeps the connection')
def party(): # the two nobody plays stand in the same places in both games, also through character changes
    more = [*new, '--features', 191 + 4096, '--walk', 0]
    h = Game('party-host', 'Mode=host\nInvite=' + INVITE, '--seconds', 62, *more, '--menu-at', 42, '--menu-to', 2); j = Game('party-join', 'Mode=join\nInvite=' + INVITE, '--seconds', 62, '--seed', 2, *more, '--menu-at', 30, '--menu-to', 3)
    h.done(); j.done(); places = [[[float(x) for x in l.split()[1:]] for l in g.text.splitlines() if l.startswith('PARTY ')] for g in (h, j)]; end = places[1][-1][0]; cast = [[(r[0], int(r[10])) for r in g.rows] for g in (h, j)]
    for name, a, b in (('at first', end - 40000, end - 34000), ('after the joiner changed', end - 24000, end - 21500), ('after the host changed', end - 12000, end - 3000)):
        gaps = [max(math.dist(p[1 + 2 * k:3 + 2 * k], q[1 + 2 * k:3 + 2 * k]) for k in range(4)) for p in places[1] if a < p[0] < b for q in [min(places[0], key=lambda q: abs(q[0] - p[0]))]]
        mid = sorted(gaps)[len(gaps) // 2] if gaps else 99; check(mid < 1.2, 'party %s: all four within %.2f units of each other in the middle, %.2f at most' % (name, mid, max(gaps or [99])))
    jumps = [max(math.dist(p[1 + 2 * k:3 + 2 * k], q[1 + 2 * k:3 + 2 * k]) for p, q in zip(r, r[1:]) if p[0] > end - 36000 for k in range(4)) for r in places]
    check(max(jumps) < 1.5, 'party: nobody jumps on either screen when a player changes character: largest step %.2f and %.2f units' % tuple(jumps))
    check('Party members ready' in h.log and 'PARTYSUM orders=0' in h.text and not h.end['violations'] and not j.end['violations'], "party: only the guest's game gets orders, never for a played character")
def party_far(): # the host walks off with the two nobody plays, and they leave the guest's side too (3 units is about half a second of their walking)
    more = [*new, '--features', 191 + 4096, '--walk', 0, '--along', 1]
    h, j = pair('party-far', ['--trek', 200, *more], more, 62)
    places = [[[float(x) for x in l.split()[1:]] for l in g.text.splitlines() if l.startswith('PARTY ')] for g in (h, j)]; top = max(places[0], key=lambda p: p[1])[0]
    both = [(p, min(places[0], key=lambda q: abs(q[0] - p[0]))) for p in places[1] if abs(p[0] - top) < 4000]
    gap = sorted(max(math.dist(p[1 + 2 * k:3 + 2 * k], q[1 + 2 * k:3 + 2 * k]) for k in (2, 3)) for p, q in both); away = min([math.dist(p[1 + 2 * k:3 + 2 * k], p[3:5]) for p, q in both for k in (2, 3)] or [0])
    check(gap and gap[len(gap) // 2] < 3 and away > 150 and not h.end['violations'] and not j.end['violations'], "party far: with the host 200 units away, the two nobody plays are %.0f units from the guest and within %.2f of the host's" % (away, gap[len(gap) // 2] if gap else 99))
def rejoin(): # the friend leaves and joins the same session again
    h = Game('rejoin-host', 'Mode=host\nInvite=' + INVITE, '--seconds', 58, '--walk', 0, *new)
    for n in (1, 2): j = Game('rejoin-join%d' % n, 'Mode=join\nInvite=' + INVITE, '--seconds', 24, '--seed', 2, *new).done()
    h.done(); check(h.log.count('Peer live') >= 2 and 'Peer live' in j.log and not h.end['violations'], 'a friend who left joins again with the same invite'); follows(j, h, 'after joining again', 12000)
def apart():
    h, j = pair('apart', ['--trek', 130, '--walk', 0, *new], ['--walk', 0, *new], 96)
    end = math.hypot(j.rows[-1][6] - h.rows[-1][2], j.rows[-1][8] - h.rows[-1][4]); follow = max(r[6] for r in j.rows) - 102
    check(120 < follow and end < .65, 'friend went 130 units away and the companion went along for %.0f, back to %.2f' % (follow, end))
    h, j = pair('ground-ends', ['--trek', 230, '--walk', 0, *new], ['--walk', 0, '--loaded', 105, *new], 120)
    end = math.hypot(j.rows[-1][6] - h.rows[-1][2], j.rows[-1][8] - h.rows[-1][4]); top = max(h.rows, key=lambda r: r[2])[0]
    follow = max(r[6] for r in j.rows) - 102; home = [r[6] - r[2] for r in j.rows if abs(r[0] - top) < 3000]
    check(100 < follow < 150 and home and max(map(abs, home)) < 12 and j.text.count('PLACE') < 6 and end < .65, 'friend went 230 units away and the ground ended at 105: companion went to %.0f, was back with the player (%.0f away), then rejoined to %.2f' % (follow, max(map(abs, home)), end))
def far_battle(): # the host walks far off and gets into a battle of their own there. Later the guest gets into one too
    more = ['--walk', 0, '--calls', 1, '--hits', 1, '--features', 191 + 4096 + 32768, *new]
    h, j = pair('far-battle', ['--trek', 250, '--battle', 42, '--battle-for', 12, *more], ['--battle', 50, '--battle-for', 10, *more, '--slow', 18], 75)
    for who, x, y in (("the guest's", j, h), ("the host's", h, j)):
        e = track(x, y, 0); off = [d for t, d in e if t > h.rows[200][0] and d > 10]
        check(not off and len(e) > 400, "far battle: in %s game the friend's character stays with the friend, %d of %d updates away from them" % (who, len(off), len(e)))
    check(not h.end['violations'] and not j.end['violations'], 'far battle: only allowed orders')
def far_slow(): # an older script holds the companion for 42 s, which is fewer updates on a slower PC
    more = ['--walk', 0, '--calls', 1, '--slow', 25, *new]
    h, j = pair('far-slow', ['--trek', 400, *more], more, 75)
    check(not h.text.count('CALLED') + j.text.count('CALLED') and max(r[6] for r in j.rows) > 300, "slow PC: a friend on a long walk is not called back, %.0f units out" % (max(r[6] for r in j.rows) - 100))
def far_check(): # Mode=far, the one-PC check. It must also see the fault with a script that lets go in a battle
    points = '350 73 200 73\n'; more = ['--seconds', 165, '--walk', 0, '--calls', 1, '--hits', 400, '--health', 1000000, *new]
    a = Game('far-new', 'Mode=far', *more, '--features', 191 + 4096 + 32768, points=points); b = Game('far-old', 'Mode=far', *more, '--features', 191 + 4096, points=points)
    a.done(); b.done()
    for x in (a, b): print('     ' + '\n     '.join(re.findall('(?:FAR|STOP).*', x.log)[:14]))
    check('FAR DONE: PASS' in a.log and not a.end['violations'], 'far check: passes while the script keeps hold of him')
    check('FAR walk: PASS' in b.log and 'FAR battle: FAIL' in b.log and 'FAR DONE: FAIL' in b.log, 'far check: sees him being called with the older script')
def walls():
    h, j = pair('behind-wall', ['--trek', 25, '--walk', 0, *new], ['--walk', 0, '--wall', 110, *new], 48)
    check(j.end['placed'] >= 1 and max(r[6] for r in j.rows) > 120, 'companion stuck behind a wall was placed beside the friend')
    h, j = pair('old-mod', ['--trek', 25, '--walk', 0], ['--walk', 0, '--wall', 110], 45)
    check(not h.end['violations'] and not j.end['violations'] and j.end['placed'] == 0, 'the 1.9.1 script never gets a place command')
def chosen():
    h = Game('cast-host', 'Mode=host\nCharacter=prompto\nInvite=' + INVITE, '--seconds', 40, *new); j = Game('cast-join', 'Mode=join\nCharacter=ignis\nInvite=' + INVITE, '--seconds', 40, '--seed', 2, *new)
    h.done(); j.done(); settled('chosen characters', h, j, (2, 3)); follows(h, j, "host's Ignis"); follows(j, h, "joiner's Prompto")
    h = Game('clash-host', 'Mode=host\nCharacter=ignis\nInvite=' + INVITE, '--seconds', 40, *new); j = Game('clash-join', 'Mode=join\nCharacter=ignis\nInvite=' + INVITE, '--seconds', 40, '--seed', 2, *new)
    h.done(); j.done(); check(cast(h)[0] == 3 and cast(j)[0] != 3 and cast(h)[1] == cast(j)[0] and cast(j)[1] == 3, 'both want Ignis: host keeps him, joiner plays %d' % cast(j)[0]); follows(h, j, 'after the clash')
def changed():
    h = Game('menu-host', 'Mode=host\nInvite=' + INVITE, '--seconds', 45, '--menu-at', 22, '--menu-to', 2, *new); j = Game('menu-join', 'Mode=join\nInvite=' + INVITE, '--seconds', 45, '--seed', 2, '--menu-at', 30, '--menu-to', 2, *new)
    h.done(); j.done(); settled("the game's own menu: a free character is kept, the friend's is given back", h, j, (2, 1)); check('PLAYING 2' in j.text and j.text.rstrip().count('PLAYING') >= 3, 'joiner took Prompto in the menu and was switched back'); follows(h, j, 'after menu changes')
    h = Game('quest-host', 'Mode=host\nInvite=' + INVITE, '--seconds', 60, '--walk', 0, *new); j = Game('quest-join', 'Mode=join\nInvite=' + INVITE, '--seconds', 60, '--walk', 0, '--seed', 2, '--stall', 30, '--for', 9, '--menu-at', 30, '--menu-to', 0, *new)
    h.done(); j.done(); settled('a quest screen gives the joiner Noctis back: he gets Gladio again', h, j, (0, 1)); check('Playing Noctis' in j.log.split('Playing Gladiolus')[1], 'the joiner really was Noctis for a moment'); follows(h, j, 'after the quest screen')
    h = Game('freeze-host', 'Mode=host\nInvite=' + INVITE, '--seconds', 70, '--walk', 0, '--live', 1, '--features', 59, *new); j = Game('freeze-join', 'Mode=join\nHeldKey=1\nInvite=' + INVITE, '--seconds', 60, '--walk', 0, '--seed', 2, '--live', 1, '--features', 59, '--out', 25, '--stuck', 130, *new)
    h.done(); j.done(); own = [q[2] for q in j.rows]; seen = [q[6] for q in h.rows]
    check('Taking him again' in j.log and max(own) > 170 and max(seen) > 190 and h.log.split('Friend plays Gladiolus')[1].count('Friend plays') == 0 and 'Peer quiet' not in j.log and not h.end['violations'] and not j.end['violations'],
          'a joiner who freezes outside Hammerhead is taken again and walks on to %.0f, and the host sees Gladio up to the 100-unit limit, %.0f' % (max(own), max(seen)))
    h = Game('mixed-host', 'Mode=host\nCharacter=ignis\nInvite=' + INVITE, '--seconds', 40, *new); j = Game('mixed-join', 'Mode=join\nInvite=' + INVITE, '--seconds', 40, '--seed', 2)
    h.done(); j.done(); check(cast(h) == (3, 1) and cast(j) == (1, 0), 'a joiner with the 1.9.1 mod still links with a host on 2.0'); follows(h, j, 'mixed mods')
def herded(late=0):
    # The guest's two stand between the host's three. Which one they pair with depends on whose game lists them first: the
    # host's first two, or with a guest whose battle begins later the nearest, its last two. The one left over is made.
    fields = ['--world', 1, '--lasting', 1, '--walk', 0, '--features', 4287, *new]
    h, j = pair('herd%d' % late, [*fields, '--battle', 12, '--hit-wild', 0, '--force', 9, '--shift', 0], [*fields, '--battle', 12 + late, '--hit-wild', 1, '--force', 4, '--until', 500, '--shift', 4, '--wild', 2, '--stall', 20 + late, '--for', 6], 45 + late)
    wild = lambda g: [[float(v) for v in re.findall(r'-?[\d.]+', l)] for l in g.text.splitlines() if l.startswith('WILD')]
    a, b = wild(h), wild(j); print('     host', a, '\n     guest', b); s = int(b[0][0] > 0); rest = a[2 - s]; mine = a[1 + s]
    gone, made = int(re.findall(r'taken away: (\d+)', j.log)[-1]), int(re.search(r'created=(\d+)', j.text)[1]) # one that was on its way when the guest's own turned up is taken away again
    check(a[0][0] <= 0 and (b[0][0] <= 0 or abs(b[0][0] - a[1][0]) <= 8 and abs(b[0][2] - a[1][2]) < 1.1) and 490 < mine[0] <= 500 and abs(mine[0] - b[1][0]) <= 8 and rest[0] == 800 and not rest[3] and abs(mine[2] - b[1][2]) < 1.1 and 1 <= made <= 2 and made - gone == 1 and 'created=0' in h.text and 'shared with the friend: 3, only here: 0' in h.log and re.search(r'enemy \d: kind \d+ health (?:[1-6]\d\d|[1-9]\d?)/800 taken off [1-9]', j.log) and not h.end['violations'] and not j.end['violations'],
          'ordinary enemies: what one game hits loses the same health in the other, after a pause too, and one that only the host had is made for the guest' + (', who lists its own later' if late else ''))
    if late: check(s == 1, 'ordinary enemies: the nearest are paired when all are known')
def brought():
    fields = ['--world', 1, '--walk', 0, '--features', 4287, *new]
    h = Game('brought-h', 'Mode=host\nInvite=' + INVITE, '--seconds', 36, '--battle', 12, '--lasting', 1, '--hits', 2, *fields); j = Game('brought-j', 'Mode=join\nInvite=' + INVITE, '--seconds', 62, '--seed', 2, '--wild', 0, '--hits', 2, *fields); h.done(); j.done()
    end = (re.search('PLACES.*', j.text) or [''])[0]; print('     guest', end)
    check('made here so far: 3, refused: 0' in j.log and 'Fight order 9, start the battle' in j.log and 'Native battle ended' in j.log and "Copies of the host's enemies are gone" in j.log and 'removed=3 created=3' in end and 'created=0' in h.text and not h.end['violations'] and not j.end['violations'],
          'ordinary enemies: a guest outside the battle gets all of them and the battle too, and both end when the host leaves')
def lasting(): # the host beats all three in turn. The guest's battle belongs to one of its copies, and must go on for the others
    fields = ['--world', 1, '--walk', 0, '--hits', 2, '--features', 4287, *new]
    h, j = pair('last', [*fields, '--battle', 12, '--lasting', 1, '--hit-wild', 0, '--next', 1, '--force', 14], [*fields, '--wild', 0], 50)
    made, gone = j.text.count('AREA made'), j.text.count('AREA gone'); on = re.findall(r'^(\d+):(\d+):([\d.]+).*Native battle (started|ended)', j.log, re.M); at = [(int(a) * 3600 + int(b) * 60 + float(c), d) for a, b, c, d in on]
    gaps = [b[0] - a[0] for a, b in zip(at, at[1:]) if (a[1], b[1]) == ('ended', 'started')]; print('     areas', made, gone, 'gaps', gaps, at)
    check('made here so far: 3, refused: 0' in j.log and made >= 2 and len(gaps) == made - 1 and max(gaps) < 1.6 and on[-1][3] == 'ended' and clean(h, j), 'ordinary enemies: when the one that holds the battle dies, the battle goes on around the next, and ends after the last')
def bodies(): # a beaten enemy's body lies there for half a minute. The battle may not wait for that
    fields = ['--world', 1, '--walk', 0, '--hits', 2, '--features', 4287, '--bodies', 300, '--keep', 1, *new]
    h, j = pair('bodies', [*fields, '--battle', 12, '--lasting', 1, '--hit-wild', 0, '--next', 1, '--force', 25], [*fields, '--wild', 0], 50)
    at = lambda s: [int(a) * 3600 + int(b) * 60 + float(c) for a, b, c in re.findall(r'^(\d+):(\d+):([\d.]+) ' + s, j.log, re.M)]
    alive, over = at(r'enemy \d: kind \d+ health [1-9]'), at('Native battle ended'); print('     last alive', alive[-1:], 'battle over', over)
    check('made here so far: 3, refused: 0' in j.log and len(over) == 1 and -1 < over[0] - alive[-1] < 6 and max(at(r'enemy \d: kind \d+ health (?:0|-\d+)/'), default=0) > over[0] + 5 and clean(h, j), 'ordinary enemies: the battle ends soon after the last one falls, while the bodies still lie there')
go = [*new, '--features', 31231]
def trip(name, seconds, hostArgs, joinArgs): # the joiner starts later than the host
    h = Game(name + '-host', 'Mode=host\nInvite=' + INVITE, '--seconds', seconds + 22, '--at-x', 20900, '--at-z', 13800, '--walk', 0, *hostArgs)
    j = Game(name + '-join', 'Mode=join\nInvite=' + INVITE, '--seconds', seconds, '--seed', 2, '--title', 14, '--walk', 0, *joinArgs); h.done(); j.done(); print('     ' + '\n     '.join(re.findall(r'TRAVEL.*|Joined before.*|Friend found before.*', j.log))); return h, j
def travel():
    """The second player joins at the main menu, loads a save far away, and is taken to the host."""
    h, j = trip('title', 70, go, go)
    check('Friend found before a save is loaded' in j.log and 'Friend is in a menu or loading' in h.log, 'main menu: both games see each other before the save is loaded')
    check(j.end['trips'] == 1 and 'WENT 1 21000.00 73.2' in j.text and j.text.count('SHOWN') == 1 and 'PLAYING' not in j.text.split('WENT')[0], 'main menu: taken to the host once, and before becoming Gladio')
    check(j.end['saving'] == 0 and j.end['blocks'] >= 2, 'main menu: saving is off, and switched off again after the trip'); settled('after the trip', h, j, (0, 1)); follows(h, j, "host's Gladio"); follows(j, h, "joiner's Noctis")
def detour():
    h, j = trip('title-again', 330, [*new], [*go, '--refuse', 1]) # the host has alpha 5
    check(j.end['trips'] == 1 and 'WENT 0 ' in j.text and 'was not moved' in j.log, 'if the area is not loaded anew the player is moved, and an alpha 5 host works'); settled('after the second try', h, j, (0, 1))
    h, j = trip('title-anew', 95, go, [*go, '--refuse', 3]); check(j.end['trips'] == 1 and 'WENT 1 ' in j.text and j.end['saving'] == 0, 'the trip also works if the script is loaded anew with the area'); settled('after the script came back', h, j, (0, 1))
def refused():
    h, j = trip('title-fail', 420, go, [*go, '--refuse', 2]); check(j.end['trips'] == 0 and j.end['saving'] == 1 and 'TRAVEL FAILED' in j.log and cast(j) == (1, 0) and not j.end['violations'], 'if no way works, saving is back on and the player plays on as Gladio')
    h, j = trip('title-story', 45, [*new, '--features', 30975], go); check(j.end['blocks'] == 0 and 'story area' in j.log and cast(j) == (1, 0), 'nobody is taken into a story area')
    h, j = trip('title-old', 45, go, [*new]); check(j.end['blocks'] == 0 and cast(j) == (1, 0), 'the alpha 5 mod never gets the command')
def interop():
    for role in ('join', 'host'): # shipped C# link as the other player
        mine = 'host' if role == 'join' else 'join'
        c = None if role == 'join' else mono('host', KEY, '32')
        x = Game('interop-' + mine, 'Mode=%s\nInvite=%s' % (mine, INVITE), '--seconds', 30, '--walk', 0)
        c = c or (time.sleep(3), mono('join', KEY, '26'))[1]
        x.done(); t = c.communicate(timeout=60)[0].strip()
        check(x.end['moved'] > 1 and int(re.search(r'received=(\d+)', t)[1]) > 60, 'DLL as %s with the overlay C# code as %s: %s' % (mine, role, t))
    # The script used for live checks, hosting for a DLL that joins.
    c = subprocess.Popen(['mono', tmp + '/Peer.exe', 'live', 'host', INVITE], stdout=subprocess.PIPE, text=True)
    x = Game('live-script', 'Mode=join\nInvite=' + INVITE, '--seconds', 58, '--walk', 0, '--jump', 20, '--again', 6).done(); t = c.communicate(timeout=60)[0]
    peak = max(r[7] for r in x.rows); held = [round(r[9]) % 360 for r in x.rows]; yaws = {a for a, b in zip(held, held[8:]) if a == b} # headings kept for 0.8 s
    check('PEER DONE' in t and peak > 73.9 and len({0, 90, 180, 270} & {round(y / 10) * 10 % 360 for y in yaws}) >= 3, 'live check script: jump +%.2f, headings %s' % (peak - 73, sorted(yaws)))
    rises = [float(r) for r in re.findall('SEEN the player rise ([0-9.]+)', t)]; check(len(rises) >= 4 and all(1.1 < r < 1.6 for r in rises), 'live check script: it reports the player\'s own jumps: %s' % rises)
still = [*new, '--walk', 0]; keeps = ['--features', 31487]
def pact(name, seconds, hostIni, joinIni, hostArgs, joinArgs, mod=keeps):
    h = Game(name + '-host', 'Mode=host\n' + hostIni + '\nInvite=' + INVITE, '--seconds', seconds, *still, *mod, *hostArgs); j = Game(name + '-join', 'Mode=join\n' + joinIni + '\nInvite=' + INVITE, '--seconds', seconds, '--seed', 2, *still, *mod, *joinArgs)
    h.done(); j.done(); print('     ' + '\n     '.join('%s %s' % (who, l) for who, g in (('host:', h), ('join:', j)) for l in re.findall(r'PARTY.*|Playing.*', g.log))); return h, j
KEEP = 'KeepParty=1'
def kept():
    """The story leaves Noctis alone. The second player's character comes back, and goes again when the session ends."""
    h, j = pact('solo', 50, KEEP, KEEP, ['--party', 1], ['--party', 1]) # joining in a solo chapter
    check(h.end['party'] == 3 and j.end['party'] == 3, 'solo chapter: Gladio comes back on both PCs, and nobody else'); settled('solo chapter', h, j, (0, 1)); follows(h, j, "host's Gladio"); follows(j, h, "joiner's Noctis")
    h, j = pact('left', 60, KEEP + '\nEndAfter=45', KEEP, ['--solo', 22, '--bare', 1], []) # he leaves during the session, then the host leaves it
    check('PARTY: changed' in h.log and h.end['party'] == 1 and 'PARTY: put back' in h.log and h.text.count('SET') == 2 and h.text.count('LEAVE') == h.end['here'] == 1 and not h.end['violations'] and not j.end['violations'], "Gladio leaves during the session: he comes back, and goes again when it ends")
    h, j = pact('stood', 60, KEEP + '\nEndAfter=45', KEEP, ['--solo', 22], []) # out of the party, but still standing there, as in the live test
    check('PARTY: changed' in h.log and h.end['party'] == 1 and h.end['here'] == 15 and h.text.count('SET') == 2 and 'LEAVE' not in h.text and not h.end['violations'] and not j.end['violations'], 'Gladio leaves the party but not the spot: he is taken back into it, and the bodies of the story stay')
def tied():
    """Chapter 13 ties the companions to a spot instead of taking them away."""
    h, j = pact('tied', 65, KEEP + '\nEndAfter=50', KEEP, ['--party', 1, '--tied', 1], ['--party', 1, '--tied', 1])
    check(all('FREE 1' in g.text and g.text.count('FREE') == 1 and 'Gladiolus is free' in g.log and not g.end['violations'] for g in (h, j)) and j.end['party'] == 3, 'tied in chapter 13: Gladio is untied on both PCs, before anybody plays him')
    check('Playing Gladiolus' in j.log, 'tied: the joiner plays him')
    check('PARK' in h.text and h.end['party'] == 1 and h.text.index('PARK') > h.text.rindex('SET'), 'tied: the chapter gets them back when the session ends')
def staged():
    h, j = pact('staged', 70, KEEP + '\nTestSolo=1\nEndAfter=60', KEEP + '\nTestSolo=1', [], []) # a full party on both, sent away by the test itself
    check(all('SOLO: Noctis is alone now' in g.log and 'PARTY: changed' in g.log and g.text.count('LEAVE') >= 3 and not g.end['violations'] and not g.end['saving'] for g in (h, j)) and j.end['party'] == j.end['here'] == 3, 'two PCs, staged solo chapter: Gladio is sent away and comes back on both'); settled('staged solo chapter', h, j, (0, 1))
    check('PARTY: put back' in h.log and h.end['party'] == h.end['here'] == 1, 'staged solo chapter: the host is alone again after leaving')
def scripted():
    """The one-PC live check: a staged solo chapter with a scripted friend, without the menu."""
    for mine, theirs in (('join', 'host'), ('host', 'join')):
        x = Game('scripted-' + mine, 'Mode=%s\nInvite=%s\nEndAfter=100\nTestSolo=1\n%s' % (mine, INVITE, KEEP), '--seconds', 125, *still, *keeps); time.sleep(4)
        t = subprocess.run(['mono', tmp + '/Peer.exe', 'live', theirs, INVITE, '30'], stdout=subprocess.PIPE, text=True).stdout; x.done()
        print('     ' + '\n     '.join(re.findall('SOLO.*|PARTY.*|Playing.*|Asked.*|Friend.*', x.log)) + '\n' + t)
        party = 3 if mine == 'join' else 1                  # whoever plays Gladio cannot leave him behind
        check('PARTY: changed' in x.log and ('Playing Gladiolus' in x.log) == (mine == 'join') and x.end['party'] == x.end['here'] == party and x.end['moved'] > 3 and not x.end['violations'], 'scripted friend, %s: %s' % (mine, x.end))
def insists():
    h, j = pact('insist', 95, KEEP, KEEP, ['--solo', 20, '--insist', 9], []); check(h.text.count('SET') == 3 and h.end['party'] == 1 and 'does not let Gladiolus in' in h.log and not h.end['violations'], 'the story insists: the mod stops after three tries')
def unasked():
    h, j = pact('unasked', 40, '', '', ['--party', 1], ['--party', 1]); check('SET' not in h.text + j.text and h.end['party'] == 1, 'the party is never changed unless KeepParty=1 is set')
    h, j = pact('oldscript', 40, KEEP, KEEP, ['--party', 1], ['--party', 1], ['--features', 123]); check('SET' not in h.text + j.text, 'a mod without the party commands never gets one')
# The guest's clock follows the host's. Days are compared at matching moments.
def sky(g): return [[float(v) for v in l.split()[1:]] for l in g.text.splitlines() if l.startswith('SKY ')]
def off(a, b): # game seconds the guest is ahead, over time from the host's start, without whole days
    A, B = sky(a), sky(b); r = []
    for t, d, _ in B:
        q = min(A, key=lambda x: abs(x[0] - t)); e = d - q[1]
        if abs(q[0] - t) < 300: r.append(((t - A[0][0]) / 1000, (e - round(e)) * 86400))
    return r
def under(name, host, join, hs=40, js=40): return (Game('sky-%s-host' % name, 'Mode=host\nInvite=' + INVITE, '--seconds', hs, '--walk', 0, *new, *host), Game('sky-%s-join' % name, 'Mode=join\nInvite=' + INVITE, '--seconds', js, '--walk', 0, '--seed', 2, *new, *join))
def after(r, s): return max(abs(e) for t, e in r if t > s)
def orders(g): return [int(x) for x in re.findall(r'CLOCKORDER (\d)', g.text)]
def clean(*g): return not any(x.end['violations'] for x in g)
def skyMeets():
    h, j = [x.done() for x in under('hours', ['--clock', 2300, '--features', 191 + 4096], ['--clock', 1900, '--features', 191 + 4096])]; r = off(h, j)
    print('     ' + '\n     '.join(re.findall('Clock .*', j.log)[:6]))
    check(max(abs(e) for t, e in r) > 14000 and after(r, 25) < 30 and orders(j)[0] == 1 and not orders(h) and clean(h, j), 'clock: a guest 4 hours behind is set to the host\'s time, within %.0f game seconds, and the host\'s clock is never touched' % after(r, 25))
    h, j = [x.done() for x in under('load', ['--clock', 2356, '--stall', 22, '--restall', 30, '--for', 7], ['--clock', 5], 53, 60)]; r = off(h, j); ends = [sky(x)[-1] for x in (h, j)] # just before and after midnight, and the host's game stands still for 7 s, twice
    check(set(orders(j)) >= {3, 4} and not {1, 2} & set(orders(j)) and after(r, 50) < 25 and ends[1][2] == 32 and clean(h, j), 'clock: minutes apart, across midnight and while the host is in a menu twice, the guest only waits, and is within %.0f game seconds again' % after(r, 50))
def skyRests():
    h, j = [x.done() for x in under('rest', ['--clock', 2100, '--rest', 22], ['--clock', 2050], 40, 40)]; r = off(h, j)
    check(2 in orders(j) and 1 not in orders(j) and after(r, 30) < 30 and int(sky(j)[-1][1]) == int(sky(h)[-1][1]) == 4 and clean(h, j), 'clock: when the host camps, the guest wakes up on the same morning')
    h, j = [x.done() for x in under('gone', ['--clock', 1200], ['--clock', 1206], 19, 40)] # the host leaves while the guest waits for it
    check(3 in orders(j) and orders(j)[-1] == 4 and sky(j)[-1][2] == 32 and clean(h, j), 'clock: a guest whose host is gone gets its own clock back at normal speed')
def skyOdd():
    h, j = [x.done() for x in under('old', [], ['--clock', 900])]
    check(not orders(j) and clean(h, j), 'clock: with a host on an older mod, nothing changes')
    h, j = [x.done() for x in under('deaf', ['--clock', 1500], ['--clock', 900, '--deaf-clock', 1], 45, 45)]
    check(orders(j).count(1) == 5 and 'NOT following' in j.log and clean(h, j), 'clock: a game that ignores the new time is reported, and not asked all the time')
LINKED = {'sky-meets': skyMeets, 'sky-rests': skyRests, 'sky-odd': skyOdd, 'kept': kept, 'staged': staged, 'tied': tied, 'scripted': scripted, 'insists': insists, 'unasked': unasked, 'basics': basics, 'apart': apart, 'far-battle': far_battle, 'far-slow': far_slow, 'far-check': far_check, 'walls': walls, 'chosen': chosen, 'changed': changed, 'travel': travel, 'detour': detour, 'refused': refused, 'herded': herded, 'herded-late': lambda: herded(6), 'brought': brought, 'lasting': lasting, 'bodies': bodies, 'interop': interop, 'rejoin': rejoin, 'party': party, 'party-far': party_far}
def linked():
    """Two linked games at a time. They all use UDP port 41771, so each group gets its own network namespace and Wine server."""
    ps = []
    for name in LINKED:
        prefix = '%s/linked-%s' % (tmp, name); subprocess.run(['cp', '-a', os.environ['HOME'] + '/.wine', prefix], check=True)
        ps.append((name, prefix, subprocess.Popen(['unshare', '-n', sys.executable, os.path.abspath(__file__), name], env=dict(os.environ, WINEPREFIX=prefix), stdout=subprocess.PIPE, text=True)))
    for name, prefix, p in ps:
        text = p.communicate()[0]; print(text, end='', flush=True); shutil.rmtree(prefix, ignore_errors=True)
        failed.extend(re.findall('^FAIL (.*)', text, re.M) or ([name + ' stopped early'] if p.returncode else []))
def loopback(): # a new namespace starts with it down
    fcntl.ioctl(socket.socket(socket.AF_INET, socket.SOCK_DGRAM), 0x8914, struct.pack('16sH14x', b'lo', 0x49))

OPEN = 'F10' # opens the co-op menu
def lobby(new=()): # new: mod 2.0, and the characters are picked by clicking
    """Two games on two virtual screens, played with a mouse and keyboard only. No ini settings beyond the test flags."""
    A, B = (':73', ':74') if new else (':71', ':72')
    screens = [subprocess.Popen(['Xvfb', d, '-screen', '0', '1400x800x24'], stderr=subprocess.DEVNULL) for d in (A, B)]
    def x(d, *a): subprocess.run(['xdotool', *map(str, a)], env={'DISPLAY': d, 'PATH': os.environ['PATH']}, check=True, stdout=subprocess.DEVNULL)
    def click(d, px, py): x(d, 'mousemove', px, py); time.sleep(.2); x(d, 'click', 1); time.sleep(.3)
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
        h, j = (Game(('picker-' if new else 'lobby-') + n, 'Menus=1', '--seconds', 85 if new else 52, '--window', 720, '--seed', s, '--walk', 0, '--menus', 0, '--tips', 1, *new, display=d) for n, d, s in (('host', A, 0), ('join', B, 2)))
        time.sleep(6)
        for d in (A, B): x(d, 'mousemove', 60, 650, 'click', 1) # the virtual desktop does not focus a new window by itself
        check(until(h, 'BAR shown') and until(j, 'BAR shown') and 'LOBBY open' not in h.sofar() + j.sofar(), 'a hint names the key once the game has focus, and the lobby stays closed'); shot(A, 'hint')
        for d in (A, B): x(d, 'key', OPEN)
        check(until(h, 'LOBBY open', 5) and until(j, 'LOBBY open', 5) and until(h, 'BAR hidden', 5), OPEN + ' opens the lobby and the hint goes'); time.sleep(.5); shot(A, 'lobby-start')
        click(B, 200, 187); time.sleep(.3); shot(B, 'lobby-no-invite'); x(B, 'key', 'Escape')
        check('Joining' not in open(j.dir + '/LucisTogether.log').read(), 'join without an invite is refused')
        click(A, 200, 250); x(A, 'type', 'Nyx'); click(B, 200, 250); x(B, 'type', 'Crowe'); time.sleep(.3)
        x(A, 'key', 'Return'); x(A, 'key', 'Up', 'Up', 'Up'); x(A, 'key', 'Return')                  # from the name to Host, with keys only
        check(until(h, 'INVITE LTX-', 5), 'arrow keys and Enter start a session'); code = re.findall('INVITE (LTX-\\S+)', h.sofar())[-1]
        x(A, 'key', 'Return'); time.sleep(.3); shot(A, 'lobby-hosting') # Copy invite has the focus
        click(B, 200, 218); x(B, 'type', 'Join me: ' + code + ' bye'); time.sleep(.3); click(B, 200, 187)
        check(until(j, 'PLAYING 1' if new else 'SWITCHED'), 'an invite with other words around it joins as Gladio'); time.sleep(6); shot(A, 'lobby-linked')
        if new: # Prompto is the fourth plate here and player 2 in the game
            click(A, 1138, 540); check(until(h, 'PLAYING 2', 15), 'picker: host clicks Prompto and becomes him'); time.sleep(2.5); shot(A, 'swapped')
            click(A, 740, 540); time.sleep(1); check(h.sofar().count('PLAYING') == 1, "picker: the friend's character cannot be taken")
            shot(B, 'joiner'); click(B, 541, 540); check(until(j, 'PLAYING 0', 15), 'picker: joiner takes Noctis once he is free'); time.sleep(3); shot(B, 'joiner-swapped')
            x(B, 'key', OPEN); x(A, 'key', OPEN); time.sleep(1)                # a guest's F9 asks the host
            x(B, 'key', 'F9'); check(until(h, 'ENEMY created') and until(j, 'ENEMY created'), "F9 on the guest's side starts the fight in both games")
            time.sleep(1.5); shot(A, 'panel-fight')
            check(until(h, 'ENEMY killed', 30) and until(j, 'ENEMY killed', 5), 'the shared enemy falls in both games')
            h.done(); j.done(); a, b = (tuple(int(v) for v in g.rows[-1][10:12]) for g in (h, j))
            check(a == (2, 0) and b == (0, 2) and not h.end['violations'] and not j.end['violations'], 'picker: both games agree on who plays whom: %s %s' % (a, b))
            spots = [re.search(r'ENEMY created (\S+ \S+ \S+),', g.text) for g in (h, j)]
            dealt = [int(m[1]) if (m := re.search(r'FIGHT created=1 killed=1 .*local=(\d+)', g.text)) else -1 for g in (h, j)]
            check(spots[0] and spots[1] and spots[0][1] == spots[1][1], 'the enemy stands at the same place in both games')
            foes = [[[float(v) for v in l.split()[1:]] for l in g.text.splitlines() if l.startswith('FOE ')] for g in (h, j)]; pairs = []
            for r in foes[0]:
                q = min(foes[1], key=lambda x: abs(x[0] - r[0]))
                if abs(q[0] - r[0]) < 80 and r[0] - foes[0][0][0] > 2500: pairs.append((math.hypot(r[1] - q[1], r[2] - q[2]), r[3] == q[3]))
            gap = sorted(p[0] for p in pairs); near, most, same = gap[len(gap) // 2], gap[-1], sum(p[1] for p in pairs) / len(pairs)
            check(len(pairs) > 40 and near < 1.2 and most < 4 and same > .75, 'both copies of the enemy stay together: %.2f units apart in the middle, %.2f at most, same target %d%% of the time' % (near, most, same * 100))
            check(min(dealt) > 200 and max(dealt) < 800 and 1000 <= sum(dealt) < 1100, 'both players shared the damage: %d and %d of 1000' % tuple(dealt))
            return
        x(B, 'key', OPEN); time.sleep(.6); shot(B, 'panel-linked'); x(B, 'key', OPEN); time.sleep(.6)
        check(j.sofar().count('LOBBY open') == 2, OPEN + ' opens and closes the lobby')
        click(A, 200, 218); time.sleep(.5); shot(A, 'lobby-leave'); check('Disconnected' not in open(h.dir + '/LucisTogether.log').read(), 'leaving asks for a second press')
        click(A, 550, 402); time.sleep(1.5); shot(A, 'lobby-disconnected'); shot(B, 'panel-lost')
        saved = open(h.dir + '/LucisTogether.ini', 'rb').read(); check(b'Name=Nyx' in saved.replace(b'\0', b''), 'name is remembered')
        h.done(); j.done(); lh, lj = h.log, j.log
        check('Disconnected' in lh and 'Movement' not in lh and h.end['commands'] > 20 and j.end['commands'] > 20 and 'Peer live' in lj, 'linked through the lobby, then disconnected cleanly')
        check('Friend left' in lj and 'Peer quiet' not in lj and 'Status: 18' in lj, 'the joiner reads that the friend left, not that contact was lost')
        check(code not in lh + lj and code.split('-')[2] not in lh + lj, 'invite never logged')
        check(not h.end['violations'] and not j.end['violations'], 'lobby games: no write outside the inbox and the session flag')
        flags = [re.findall(r'COOP%d (\d)' % i, g.text) for g in (h, j) for i in (0, 1)]
        check(flags[:2] == [['1', '0']] * 2 and flags[2:] == [['1']] * 2, "menus keep the game running while the session is open: %s" % flags)
        for g, who in (h, 'host'), (j, 'guest'):
            stops = [(a, n) for a, n in re.findall(r"(TIP|DIALOG) open[^\n]*\n(?:(?!WORLD|TIP|DIALOG)[^\n]*\n)*WORLD stops\n((?:(?!TIP|DIALOG)[^\n]*\n)*)", g.text)]
            ran = {k: sum(a == k and 'WORLD runs' in n for a, n in stops) for k in ('TIP', 'DIALOG')}
            check(ran['TIP'] >= 2 and ran['DIALOG'] >= 2 and len(stops) > sum(ran.values()) and ran['TIP'] == g.log.count('Tip: the game') and ran['DIALOG'] == g.log.count('Dialog: ') and 'Tip: closed after 1.5 s' in g.log, "tips and dialogs: %s's game runs on behind them, only in the session: %s of %d" % (who, ran, len(stops)))
            check(set(re.findall(r'TIPS (.*)', g.text)) == {'count=0 wanted=0'}, "tips and dialogs: %s's game never stays paused" % who)
    finally:
        for s in screens: s.terminate()
        for d in (A[1:], B[1:]): shutil.rmtree(tmp + '/wine' + d, ignore_errors=True)

def story():
    """The joiner plays from a copy of the host's save, in a folder of its own. Two screens, two user folders, a stand-in Steam and Flagrum."""
    A, B, C, D = ':76', ':77', ':78', ':79'; ID = '76561197960265729'; screens = [subprocess.Popen(['Xvfb', d, '-screen', '0', '1400x800x24'], stderr=subprocess.DEVNULL) for d in (A, B)]
    def x(d, *a): subprocess.run(['xdotool', *map(str, a)], env={'DISPLAY': d, 'PATH': os.environ['PATH']}, check=True, stdout=subprocess.DEVNULL)
    def click(d, px, py): x(d, 'mousemove', px, py); time.sleep(.2); x(d, 'click', 1); time.sleep(.3)
    def shot(d, name): subprocess.run(['import', '-display', d, '-window', 'root', os.path.join(out, name + '.png')], check=False)
    def read(path): return open(path, errors='replace').read() if os.path.exists(path) else ''
    def until(path, text, limit=25):
        end = time.time() + limit
        while time.time() < end:
            if text in read(path): return True
            time.sleep(.2)
        return False
    def tree(top): return {os.path.relpath(os.path.join(d, f), top): (open(os.path.join(d, f), 'rb').read(), os.stat(os.path.join(d, f)).st_mtime_ns) for d, _, fs in os.walk(top) for f in fs}
    def player(name, display, saves, args, steam=None, cloud=False, mode='lobby', again='', busy=False): # steam: what Steam Cloud keeps on this PC
        base = os.path.join(tmp, 'story-' + name); home = base + '/home'; g = base + '/game'; os.makedirs(g + '/flagrum/runtimes/native')
        gp = home + '/Documents/My Games/FINAL FANTASY XV/Steam/%s/savestorage/gameplay' % ID
        for i, (data, age) in enumerate(saves):
            os.makedirs(gp + '/slot%d' % i); p = gp + '/slot%d/gameplay0.save' % i; open(p, 'wb').write(data); os.utime(p, (time.time() - age,) * 2)
        open(gp + '/../KeyConfig.ini', 'w').write(name); open(gp + '/universal_data.save', 'w').write(name + ' universal'); rp = home + '/Steam/userdata/1/637650/remote/gameplay/slot2'; os.makedirs(rp)
        if steam: open(rp + '/gameplay0.save', 'wb').write(steam[0]); os.utime(rp + '/gameplay0.save', (time.time() - steam[1],) * 2)
        for f in ('ffxv_s.exe', 'dinput8.dll', 'steam_api64.dll'): shutil.copy(os.path.join(out, f), g)
        shutil.copy(out + '/Flagrum.exe', g + '/flagrum'); shutil.copy(out + '/steam_api64.dll', g + '/flagrum/Drautos.dll')
        open(g + '/LucisTogether.ini', 'w').write('[LucisTogether]\nCheckGame=0\nSecondCopy=1\nName=%s\nMode=%s\n' % (name.capitalize(), mode))
        win = lambda p: 'Z:' + p.replace('/', '\\'); e = dict(env, DISPLAY=A if display in (C, D) else display, WINEPREFIX=tmp + '/wine' + display[1:], LT_TEST_GAME=win(g), LT_TEST_ARGS=(again or '--title 9 --window 720') + ' --story 1 --autosave 1 --seconds 45 --walk 0 --mod2 1 --features 18943 --at-x 21830 --at-z 13550')
        if cloud: e['LT_TEST_CLOUD'] = '1'
        e['LT_TEST_OWN'] = win(rp + '/gameplay0.save')
        if busy: e['LT_TEST_BUSY'] = win(gp + '/slot0/gameplay0.save')
        subprocess.run(['wine', 'reg', 'add', 'HKCU\\Software\\Valve\\Steam', '/v', 'SteamPath', '/d', win(home + '/Steam').replace('\\', '/'), '/f'], env=e, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        subprocess.Popen(['wine', 'cmd', '/c', 'set USERPROFILE=%s&& ffxv_s.exe --story 1 --walk 0 --mod2 1 --features 18943 %s > out.txt' % (win(home), args)], cwd=g, env=e, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        return base, home, g
    rng = random.Random(3); theirs = b'HOSTNEW ' + rng.randbytes(3000001); mine = b'MYOWN ' + rng.randbytes(50000)
    try:
        for d in (A[1:], B[1:], C[1:], D[1:]): subprocess.run(['cp', '-a', os.environ['HOME'] + '/.wine', tmp + '/wine' + d], check=True)
        time.sleep(1); screens += [subprocess.Popen(['openbox', '--sm-disable'], env=dict(env, DISPLAY=d), stderr=subprocess.DEVNULL) for d in (A, B)]
        h, hh, hg = player('nyx', A, [(b'HOSTOLD ' + rng.randbytes(90000), 9000), (b'HOSTOLD2' + rng.randbytes(90000), 700)], '--window 720 --seconds 95 --at-x 21830 --at-z 13550', (theirs, 600))
        j, jh, jg = player('crowe', B, [(mine, 500), (b'MYSECOND' + rng.randbytes(40000), 5)], '--window 720 --title 100 --seconds 5', (b'MYCLOUD ' + rng.randbytes(20000), 400))
        s, sh, sg = player('solo', C, [(mine, 500)], '--title 60 --seconds 3', mode='story\nTry=2', again='--title 3 --autosave 0', steam=(b'MYCLOUD ' + rng.randbytes(20000), 900)); u, uh, ug = player('busy', D, [(mine, 500)], '--title 60 --seconds 3', mode='story', again='--title 3 --autosave 0', busy=True); alone, unheld = tree(sh), tree(uh) # one PC, with the player's own save
        before, hosts = tree(jh), tree(hh); time.sleep(6)
        for d in (A, B): x(d, 'mousemove', 60, 650, 'click', 1)
        time.sleep(1)
        x(A, 'key', OPEN); x(B, 'key', OPEN)
        check(until(hg + '/out.txt', 'LOBBY open') and until(jg + '/out.txt', 'LOBBY open'), 'story: both menus open')
        check('SLOT0 MYOWN' in read(jg + '/out.txt'), 'story: an ordinary start opens the player\'s own saves')
        click(A, 200, 156); check(until(hg + '/out.txt', 'INVITE LTX-', 8), 'story: hosting'); code = re.findall('INVITE (LTX-\\S+)', read(hg + '/out.txt'))[-1]
        x(A, 'key', OPEN); click(B, 200, 218); x(B, 'type', code); time.sleep(.3); click(B, 200, 187)
        check(until(jg + '/LucisTogether.log', 'STORY: asked the host', 15), 'story: joining at the main menu asks for the story'); time.sleep(1.5); shot(A, 'story-asked-in-play')
        check(tree(jh) == before and not os.path.exists(jh + '/LucisTogether'), 'story: nothing is written before the host agrees')
        x(A, 'key', OPEN); time.sleep(1); shot(A, 'story-host-asked'); shot(B, 'story-joiner-asking'); click(A, 550, 402)
        check(until(hg + '/LucisTogether.log', 'STORY: sending a copy of the newest save, 3000009 bytes', 5), 'story: the host sends the newest save'); time.sleep(9); shot(B, 'story-ready')
        check(not os.path.exists(jh + '/LucisTogether'), 'story: nothing is written before the joiner agrees'); click(B, 550, 402)
        check(until(jg + '/out2.txt', 'SLOT2 HOSTNEW', 15), "story: FFXV closes by itself and opens again with the host's save in the slot it came from"); again = read(jg + '/out2.txt')
        check('MYOWN' not in again and 'SLOT1 AUTOSAVE' in again, 'story: the player\'s own saves cannot be seen from there')
        check(until(jg + '/LucisTogether.log', 'STORY: playing from the co-op folder') and until(jg + '/LucisTogether.log', 'Live script found', 30), 'story: joins the same session again by itself'); shot(B, 'story-playing'); time.sleep(8)
        check('Peer live' in read(jg + '/LucisTogether.log') and 'CHANGED' not in read(jg + '/LucisTogether.log') and 'content of all 5 own files' in read(jg + '/LucisTogether.log') and 'Saves that differ: 0. Others, which FFXV may write as it closes: 0' in read(jg + '/LucisTogether.log') and 'CLOSED normally' in read(jg + '/out.txt'), 'story: linked, and the own files have their old content'); check('OWN FILE safe' in again, 'story: no program can write, delete or rename an own file, not even Steam\'s copy')
        coop = tree(jh + '/LucisTogether'); after = {k: v for k, v in tree(jh).items() if not k.startswith('LucisTogether/')}; pre = 'Documents/My Games/FINAL FANTASY XV/Steam/%s/savestorage/' % ID
        check(after == before and tree(hh) == hosts, 'story: no file of either player changed, not even its time')
        check(coop[pre + 'gameplay/slot2/gameplay0.save'][0] == theirs and not pre + 'gameplay/slot0/gameplay0.save' in coop and coop[pre + 'gameplay/universal_data.save'][0] == b'crowe universal' and coop[pre + 'KeyConfig.ini'][0] == b'crowe' and not any(k.endswith('.part') for k in coop), "story: the copy is exact, and the player's own keys are kept")
        backup = {k.split('savestorage/')[1]: v[0] for k, v in coop.items() if k.startswith('your-saves-') and '/savestorage/' in k}; check(backup == {k[len(pre):]: v[0] for k, v in before.items() if k.startswith(pre)} and any('/steam-cloud/gameplay/slot2/' in k and v[0][:7] == b'MYCLOUD' for k, v in coop.items()), 'story: the own saves were backed up first')
        logs = read(jg + '/LucisTogether.log') + read(jg + '/LucisTogether-previous.log') + read(hg + '/LucisTogether.log'); check(code not in logs and code.split('-')[2] not in logs and ID not in logs, 'story: no invite and no Steam number in the logs')
        check(until(sg + '/LucisTogether.log', 'STORY DONE: PASS', 60) and 'saved by the mod' in read(sg + '/LucisTogether.log') and shutil.copy(sg + '/LucisTogether-previous.log', sg + '/log1.txt') and 'SLOT0 MYOWN' in read(sg + '/out2.txt') and 'a copy of all own files' in read(sg + '/log1.txt') and {k: v for k, v in tree(sh).items() if not k.startswith('LucisTogether/')} == alone, 'story: one PC: ' + (re.findall('STORY DONE.*', read(sg + '/LucisTogether.log')) or ['nothing'])[0])
        check('could not be protected' in read(ug + '/LucisTogether.log') and 'SLOT0 MYOWN' in read(ug + '/out2.txt') and {k: v for k, v in tree(uh).items() if not k.startswith('LucisTogether/')} == unheld, 'story: when a save cannot be locked, FFXV starts as usual')
        check(not os.path.exists(jh + '/LucisTogether/next-start') and not os.path.exists(uh + '/LucisTogether/next-start'), 'story: the co-op folder is for one start only')
        subprocess.run(['wineserver', '-k'], env=dict(env, WINEPREFIX=tmp + '/wine' + B[1:])); time.sleep(.5); open(jh + '/LucisTogether/next-start', 'w').write('76561197960265729\n\n\n'); os.utime(jh + '/LucisTogether/next-start', (time.time() - 400,) * 2)
        subprocess.run(['wine', 'cmd', '/c', 'set USERPROFILE=Z:%s&& ffxv_s.exe --story 1 --seconds 1 > out3.txt' % jh.replace('/', '\\')], cwd=jg, env=dict(env, DISPLAY=B, WINEPREFIX=tmp + '/wine' + B[1:]), stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=30)
        check('SLOT0 MYOWN' in read(jg + '/out3.txt') and not os.path.exists(jh + '/LucisTogether/next-start'), 'story: the next start opens the own saves, in spite of an old request')
        subprocess.run(['wine', 'cmd', '/c', 'set USERPROFILE=Z:%s&& ffxv_s.exe --story 1 --seconds 4 > out3.txt' % sh.replace('/', '\\')], cwd=sg, env=dict(env, DISPLAY=A, WINEPREFIX=tmp + '/wine' + C[1:]), stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=30)
        check('STOP: FFXV was restarted once already' in read(sg + '/LucisTogether.log') and 'did not close by itself' in read(sg + '/LucisTogether-previous.log') + read(sg + '/log1.txt'), 'story: the one-PC check restarts once only, by force where FFXV does not close')
        # Steam Cloud on: refused before anything is asked or written.
        subprocess.run(['wineserver', '-k'], env=dict(env, WINEPREFIX=tmp + '/wine' + B[1:])); time.sleep(1)
        c, ch, cg = player('libertus', B, [(mine, 500)], '--window 720 --title 60 --seconds 3', (mine, 90), cloud=True); before = tree(ch); time.sleep(5); x(B, 'mousemove', 60, 650, 'click', 1); time.sleep(1); x(B, 'key', OPEN); until(cg + '/out.txt', 'LOBBY open')
        click(B, 200, 218); x(B, 'type', code); time.sleep(.3); click(B, 200, 187)
        check(until(cg + '/LucisTogether.log', 'Turn off Steam Cloud', 15), 'story: refused while Steam Cloud is on'); time.sleep(.6); shot(B, 'story-cloud'); check('asked the host' not in read(cg + '/LucisTogether.log') and tree(ch) == before, 'story: and nothing was asked or written')
    finally:
        for d in (A[1:], B[1:], C[1:], D[1:]): subprocess.run(['wineserver', '-k'], env=dict(env, WINEPREFIX=tmp + '/wine' + d), check=False)
        for s in screens: s.terminate()
        for d in (A[1:], B[1:], C[1:], D[1:]): shutil.rmtree(tmp + '/wine' + d, ignore_errors=True)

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
        g = Game('menus', 'Menus=1', '--seconds', 40, '--window', 720, '--walk', 0, '--menus', 18, '--tips', 1, '--steal', 31, display=d)
        time.sleep(6); x('mousemove', 60, 650, 'click', 1); check(until('BAR shown'), 'menus: the hint shows'); x('key', '--delay', 150, OPEN, 'Down'); check(until('LOBBY open', 1, 5) and 'GAMEKEY 40' not in g.sofar(), 'menus: a key right after ' + OPEN + ' goes to the lobby'); time.sleep(.5); x('key', OPEN); check(until('LOBBY closed'), 'menus: lobby closed')
        check(until('ENTRY shown'), 'menus: entry shows in the main menu'); shown = g.sofar(); check(shown.index('MENU open 1') < shown.index('ENTRY shown'), 'menus: not before the menu opens')
        subprocess.run(['import', '-display', d, '-window', 'root', out + '/entry-main.png'], check=False)
        check(until('ENTRY hidden', 1, 6) and until('ENTRY shown', 2, 6), 'menus: hidden on a sub page, back on the first page'); check(until('ENTRY hidden', 2, 6), 'menus: hidden when the menu closes')
        check(until('ENTRY shown', 3, 12) and 'MENU open 2' in g.sofar(), 'menus: entry shows in the Esc menu'); x('mousemove', 200, 346); time.sleep(.4)
        subprocess.run(['import', '-display', d, '-window', 'root', out + '/entry-esc.png'], check=False); x('click', 1)
        check(until('LOBBY open', 2, 5), 'menus: a click on the entry opens the lobby')
        check(until('STOLE', 1, 12), 'menus: the game takes the keyboard'); time.sleep(.6); x('key', 'Down'); time.sleep(.3); x('key', OPEN)
        check(until('LOBBY closed', 2, 4) and 'GAMEKEY 40' not in g.sofar(), 'menus: the lobby takes it back, so no key reaches the game'); g.done()
        check('Game menu: main, game paused' in g.log and 'Game menu: main, game running' in g.log and 'Game menu: Esc, game running' in g.log, 'menus: the log tells whether the game runs behind each menu')
        check(not g.end['violations'] and 'COOP' not in g.text and 'TIP open' in g.text and 'the game runs on' not in g.log, 'menus: nothing written without a session')
    finally:
        for s in screens: s.terminate()
        shutil.rmtree(tmp + '/wine75', ignore_errors=True)

def debug():
    """The co-op menu's debug page: alone first, then as the host of a session, on two screens."""
    A, B = ':76', ':77'; screens = [subprocess.Popen(['Xvfb', d, '-screen', '0', '1400x800x24'], stderr=subprocess.DEVNULL) for d in (A, B)]
    def x(d, *a): subprocess.run(['xdotool', *map(str, a)], env={'DISPLAY': d, 'PATH': os.environ['PATH']}, check=True, stdout=subprocess.DEVNULL)
    def keys(d, *k): x(d, 'key', '--delay', 120, *k); time.sleep(.3)
    def shot(d, name): subprocess.run(['import', '-display', d, '-window', 'root', os.path.join(out, name + '.png')], check=False)
    def log(g): return open(g.dir + '/LucisTogether.log').read()
    def until(read, text, count=1, limit=20):
        end = time.time() + limit
        while time.time() < end:
            if read().count(text) >= count: return True
            time.sleep(.1)
        return False
    try:
        for d in (A, B): subprocess.run(['cp', '-a', os.environ['HOME'] + '/.wine', tmp + '/wine' + d[1:]], check=True)
        time.sleep(1); screens += [subprocess.Popen(['openbox', '--sm-disable'], env=dict(env, DISPLAY=d), stderr=subprocess.DEVNULL) for d in (A, B)]
        h, j = (Game('debug-' + n, '', '--seconds', t + 50, '--window', 720, '--seed', s, '--walk', 0, '--hits', 2, '--features', 4287, '--world', 1, '--wild', 0, *new, display=d) for n, d, s, t in (('host', A, 0, 88), ('join', B, 2, 84)))
        time.sleep(6)
        for d in (A, B): x(d, 'mousemove', 60, 650, 'click', 1)
        hl, jl = (lambda: log(h)), (lambda: log(j)); until(h.sofar, 'BAR shown'); until(j.sofar, 'BAR shown')
        keys(A, OPEN); until(h.sofar, 'LOBBY open'); time.sleep(.5); x(A, 'mousemove', 200, 344, 'click', 1); check(until(hl, 'Places for 8', 1, 15), 'debug: the page finds the game without a session'); time.sleep(.6); shot(A, 'debug-page')
        keys(A, 'Right', 'Down', 'Return', 'Return'); check(until(hl, 'Debug: Made: Small Garula', 2), 'debug: two chosen enemies are made'); check(until(hl, 'Fight order 9', 1, 10), 'debug: a battle starts around them'); time.sleep(1); shot(A, 'debug-spawned')
        keys(A, 'Down', 'Return'); check(until(hl, 'Debug: Beating', 1, 3), 'debug: beat them'); time.sleep(3.5); keys(A, 'Up', 'Return'); check(until(hl, 'Made: Small Garula', 3), 'debug: places are free again after that')
        until(hl, 'Native battle started', 2, 6); keys(A, 'Down', 'Down', 'Return'); time.sleep(3.5); check(until(hl, 'Native battle ended', 2, 8), 'debug: remove them, and the battle ends'); alone = hl()
        keys(A, 'Escape', 'Down', 'Return'); check(until(h.sofar, 'INVITE LTX-', 1, 6), 'debug: hosting works afterwards'); code = re.findall('INVITE (LTX-\\S+)', h.sofar())[-1]
        keys(B, OPEN); until(j.sofar, 'LOBBY open'); time.sleep(.5); x(B, 'mousemove', 200, 218, 'click', 1); time.sleep(.3); x(B, 'type', code); time.sleep(.3); keys(B, 'Return'); check(until(jl, 'Peer live', 1, 25) and until(hl, 'Peer live', 1, 5), 'debug: a friend joins')
        until(hl, 'Places for 8', 2, 10); until(jl, 'Places for 8', 1, 10); keys(B, 'Up', 'Return'); time.sleep(.5); shot(B, 'debug-guest'); keys(B, 'Down', 'Return')
        keys(A, 'Up', 'Return'); time.sleep(.5); shot(A, 'debug-session'); keys(A, 'Down', 'Return'); check(until(hl, 'Debug: Made: Small Garula', 4), 'debug: the host makes one during a session')
        check(until(jl, 'made here so far: 1, refused: 0', 1, 15), "debug: the friend's game makes the same enemy"); keys(A, 'Down', 'Down', 'Return'); check(until(jl, 'taken away: 1', 1, 12), "debug: removed by the host, it goes in the friend's game too")
        keys(A, 'Up', 'Up', 'Return', 'Return'); check(until(jl, 'made here so far: 3, refused: 0', 1, 20) and until(jl, 'Native battle started', 2, 10), 'debug: two more, and a battle around them in the friend\'s game'); time.sleep(2)
        keys(B, 'Up'); shot(B, 'debug-leaving'); keys(B, 'Return'); time.sleep(.4); shot(B, 'debug-leave'); keys(B, 'Up', 'Return'); check(until(jl, "Copies of the host's enemies are gone", 1, 20) and jl().count('Native battle started') == jl().count('Native battle ended'), 'debug: the friend leaves in that battle. Its copies go, and the battle ends')
        told = lambda g: '\n       '.join(re.findall(r'.*(?:Native battle|Copies of|Left the|order \d+,|Debug: ).*', g)); print('     host alone\n      ', told(alone), '\n     guest\n      ', told(jl()))
        x(B, 'mousemove', 200, 344, 'click', 1); check(until(jl, 'Debug page opened without a session', 1, 5) and until(jl, 'Places for 8', 2, 10), 'debug: the page works after that')
        keys(B, 'Escape'); time.sleep(.3); x(B, 'mousemove', 200, 218, 'click', 1); time.sleep(.3); x(B, 'type', code); time.sleep(.3); keys(B, 'Return'); check(until(jl, 'Peer live', 2, 20) and until(jl, 'made here so far: 2, refused: 0', 2, 25), "debug: the friend joins again, and the same two are made again"); shot(B, 'debug-again')
        h.done(); j.done(); places = [re.search('PLACES.*', g.text)[0] for g in (h, j)]; print('    ', places)
        check('removed=2 created=6' in places[0] and 'removed=3 created=5' in places[1] and 'Debug: ' not in j.log and not h.end['violations'] and not j.end['violations'], 'debug: nothing else was made, and the guest cannot make any')
    finally:
        for s in screens: s.terminate()
        for d in (A, B): shutil.rmtree(tmp + '/wine' + d[1:], ignore_errors=True)

MOD2 = ('--mod2', 1, '--hits', 4, '--drift', 1)
parts = {'unit': unit, 'ground': ground, 'singles': singles, 'short': short, 'clock': clock, 'linked': linked, 'lobby': lobby, 'picker': lambda: lobby(MOD2), 'menus': menus, 'debug': debug, 'story': story, **LINKED}
if sys.argv[1:]: # only these parts
    if 'WINEPREFIX' in os.environ: loopback()
    for a in sys.argv[1:]: parts[a]()
    print('FAILED: ' + '; '.join(failed) if failed else 'PASSED: ' + ' '.join(sys.argv[1:])); sys.exit(bool(failed))
unit()
with ThreadPoolExecutor() as pool:
    for f in [pool.submit(singles), pool.submit(short), pool.submit(clock), pool.submit(ground), pool.submit(lambda: (linked(), lobby(), lobby(MOD2), menus(), debug(), story()))]: f.result()
print('\n%s (%s)' % ('FAILED: ' + '; '.join(failed) if failed else 'ALL PASSED', tmp)); sys.exit(bool(failed))

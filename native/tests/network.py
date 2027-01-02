#!/usr/bin/env python3
"""The DLL between two stand-in games over a bad network. Run build.sh first. Needs root, for network namespaces."""
import fcntl, heapq, math, os, random, re, shutil, socket, struct, subprocess, sys, tempfile, threading, time
here = os.path.dirname(os.path.abspath(__file__)); out = os.path.join(os.path.dirname(here), 'out')
tmp = tempfile.mkdtemp(prefix='lt-net-'); KEY = 'AAECAwQFBgcICQoLDA0ODw=='; SECONDS = 60
MOD = [] if os.environ.get('MOD') == '1.9.1' else ['--mod2', 1]
env = {'HOME': os.environ['HOME'], 'PATH': os.environ['PATH'], 'WINEDEBUG': '-all', 'WINEDLLOVERRIDES': 'dinput8=n,b'}
# One-way delay and jitter in ms, loss, chance that a loss starts a burst of 5, chance of a duplicate,
# (start, length) of an outage in seconds, second at which the joining side's port changes (a router forgetting it).
PROFILES = {
    'lan':              (1, 1, 0, 0, 0, None, None),
    'zerotier-direct':  (20, 8, .01, 0, .01, None, None),
    'zerotier-relayed': (90, 35, .02, .1, .01, None, None),
    'wifi':             (25, 60, .05, .2, .02, None, None),
    'far-and-lossy':    (160, 60, .10, .1, .02, None, None),
    'short-outage':     (20, 8, .01, 0, 0, (18, 1), None),
    'long-outage':      (20, 8, .01, 0, 0, (16, 8), None),
    'port-change':      (20, 8, .01, 0, 0, None, 20),
}
class Proxy(threading.Thread):
    def __init__(self, at, host, profile, seed):
        super().__init__(daemon=True); self.p = profile; self.rng = random.Random(seed); self.at = at
        self.front = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); self.front.bind((at, 41771)); self.front.setblocking(False)
        self.host = (host, 41771); self.back = self.fresh(); self.client = None; self.queue = []; self.n = 0; self.burst = [0, 0]; self.linked = None; self.stop = False; self.passed = [] # movement from the host: when due and when sent
    def fresh(self):
        s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s.bind((self.at, 0)); s.setblocking(False); return s
    def run(self):
        delay, jitter, loss, bursts, twice, outage, port = self.p; moved = False
        while not self.stop:
            now = time.time(); since = now - self.linked if self.linked else -1
            if port and since > port and not moved: self.back.close(); self.back = self.fresh(); moved = True
            for way, s in enumerate((self.front, self.back)):
                while True:
                    try: data, who = s.recvfrom(2048)
                    except OSError: break
                    if way == 0: self.client = who
                    elif not self.linked: self.linked = now
                    if self.burst[way]: self.burst[way] -= 1; continue
                    if self.rng.random() < loss: self.burst[way] = 5 if self.rng.random() < bursts else 0; continue
                    if outage and outage[0] < since < sum(outage): continue
                    for _ in range(2 if self.rng.random() < twice else 1):
                        self.n += 1; due = now + max(0, delay + self.rng.uniform(-jitter, jitter)) / 1000; heapq.heappush(self.queue, (due, self.n, way, data))
                        if way and len(data) == 114: self.passed.append((due, now))
            while self.queue and self.queue[0][0] <= time.time():
                _, _, way, data = heapq.heappop(self.queue)
                try:
                    if way == 0: self.back.sendto(data, self.host)
                    elif self.client: self.front.sendto(data, self.client)
                except OSError: pass
            time.sleep(.001)
def game(name, mode, address, *args):
    d = os.path.join(tmp, name); os.makedirs(d)
    for f in ('ffxv_s.exe', 'dinput8.dll'): shutil.copy(os.path.join(out, f), d)
    open(d + '/LucisTogether.ini', 'w').write('[LucisTogether]\nCheckGame=0\nSecondCopy=1\nMode=%s\nInvite=LTX-%s-%s\n' % (mode, address, KEY))
    p = subprocess.Popen(['wine', './ffxv_s.exe', '--seconds', str(SECONDS), '--ballast', '8', *map(str, args)], cwd=d, env=env, stdout=open(d + '/out.txt', 'w'), stderr=subprocess.DEVNULL)
    return p, d
def read(d):
    text = open(d + '/out.txt').read(); log = open(d + '/LucisTogether.log').read()
    end = {k: float(v) for k, v in (x.split('=') for x in re.search('END (.*)', text)[1].split())}
    return [[float(x) for x in l.split()[1:]] for l in text.splitlines() if l.startswith('T ')], end, log
def track(a, b):
    """a's companion against b's own character at the same wall-clock time, over the second half."""
    errors = []; from_ = a[-1][0] - 25000; j = 0
    for r in a:
        while j + 1 < len(b) and abs(b[j + 1][0] - r[0]) <= abs(b[j][0] - r[0]): j += 1
        if r[0] > from_ and abs(b[j][0] - r[0]) < 80: errors.append(math.hypot(r[6] - b[j][2], r[8] - b[j][4]))
    errors.sort(); return errors[len(errors) // 2], errors[int(len(errors) * .95)], math.hypot(a[-1][6] - b[-1][2], a[-1][8] - b[-1][4])
def jumps(a, b, proxy):
    """Host's jumps seen by the guest, and missed ones that the network does not explain. After 400 ms without news a
    jump looks like a slope, and it takes three updates to be sure again, so one that takes off there is left out on purpose."""
    ups = [q[0] - 11644473600000 for p, q in zip(a, a[1:]) if p[3] <= 73.05 < q[3]]; seen = odd = 0
    news = []                                                         # when the updates that got through in order were sent
    for due, sent in sorted(proxy.passed):
        if not news or sent > news[-1]: news.append(sent)
    gaps = [(p * 1000, q * 1000) for p, q in zip(news, news[1:]) if q - p > .38]
    for t in ups:
        if any(t - 100 < r[0] - 11644473600000 < t + 2000 and r[7] > 73.4 for r in b): seen += 1
        elif not any(p < t + 350 and sum(q <= n * 1000 < t - 50 for n in news) < 3 for p, q in gaps):
            odd += 1; print('     jump missed. Updates that got through, in ms from take-off: ' + ' '.join('%d' % (n * 1000 - t) for n in news if -900 < n * 1000 - t < 900))
    return len(ups), seen, odd
chosen = sys.argv[1:] or list(PROFILES)
if len(chosen) > 1: # each profile gets its own network namespace and Wine server, because Wine shares one port 41771
    ps = []
    for name in chosen:
        subprocess.run(['cp', '-a', os.environ['HOME'] + '/.wine', '%s/wine-%s' % (tmp, name)], check=True)
        ps.append(subprocess.Popen(['unshare', '-n', sys.executable, __file__, name], env=dict(os.environ, WINEPREFIX='%s/wine-%s' % (tmp, name))))
    bad = [n for n, p in zip(chosen, ps) if p.wait()]
    shutil.rmtree(tmp, ignore_errors=True); print('FAILED: ' + ', '.join(bad) if bad else 'ALL PASSED'); sys.exit(bool(bad))
if 'WINEPREFIX' in os.environ: env['WINEPREFIX'] = os.environ['WINEPREFIX']
lo = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
fcntl.ioctl(lo, 0x8914, struct.pack('16sH14x', b'lo', 0x49)) # up
try: fcntl.ioctl(lo, 0x8916, struct.pack('16sHH4s8x', b'lo:9', socket.AF_INET, 0, socket.inet_aton('10.9.9.2')))
except FileExistsError: pass
name = chosen[0]; proxy = Proxy('10.9.9.2', '127.0.0.1', PROFILES[name], 5); proxy.start()
runs = {name: (proxy, game(name + '-host', 'host', '127.0.0.1', '--jump', 20, '--again', 6, *MOD), game(name + '-join', 'join', '10.9.9.2', '--seed', 2, *MOD))}
failed = []
for name, (proxy, h, j) in runs.items():
    for p, _ in (h, j): p.wait(timeout=SECONDS * 3)
    proxy.stop = True; (a, ea, la), (b, eb, lb) = read(h[1]), read(j[1]); peak = max(r[7] for r in b) - 73
    x, y = track(a, b), track(b, a); quiet = [l.count('Peer quiet') for l in (la, lb)]; delay = PROFILES[name][0]; made, seen, odd = jumps(a, b, proxy)
    good = max(x[0], y[0]) < 1.2 + delay / 100 and max(x[2], y[2]) < .65 and made == 7 and seen and not odd and .6 < peak < 1.6 and abs(b[-1][7] - 73) < .1 and not ea['violations'] and not eb['violations']
    print('%s %-17s behind: median %.2f and %.2f, worst 5%% %.2f and %.2f, final %.2f and %.2f units; jumps %d of %d, +%.2f; 400 ms gaps %d and %d' %
          ('ok  ' if good else 'FAIL', name, x[0], y[0], x[1], y[1], x[2], y[2], seen, made, peak, *quiet), flush=True)
    if not good: failed.append(name)
print('    ', tmp) if failed else shutil.rmtree(tmp); sys.exit(bool(failed))

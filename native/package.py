#!/usr/bin/env python3
"""Packs the player ZIP: package.py <LucisTogether-2.0.fmod> <output.zip>. Run build.sh first."""
import hashlib, os, sys, zipfile
here = os.path.dirname(os.path.abspath(__file__))
MOD = 'd9a72adaff3deef847f9af135997315a95945905880330bc6dfcfa21ef728c2f'
mod = open(sys.argv[1], 'rb').read()
if hashlib.sha256(mod).hexdigest() != MOD: sys.exit('This is not the mod built for this version. If you rebuilt it from src/Graph.ps1, update MOD.')
text = open(os.path.join(here, 'PLAYER.txt'), encoding='ascii').read().replace('\n', '\r\n').encode()
files = {'READ ME FIRST.txt': text, 'dinput8.dll': open(os.path.join(here, 'out/dinput8.dll'), 'rb').read(), 'LucisTogether-2.0-experimental1.fmod': mod,
         'Font licence.txt': open(os.path.join(here, 'assets/Outfit-OFL.txt'), 'rb').read()}
with zipfile.ZipFile(sys.argv[2], 'w', zipfile.ZIP_DEFLATED) as z:
    for name, data in files.items(): z.writestr(zipfile.ZipInfo(name, (2026, 12, 31, 0, 0, 0)), data, zipfile.ZIP_DEFLATED)
with zipfile.ZipFile(sys.argv[2]) as z:
    for name, data in files.items():
        assert z.read(name) == data
        print(hashlib.sha256(data).hexdigest(), name)
print(hashlib.sha256(open(sys.argv[2], 'rb').read()).hexdigest(), os.path.basename(sys.argv[2]))

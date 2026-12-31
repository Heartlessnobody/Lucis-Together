# Lucis Together in-game DLL (2.0 alpha)

`dinput8.dll` replaces the separate `LucisTogether.exe`. FFXV loads it from the game folder, and it talks to the **unchanged 1.9.1 Flagrum mod** from inside the game process.

Tested in the real game (Steam build 6575095) with a scripted second player on the same PC: hosting, joining, the lobby, walking, turning and jumping. Still open: two real PCs, and a clear look at turns on the joining side.

## Install and remove

1. Close FFXV. Keep the 1.9.1 mod enabled in Flagrum. Do not run `LucisTogether.exe`.
2. Copy `dinput8.dll` into the folder that holds `ffxv_s.exe`. If another `dinput8.dll` is already there, stop: it belongs to a different mod.
3. Launch the game as usual, in windowed or borderless mode, and load a spare save with Noctis and Gladio. The lobby opens over the game. **F8** or the tray icon opens it again.
4. One player clicks **Host / Noctis** and sends the invite privately. The other pastes it and clicks **Join / Gladio**. If Windows Firewall asks about FFXV on the host, allow it on private networks only.

To remove it, close the game and delete `dinput8.dll` and the `LucisTogether*` files beside it. The file has that name because Windows looks in the game folder first when FFXV asks for DirectInput. The DLL passes the game's request on to Windows' own copy.

Disconnect ends the session. Gladio stays controlled until the game restarts, so that player can only rejoin, not host.

## How it reaches the script

The desktop overlay already proved, in game, that the 1.9.1 graph's tagged vectors can be found in memory, read, and answered through the one-shot inbox. The DLL does the same from inside, so no named-variable (`LabeledVariableManager`) binding, engine hook or Drautos change is needed.

- It looks only in private read/write memory, skips thread stacks, and ignores compiled templates because their phase never changes.
- The only thing it writes is the inbox vector, with a 16-byte compare-and-swap that fails if the game touched the slot first. An unaligned slot falls back to check-then-write.
- Memory the game frees mid-read is reported as a miss instead of crashing.
- It opens no process handles, hooks no functions and patches no code.
- F8 is a normal Windows hotkey, registered only while the game is in front. The DLL does not read other keys.
- It speaks LT19, so a DLL player and an overlay player can link. Movement and connection rules match `src/PartyLink.cs`, including the fixes from pull request 1.

## Shared fight

This needs the 2.0 mod on both PCs. **F9**, on either side, puts the same enemy in both games. F9 again calls it off. Both players must be linked, outside battle and within 40 units of each other.

Each game runs its own copy of the enemy, so attacks, animations and hits stay local. Only health is shared: each side sends the running total of damage dealt in its own game, and the enemy's health is its maximum minus both totals. A lost, repeated or late packet does no harm. The game's own AI fights for the friend's character, which is brought back when it strays more than 6 units from where the friend stands. The guest's enemy follows the host's when they drift more than 5 units apart.

The state travels in a second signed message (`LTC1`, 112 bytes, 10 per second) on the same socket and key. Players without it reject and ignore it. The script half is `src/Combat.ps1`. The rules are in `src/fight.h`.

None of this has run in FFXV yet. Creating the enemy, its health changes and moving a companion in battle need `Mode=fight` in the real game first.

## Routes compared

| Route | Evidence | Verdict |
| --- | --- | --- |
| Tagged vectors, in process | 1.9.1 uses the same vectors live from outside | Built here |
| Named values via `LabeledVariableManager` | LT24 shows scripts share them; no address or layout known for the retail exe | Needs reverse engineering, gains nothing yet |
| Extending Drautos | GPLv3; fixed hooks, no per-mod callback | Not needed. It and this DLL load independently |
| Finding actors directly | FFXV Native Environment Editor finds a player position by code signature; FFXVLocalCoop has actor offsets for the debug exe only | Useful later for attacks and enemies |

Loading as `dinput8.dll` follows FFXV Native Environment Editor, which documents that name for the retail game. No code from it, FFXVLocalCoop or Drautos is used.

## Settings

Normal play needs no settings. For tests, put `LucisTogether.ini` beside the DLL:

```ini
[LucisTogether]
Mode=lobby            ; lobby (default), probe, demo, moves, fight, host, join or off
Address=192.168.1.20  ; host mode only: this PC's private address
Invite=               ; join mode: the host's LT9 code
SecondCopy=0          ; 1 allows two games on one PC and offers 127.0.0.1
Jumps=1               ; 0 stops the companion from copying jumps
Turns=1               ; 0 stops the companion from copying turns on the spot
Trace=0               ; 1 logs every update and tries to read which way the companion faces
```

- `probe` makes 100 round trips with no movement and no network.
- `demo` walks Gladio around a small circle for a minute, with no network.
- `moves` makes Gladio turn, walk and jump, then logs the result of each step. It needs no network and no second player.
- `fight` creates one enemy, acts as a second player who hits it, and logs a PASS or FAIL for each step. Fight normally when the log asks. It needs the 2.0 mod, but no second player.
- `host` writes its code to `LucisTogether-invite.txt`. Keep that file private.
- Results go to `LucisTogether.log`. The log never holds the invite. The desktop overlay and the DLL refuse to run together unless `SecondCopy=1`.

## Player package

`python3 package.py <1.9.1 .fmod> <output .zip>` packs the built DLL, the mod and [PLAYER.txt](PLAYER.txt). It checks that the mod is the released 1.9.1 file.

## Build and test

`./build.sh` needs mingw-w64. `python3 tests/run.py` (add `rules`, `singles`, `linked` or `lobby` to run only those) needs wine, mono, mcs, Xvfb, openbox, xdotool and ImageMagick. The tests run the DLL in a stand-in `ffxv_s.exe` that follows the graph's data protocol. It has no AI, collision, animation or engine timing.

The lobby test uses a real mouse and keyboard path on two virtual screens. GitHub builds the DLL on every push, scans it with Defender and runs the probe on Windows.

`LiveTest.ps1` installs, reads and removes the DLL for a real check.

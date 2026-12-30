# Native bridge (2.0 alpha)

`dinput8.dll` replaces the separate `LucisTogether.exe`. FFXV loads it from the game folder, and it talks to the **unchanged 1.9.1 Flagrum mod** from inside the game process. Not yet run in FFXV.

## How it reaches the script

The desktop overlay already proved, in game, that the 1.9.1 graph's tagged vectors can be found in memory, read, and answered through the one-shot inbox. The DLL does the same from inside, so no named-variable (`LabeledVariableManager`) binding, engine hook or Drautos change is needed.

- It looks only in private read/write memory, skips thread stacks, and ignores compiled templates because their phase never changes.
- The only thing it writes is the inbox vector, with a 16-byte compare-and-swap that fails if the game touched the slot first. An unaligned slot falls back to check-then-write.
- Memory the game frees mid-read is reported as a miss instead of crashing.
- It opens no process handles, hooks no functions and patches no code.
- It speaks LT19, so a DLL player and a 1.9.1 overlay player can link.

## Routes compared

| Route | Evidence | Verdict |
| --- | --- | --- |
| Tagged vectors, in process | 1.9.1 uses the same vectors live from outside | Built here |
| Named values via `LabeledVariableManager` | LT24 shows scripts share them; no address or layout known for the retail exe | Needs reverse engineering, gains nothing yet |
| Extending Drautos | GPLv3; fixed hooks, no per-mod callback | Not needed. It and this DLL load independently |
| Finding actors directly | FFXV Native Environment Editor finds a player position by code signature; FFXVLocalCoop has actor offsets for the debug exe only | Useful later for attacks and enemies |

Loading as `dinput8.dll` follows FFXV Native Environment Editor, which documents that name for the retail game. No code from it, FFXVLocalCoop or Drautos is used.

## Settings

`LucisTogether.ini` beside the DLL. Without it the DLL only forwards DirectInput.

```ini
[LucisTogether]
Mode=probe            ; probe, demo, host, join or off
Address=192.168.1.20  ; host only: this PC's private address
Invite=               ; join: the host's LT9 code
```

- `probe` makes 100 round trips with no movement and no network.
- `demo` walks Gladio around a small circle for a minute, with no network.
- `host` writes its code to `LucisTogether-invite.txt`. Keep that file private.
- Results go to `LucisTogether.log`. The desktop overlay and the DLL refuse to run together. `SecondCopy=1` lifts that for two games on one PC.

There is no in-game lobby yet.

## Build and test

`./build.sh` needs mingw-w64. `python3 tests/run.py` needs wine, mono and mcs. The tests run the DLL in a stand-in `ffxv_s.exe` that follows the graph's data protocol. It has no AI, collision, animation or engine timing.

`LiveTest.ps1` installs, reads and removes the DLL for a real check.

# Lucis Together in-game DLL (2.0 alpha)

`dinput8.dll` replaces the separate `LucisTogether.exe`. FFXV loads it from the game folder, and it talks to the Flagrum mod from inside the game process. It works with the 1.9.1 mod, and with mod 2.0 either player can control any of the four characters.

Tested in the real game (Steam build 6575095) with a scripted second player on the same PC: hosting, joining, the lobby, walking, turning and jumping. Still open: two real PCs, and a clear look at turns on the joining side, and everything that needs mod 2.0. Character swapping has only run in the stand-in game.

## Install and remove

1. Close FFXV. Enable the 1.9.1 mod or mod 2.0 in Flagrum, not both. Do not run `LucisTogether.exe`.
2. Copy `dinput8.dll` into the folder that holds `ffxv_s.exe`. If another `dinput8.dll` is already there, stop: it belongs to a different mod.
3. Launch the game as usual, in windowed or borderless mode, and load a spare save with Noctis and Gladio. The lobby opens over the game. **F8** or the tray icon opens it again.
4. Enter your name if you like. One player chooses **Host a session**, then **Copy invite**, and sends it privately. The other copies it and chooses **Paste invite and join**. If Windows Firewall asks about FFXV on the host, allow it on private networks only.

To remove it, close the game and delete `dinput8.dll` and the `LucisTogether*` files beside it. The file has that name because Windows looks in the game folder first when FFXV asks for DirectInput. The DLL passes the game's request on to Windows' own copy.

**Leave session** ends the session. With the 1.9.1 mod, Gladio stays controlled until the game restarts, so that player can only rejoin, not host.

## Lobby and status panel

- The lobby works with the mouse, the arrow keys, Tab and Enter, or an Xbox-style (XInput) controller. Press both sticks in for half a second to open or close it. The game is not blocked from seeing the same buttons. `Controller=0` turns this off.
- It shows each step of connecting and says what to do when one fails.
- While you play, a small panel at the top left shows your friend's name, distance, direction and signal. It shrinks when you are together and all is well. Up on its dial is the way your character faces, not the camera.
- Names travel in a second signed message about once a second. 1.9.1 and older DLLs ignore it, and then the lobby says "Your friend".
- The lobby reads the clipboard only when you choose **Paste invite and join**.

## Swapping characters (mod 2.0)

- The lobby's party row shows who plays whom. Choose a free character to take them, at any time outside battle. Changing character in the game's own menu works too.
- The host starts as whoever the save has, and the joiner as Gladiolus. `Character=` in the ini picks another one.
- Two players never keep the same character. If both want one, the joiner gives way. If you take your friend's character in the game's menu, you are switched back.
- The companion that stands in for your friend is always the character your friend plays, so that character must be in your party too.
- Party members nobody plays stay with each PC's own game AI. They can stand in different places on the two screens.
- The desktop overlay needs the 1.9.1 mod. A player with the DLL and the 1.9.1 mod can link with one on 2.0, but cannot swap.

The mod reports the party, the player and the companion in a status vector (tag 6817421), and the companion's rotation in another (tag 6917421). Three groups of inbox commands ask for a character (999900 plus the game's player number), change to one directly (999905 plus it) or pick the companion (999910 plus it). The DLL asks first, tries the direct change after 4 seconds, and remembers which one worked.

## How it reaches the script

The desktop overlay already proved, in game, that the 1.9.1 graph's tagged vectors can be found in memory, read, and answered through the one-shot inbox. The DLL does the same from inside, so no named-variable (`LabeledVariableManager`) binding, engine hook or Drautos change is needed.

- It looks only in private read/write memory, skips thread stacks, and ignores compiled templates because their phase never changes.
- The only thing it writes is the inbox vector, with a 16-byte compare-and-swap that fails if the game touched the slot first. An unaligned slot falls back to check-then-write.
- Memory the game frees mid-read is reported as a miss instead of crashing.
- It opens no process handles, hooks no functions and patches no code.
- F8 and F9 are normal Windows hotkeys, registered only while the game is in front. The DLL reads no other keys outside its own lobby. It reads the controller while the game is in front.
- It speaks LT19, so a DLL player and an overlay player can link. Movement and connection rules match `src/PartyLink.cs`, including the fixes from pull request 1.

## Shared fight

This needs the 2.0 mod on both PCs. **F9**, on either side, puts the same enemy in both games. F9 again calls it off. Both players must be linked, outside battle and within 40 units of each other.

Each game runs its own copy of the enemy, so attacks, animations and hits stay local. Only health is shared: each side sends the running total of damage dealt in its own game, and the enemy's health is its maximum minus both totals. A lost, repeated or late packet does no harm. The game's own AI fights for the friend's character, which is brought back when it strays more than 6 units from where the friend stands. The guest's enemy follows the host's when they drift more than 5 units apart.

The state travels in a second signed message (`LTC1`, 112 bytes, 10 per second) on the same socket and key. Players without it reject and ignore it. The script half is `src/Combat.ps1`. The rules are in `src/fight.h`.

The script starts the battle by filling the encounter gauge. It also makes a battle area with a 40 unit radius around the enemy and keeps trying to add the enemy to it. The log says how that went once the enemy is gone. The game does not end a forced battle, so the DLL asks the script to end it when the enemy is gone. In battle a companion's own AI overrides small moves, so a companion more than 10 units from its friend is placed there in one jump. An enemy recovers health slowly by itself, so the last hit is sent with twice its maximum health.

Live tests on one PC showed that the enemy appears, takes hits, follows a friend's damage and can be defeated, and that a battle starts in which the whole party fights. They also showed that the enemy does not fight back, battle mode stayed on afterwards and companions did not move. The fixes for these pass in the stand-in game but have not run in FFXV yet.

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
Mode=lobby            ; lobby (default), probe, demo, moves, swap, fight, host, join or off
Address=192.168.1.20  ; host mode only: this PC's private address
Invite=               ; join mode: the host's LT9 code
SecondCopy=0          ; 1 allows two games on one PC and offers 127.0.0.1
Name=                 ; the name your friend sees, saved by the lobby
Character=            ; mod 2.0: start as noctis, gladio, ignis or prompto
Controller=1          ; 0 ignores the controller
Jumps=1               ; 0 stops the companion from copying jumps
Turns=1               ; 0 stops the companion from copying turns on the spot
Trace=0               ; 1 logs every update and tries to read which way the companion faces
```

- `probe` makes 100 round trips with no movement and no network.
- `demo` walks Gladio around a small circle for a minute, with no network.
- `moves` makes Gladio turn, walk and jump, then logs the result of each step. It needs no network and no second player.
- `fight` creates one enemy, acts as a second player who hits it, and logs a PASS or FAIL for each step. Stand on open ground away from an outpost and press F9 to start. `FightDelay=5` starts it by itself after 5 seconds instead. Fight normally when the log asks. It needs the 2.0 mod, but no second player. `Character=Gladiolus` runs it as Gladiolus.
- `swap` needs mod 2.0. It plays each party member in turn and walks the other three a few steps with each. No network or second player.
- `host` writes its code to `LucisTogether-invite.txt`. Keep that file private.
- Results go to `LucisTogether.log`. The log never holds the invite. The desktop overlay and the DLL refuse to run together unless `SecondCopy=1`.

## Player package

`python3 package.py <1.9.1 .fmod> <output .zip>` packs the built DLL, the mod and [PLAYER.txt](PLAYER.txt). It checks that the mod is the released 1.9.1 file.

## Build and test

`./build.sh` needs mingw-w64. `python3 tests/run.py` needs wine, mono, mcs, Xvfb, openbox, xdotool and ImageMagick. The tests run the DLL in a stand-in `ffxv_s.exe` that follows the graph's data protocol. It has no AI, collision, animation or engine timing.

The lobby test uses a real mouse and keyboard path on two virtual screens. `python3 tests/run.py lobby` runs only that test. The other parts are `unit`, `singles`, `linked` and `picker`.

`../tests/GraphSim.py graph.xml` runs the nodes of the built mod script outside the game, for every pair of player and companion. It shows the wiring is right, not how FFXV reacts.

`preview.exe` draws every lobby and panel state, and GitHub keeps the pictures it makes on Windows. GitHub builds the DLL on every push, scans it with Defender and runs the probe on Windows.

`LiveTest.ps1` installs, reads and removes the DLL for a real check.

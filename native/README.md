# Lucis Together in-game DLL (2.0 alpha)

`dinput8.dll` replaces the separate `LucisTogether.exe`. FFXV loads it from the game folder, and it talks to the **unchanged 1.9.1 Flagrum mod** from inside the game process.

Tested in the real game (Steam build 6575095) with a scripted second player on the same PC: hosting, joining, the lobby, walking, turning and jumping. Still open: two real PCs, and a clear look at turns on the joining side.

## Install and remove

1. Close FFXV. Keep the 1.9.1 mod enabled in Flagrum. Do not run `LucisTogether.exe`.
2. Copy `dinput8.dll` into the folder that holds `ffxv_s.exe`. If another `dinput8.dll` is already there, stop: it belongs to a different mod.
3. Launch the game as usual, in windowed or borderless mode, and load a spare save with Noctis and Gladio. The co-op menu opens over the game. **F10** or the tray icon opens it again.
4. Enter your name if you like. One player chooses **Host a session**, then **Copy invite**, and sends it privately. The other copies it and chooses **Join a friend**. If Windows Firewall asks about FFXV on the host, allow it on private networks only.

To remove it, close the game and delete `dinput8.dll` and the `LucisTogether*` files beside it. The file has that name because Windows looks in the game folder first when FFXV asks for DirectInput. The DLL passes the game's request on to Windows' own copy.

**Leave session** ends the session. Gladio stays controlled until the game restarts, so that player can only rejoin, not host.

## Co-op menu and in-game bar

- They are drawn to look like FFXV's own menus, at the same places and sizes, and scale with the game's height. The code draws every shape itself. The font is Outfit, under the [SIL Open Font License](assets/Outfit-OFL.txt), built into the DLL. No game art or fonts are included.
- The menu works with the mouse, the arrow keys, Tab and Enter, or an Xbox-style (XInput) controller. Press both sticks in for half a second to open or close it. The game is not blocked from seeing the same buttons. `Controller=0` turns this off.
- It shows each step of connecting and says what to do when one fails.
- While you play, a bar above the party's health bars at the bottom right shows your friend's name, distance, direction and signal. A line above it appears when something changes. Up on its dial is the way your character faces, not the camera.
- The game's main menu, map and loading screens stop the script. The DLL then keeps sending the player's last position, so the link stays up, the companion stands still and the friend reads "is in a menu". Versions without this just see the player stand still.
- Names travel in a second signed message about once a second. 1.9.1 and older DLLs ignore it, and then the lobby says "Your friend".
- The lobby reads the clipboard only when you choose **Join a friend** with the Invite row empty. **Leave session** asks before it ends.

## Inside the game's own menus (needs the co-op menu mod)

A second Flagrum mod, still in testing, changes the scripts of the main menu, map, quest list, map photos and Esc menu. With it:

- A **Co-op** entry appears under the last entry of the main menu and the Esc menu while their first page shows. Press **F10** to open it. The game's own cursor cannot reach it, because the DLL draws it over the menu, and the game holds the mouse in the middle of its main menu.
- The scripts no longer raise the game's pause counter while a session is open. In the live test the co-op script then kept running behind the Esc menu, but not behind the main menu and map, because the game program pauses those by itself. A newer version of the mod undoes the program's pause as well and locks the player's controls while a menu is open, so menu keys no longer move the character. It has not run in the game yet. Do not ship the menu mod before that.

The scripts write a tagged vector while a menu is open and only read a second one that says whether a session runs. `src/menus.h` finds both with the same kind of scan as below. It scans up to six times in the first five minutes, again when a session starts, and stops once it has seen a menu open. The only thing it writes is the x of that second vector, 0 or 1. Without the mod it finds nothing and writes nothing. It is off unless `Menus=1`.

## How it reaches the script

The desktop overlay already proved, in game, that the 1.9.1 graph's tagged vectors can be found in memory, read, and answered through the one-shot inbox. The DLL does the same from inside, so no named-variable (`LabeledVariableManager`) binding, engine hook or Drautos change is needed.

- It looks only in private read/write memory, skips thread stacks, and ignores compiled templates because their phase never changes.
- The only thing it writes here is the inbox vector, with a 16-byte compare-and-swap that fails if the game touched the slot first. An unaligned slot falls back to check-then-write.
- Memory the game frees mid-read is reported as a miss instead of crashing.
- It opens no process handles, hooks no functions and patches no code.
- F10 is a normal Windows hotkey, registered only while the game is in front. The DLL reads no other keys outside its own lobby. It reads the controller while the game is in front.
- It speaks LT19, so a DLL player and an overlay player can link. Movement and connection rules match `src/PartyLink.cs`, including the fixes from pull request 1.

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
Mode=lobby            ; lobby (default), probe, demo, moves, smooth, host, join or off
Address=192.168.1.20  ; host mode only: this PC's private address
Invite=               ; join mode: the host's LT9 code
SecondCopy=0          ; 1 allows two games on one PC and offers 127.0.0.1
Name=                 ; the name your friend sees, saved by the lobby
Controller=1          ; 0 ignores the controller
Menus=0               ; 1 links the co-op menu mod, still in testing
Key=F10               ; the key that opens the co-op menu, F1 to F12. The game's defaults leave F2, F3 and F9 to F12 free, and Steam uses F12
Jumps=1               ; 0 stops the companion from copying jumps
Turns=1               ; 0 stops the companion from copying turns on the spot
Trace=0               ; 1 logs every update and tries to read which way the companion faces
```

- `probe` makes 100 round trips with no movement and no network.
- `demo` walks Gladio around a small circle for a minute, with no network.
- `moves` makes Gladio turn, walk and jump, then logs the result of each step. It needs no network and no second player.
- `smooth` walks Gladio at four speeds behind a made-up second player with uneven arrivals. It logs how even each leg was, and how his position moved between frames. It needs no network and no second player.
- `host` writes its code to `LucisTogether-invite.txt`. Keep that file private.
- Results go to `LucisTogether.log`. The log never holds the invite. The desktop overlay and the DLL refuse to run together unless `SecondCopy=1`.

## Player package

`python3 package.py <1.9.1 .fmod> <output .zip>` packs the built DLL, the mod and [PLAYER.txt](PLAYER.txt). It checks that the mod is the released 1.9.1 file.

## Build and test

`./build.sh` needs mingw-w64. `python3 tests/run.py` needs wine, mono, mcs, Xvfb, openbox, xdotool and ImageMagick. The tests run the DLL in a stand-in `ffxv_s.exe` that follows the graph's data protocol. It has no AI, collision, animation or engine timing.

The lobby test uses a real mouse and keyboard path on two virtual screens. `python3 tests/run.py lobby` runs the unit checks and that test only, and `menus` does the same for the entry in the game's menus. Run them one at a time, because they share a network port. `preview.exe` draws every lobby and panel state, and GitHub keeps the pictures it makes on Windows. GitHub builds the DLL on every push, scans it with Defender and runs the probe on Windows.

`LiveTest.ps1` installs, reads and removes the DLL for a real check.

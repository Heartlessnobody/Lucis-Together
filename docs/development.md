# Development

## What's in this repository

| Path | What it is |
| --- | --- |
| `native/src/` | The DLL, in C++. `dllmain.cpp` starts it, `bridge.h` talks to the game's script, `link.h` is the network, `lobby.h` and the `ui_*.h` files are the co-op menu |
| `native/tests/` | A stand-in game, unit checks and the main test script |
| `native/build.sh`, `native/package.py` | Build the DLL, and pack the ZIP for players |
| `native/LiveTest.ps1` | Installs, reads and removes the DLL for a check in the real game |
| `native/PLAYER.txt` | The READ ME that goes in the players' ZIP |
| `src/Graph.ps1`, `src/Package.ps1` | Build the Flagrum mod from your own copy of the game |
| `src/menus/` | Build the no-pause menus, and [combine them](../src/menus/README.md) with that mod into the one file that players install |
| `src/*.cs` | The [retired overlay](desktop-overlay.md). Its link and movement code is still used by the tests |
| `tests/` | The network simulator and the Defender scan |
| `docs/` | The [user guide](user-guide.md), [how it works](how-it-works.md) and [open problems](open-problems.md) |
| `AGENTS.md` | Rules and safe tasks for Codex and other coding agents |

Read [How it works](how-it-works.md) first, and the [DLL reference](../native/README.md) for modes and settings.

## Build the DLL

You need Linux, or WSL on Windows. The game is not needed.

```sh
sudo apt-get install g++-mingw-w64-x86-64-posix
sh native/build.sh
```

This writes `dinput8.dll` and the test programs to `native/out/`.

## Build the Flagrum mod

You need Windows x64, PowerShell 7, the .NET Framework 4.x C# compiler, the game, and:

- The Flagrum 1.6.5 program folder, which holds `Flagrum.Core.dll` and `Flagrum.Application.dll`.
- `XmlBinary2Writer.cs` from the Flagrum source, in `Flagrum.Core` under `Entities/Xml2`. The tested file has SHA-256 `D33D6ACCC0FB6E4D02DC061A0053079FFC7408C73D2BB06F0C4C913B62E8FF25`.

```powershell
./Build.ps1 -GameDir 'D:\SteamLibrary\steamapps\common\FINAL FANTASY XV' -FlagrumDir 'D:\Flagrum\app' -WriterPath 'D:\FlagrumSource\XmlBinary2Writer.cs'
```

The mod goes to `dist/LucisTogether-2.0.fmod`. Then [build the no-pause menus and combine them](../src/menus/README.md) with it. The script also builds the retired overlay and a ZIP of it. Don't give that ZIP to players.

## Pack the players' ZIP

```sh
python3 native/package.py LucisTogether-2.0.fmod LucisTogether.zip
```

This needs the DLL from `native/out/` and the exact mod file named by its hash in `package.py`. It refuses any other file. If you rebuilt the mod, update that hash.

## Test without the game

| Command | Checks | Needs |
| --- | --- | --- |
| `sh tests/sim.sh` | Two simulated players on 10 good and bad networks | `mono-mcs` and `mono-runtime` |
| `python3 native/tests/run.py` | The DLL in a stand-in game: script, network, menu and movement | The DLL built, plus the packages below |
| `sudo python3 native/tests/network.py` | The DLL between two stand-in games on eight kinds of network | The same as `run.py`, and root |
| `./BuildUI.ps1` | Compiles the retired overlay and runs its offline tests | Windows |
| `./tests/NetSim.ps1` | The same simulator as `sim.sh` | Windows |

```sh
sudo apt-get install mono-mcs mono-runtime libmono-system-core4.0-cil wine wine64 xvfb openbox xdotool imagemagick
```

`run.py` can run chosen parts, such as `unit`, `clock`, `linked`, `lobby` or `menus`. Don't run two copies at once, because they share a network port.

GitHub runs these on every pull request:

- **Test:** the overlay's offline tests, the simulator, and a check that every PowerShell script parses.
- **Native DLL:** builds the DLL, scans it with Microsoft Defender, draws every menu state, and runs the DLL in the stand-in game on Windows.

It doesn't run `run.py`, so run that yourself when you change the DLL.

**A pass here is not proof that it works in FFXV.** The stand-in game has no AI, collision, animation or engine timing.

## Test in the real game

Use a spare save, back up your saves, and never save during a test. Keep `LiveTest.ps1` in one folder with the `dinput8.dll` you want to test, or run it from `native/` after a build.

```powershell
./LiveTest.ps1 -GameDir <folder with ffxv_s.exe> -Mode probe   # install in a test mode
./LiveTest.ps1 -GameDir <folder with ffxv_s.exe> -Wait 300     # wait for the result
./LiveTest.ps1 -GameDir <folder with ffxv_s.exe> -Remove       # put things back
```

| Mode | What it does |
| --- | --- |
| `probe` | 100 round trips to the script, with no movement |
| `demo` | Gladiolus walks a small circle |
| `moves` | Turns, walks and jumps, with a result for each step |
| `party` | Takes party members out and brings them back |
| `smooth` | Checks for even walking at several speeds |
| `ground` | Measures how far from the player the game keeps solid ground. Needs a file of points |
| `far` | One PC, about three minutes: whether the companion stays with a friend far away while you fight. Needs the same file |
| `short` | Changes character three times and walks out of the outpost as Gladiolus |
| `lobby` | The normal co-op menu |

None of these needs a second player. The script never replaces a `dinput8.dll` it didn't install.

When you report a result, say whether it came from the stand-in game, from one real game with a scripted player, or from two real PCs.

## Rules for changes

- **Never commit game files,** extracted scripts, game art, built mods, logs or invite codes. `.gitignore` covers the usual ones.
- **Change movement rules in both places:** `src/PartyLink.cs` and `native/src/link.h` with `trail.h`. `run.py` fails if they disagree.
- **Keep the network format compatible,** or give it a new name so that old versions ignore it.
- **Update the docs in the same pull request.** What players see goes in the [user guide](user-guide.md) and `native/PLAYER.txt`. The feature table is in the [README](../README.md).
- **Only call something working once it has run in the real game.**

The pictures in `docs/images/` come from `run.py lobby`, which saves them in `native/out/`. They show only what the DLL draws, with none of the game's art.

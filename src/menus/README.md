# Co-op menus

Builds two mods. The second holds everything from the first, so use only one of them.

- `LT-CoopMenus-Menus.fmod`: while a co-op session runs (script vector tagged 7743629 with x = 1), the main menu, map, Esc menu, quest list and photo list keep the world running, and the player's controls are switched off while one is open.
- `LT-CoopMenus-Dialogs.fmod`: also signals when a message or choice window is open. The co-op DLL uses it to keep the world running then. The controls stay on.

Without a session everything behaves as in the original game.

Needs Windows, PowerShell 7, the game (Steam build 6575095), the Flagrum 1.6.5 application folder and Flagrum's `XmlBinary2Writer.cs`, the same inputs as the main build. The game folder is only read. The build stops if a game archive is not the expected one.

```powershell
./BuildCoopMenus.ps1 -GameDir '<game folder>' -FlagrumDir '<Flagrum app folder>' -WriterPath '<path>/XmlBinary2Writer.cs'
./TestCoopMenus.ps1
./CombineMods.ps1 -Main '<path>/LucisTogether-2.0.fmod' -Extra out/dist/LT-CoopMenus-Dialogs.fmod -FlagrumDir '<Flagrum app folder>' -OutFile '<new file>.fmod'
```

Add `-Build Menus` or `-Build Dialogs` for one mod. The mods are written to `out/dist`. `out/build` holds decoded and edited game scripts, so keep `out/` out of the repository.

`CombineMods.ps1` copies the packed files of both mods into one file with the ID, name and picture of `-Main`, then checks every file against the inputs.

## Tips and dialog windows

The DLL keeps the game running for these by itself. No script lowers anything, and the pause counter is never changed.

How the game pauses (offsets are for `ffxv_s.exe`): the first pause raises the counter from 0 to 1 and sets the byte "pause wanted". The end of the last one lowers it from 1 to 0 and clears that byte. Once a frame the game copies "pause wanted" to "paused", and the world, the scripts and the GetPause node go by "paused", not by the counter.

- Settings object = pointer at (pointer at +0x4CEDDD8) + 8. Its function table must hold +0x692D3C0 at +0x18 and +0xD8C9F0 at +0x20. "Paused" is the byte at +0xC, "pause wanted" the byte at +0xD.
- Manager = pointer at +0x45E0090. Tip entity = pointer at manager +0x1E8, and its function table +0x58 must hold +0x12B89C0. A tip that pauses is open while the byte at entity +0x258 is 1 and the int32 at entity +0x220 is not -1.
- A message or choice window is open while the signal of `menuswfentry_systemwindow` has x = 1: start value (0,0,0,7644017), then x = 1, y = paused, z = beats, w = 7644017 or 7644018 in turn, every 0.1 s and at once on opening. One write with x = 0 at closing.

The DLL's steps, every 10 to 50 ms:

1. Remember when "pause wanted" was last 0.
2. When a tip or window opens in a session, go on only if that was just before the opening (up to 0.4 s before a window's first signal, because the script hears about it late). Otherwise something else already held the pause.
3. If "pause wanted" is 1, change that one byte from 1 to 0 with an atomic compare-and-swap. Do it once for each opening.

Leave the counter and the tip's own byte alone. The game lowers the counter itself at closing, so nothing can be counted twice or stay paused. Lowering only the counter would not work: the byte stays 1, and the game's own leave at 0 does not clear it. While a tip or window is open, another pause that begins does not stop the game either, because only the first one sets the byte.

## Tests

The tests read `out/build` and walk the added nodes against a small model of the game's pause counter and player switches. They do not start the game. Use `-Only Counter`, `Esc`, `Signal` or `Program` for one part, and `-Seed` and `-Runs` for other random visits.

Two builds of the same mod differ in a few header bytes, because Flagrum picks a random key for each script. Compare the scripts inside, not the file hash.

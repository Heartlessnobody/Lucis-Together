# The retired desktop overlay

Up to version 1.9.1, Lucis Together used a separate Windows program, `LucisTogether.exe`. It showed the lobby and connected the two games from outside.

**Don't use it to play.** Its downloads were removed on December 31, 2026 after antivirus warnings, and `dinput8.dll` does the same job from inside the game. See the [user guide](user-guide.md).

## If you still have it

1. Close the game and the program.
2. Delete `LucisTogether.exe` and its folder. If your antivirus has quarantined it, leave it there.
3. Keep the Flagrum mod if it is version 1.9.1, because the DLL uses the same one. Delete older versions in Flagrum.

The program and the DLL refuse to run together.

## Why its code is still here

The tests compare the DLL's movement and network rules with the overlay's, in `src/PartyLink.cs`. The network simulator runs that code too.

The full [1.9.1 instructions](https://github.com/Heartlessnobody/Lucis-Together/blob/d4ef29e5176b12f80802936c86a7cb519544aafe/README.md) are in the repository's history.

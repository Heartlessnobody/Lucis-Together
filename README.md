# Lucis Together

Two-player co-op for **Final Fantasy XV Windows Edition** on Steam. Each of you runs your own copy of the game, plays one of the four friends, and sees the other move in both games.

**Status: early alpha. The stable version is 2.0 alpha 10,** which passed its test on two real PCs over a home network. An [experimental version](https://github.com/Heartlessnobody/Lucis-Together/pull/31) adds joining from the main menu, story companions and shared enemies, but has not run in the real game yet and can't connect to alpha 10. What the tests find goes in the [to-do list](TODO.md).

[Download](https://github.com/Heartlessnobody/Lucis-Together/releases) · [Install](#install-and-play) · [What doesn't work yet](#what-doesnt-yet) · [To-do list](TODO.md) · [User guide](docs/user-guide.md) · [Troubleshooting](docs/user-guide.md#troubleshooting)

![The co-op menu during a session: a list of options, four connection steps with ticks, and the two players' names on Noctis and Gladiolus](docs/images/menu-session.png)

## What works

- **Seeing each other** stand, walk, run, turn and jump.
- **Four characters.** Either player can switch between Noctis, Gladiolus, Ignis and Prompto, outside battle.
- **Distance.** You can go far apart. Where your game has no ground loaded that far out, the game's AI plays your friend's character until you meet again.
- **Co-op menu** on F10, for mouse, keyboard or controller, with an invite code to connect.
- **No pausing.** Your game keeps running behind the main menu, map, Esc menu and tips, so your friend can play on.

## What doesn't yet

- Only the test enemy you call with **F9** (from alpha 9) is shared. Other fights, enemies, quests, items and saves are separate in each game.
- If wild enemies attack one of you while you are far apart, that game pulls your friend's character into the fight. It goes back a few seconds after the fight.
- Characters other than Noctis may not jump.
- In battle, party members nobody plays can stand in different places on your two screens. Outside battle, alpha 9 keeps them together.
- Two real PCs have only been tested on one home network. ZeroTier and Tailscale are untested.

## Install and play

One of you is the **host** and starts as Noctis. The **friend** joins and starts as Gladiolus. These are the short steps. The [user guide](docs/user-guide.md) explains each one.

### What you need (both PCs)

- Your own Steam copy of the game, build 6575095
- [Flagrum](https://github.com/Kizari/Flagrum/releases) 1.6.5, the FFXV mod manager
- The same Lucis Together ZIP
- A spare save at Hammerhead, as Noctis, with all four characters in the party
- Windowed or borderless display mode

### Install or update (both PCs)

1. Back up **Documents > My Games > FINAL FANTASY XV**.
2. Close the game. Unzip the [download](https://github.com/Heartlessnobody/Lucis-Together/releases).
3. In Flagrum, delete any older Lucis Together mod. Then install and enable `LucisTogether-2.0.fmod`.
4. Copy `dinput8.dll` into the game folder, next to `ffxv_s.exe`. If a different mod's `dinput8.dll` is there, stop.

### Play together

1. Both start the game [through Flagrum](docs/user-guide.md#start-the-game-with-your-mods) and load the spare save.
2. Both stand at the same spot, and close the quest screen if it opens.
3. **Host:** press **F10**, pick your network, choose **Host a session**, then **Copy invite**. Send the code privately.
4. **Friend:** copy the code, press **F10** and choose **Join a friend**.
5. Close the menu. The bar at the bottom right shows your friend's name and distance.

To switch character, press **F10** and pick one that nobody plays.

### In different homes

Use a free private network app, such as [ZeroTier or Tailscale](docs/user-guide.md#3-connect-your-pcs). On the same home network you need nothing extra. Don't open ports on your router.

### If something goes wrong

- **No co-op menu:** click into the game and press F10. Check that `dinput8.dll` is next to `ffxv_s.exe`.
- **"Can't find the mod in this save":** enable the mod in Flagrum and start the game through Flagrum.
- **"Waiting for your friend" stays:** check the network the host picked, and allow FFXV in Windows Firewall on the host's PC.
- **Your character doesn't move:** hold a direction for a few seconds. If that doesn't help, load the save again.
- **Your antivirus reports a file:** stop, and report it. Don't turn protection off.

There are more fixes in [Troubleshooting](docs/user-guide.md#troubleshooting).

## Reporting a problem

[Open an issue](https://github.com/Heartlessnobody/Lucis-Together/issues). Say what you did, what you saw and which build you have. Attach `LucisTogether.log` from both game folders. It holds positions and timings, not your invite code. Check that your screenshots show no invite code either.

## Saves

- **Don't save during a test.** Switching character changes the party in your save.
- The game autosaves by itself and deletes its oldest autosaves, so make a backup every time. You can also turn autosave off in the game's options.
- To undo a session, [restore your backup](docs/user-guide.md#1-back-up-your-saves).

## Progress

The goal is a world that is fully synced to the host. The [to-do list](TODO.md) has every open item.

| Part | State |
| --- | --- |
| Walking around together | In alpha 9 |
| Switching characters | In alpha 9, with the whole party in the same places on both PCs |
| Test on two real PCs | First tests done, more to come |
| Fighting one enemy together | Works on two real PCs with one test enemy, in alpha 9 |
| Sharing ordinary enemies | In development, an earlier build worked on two real PCs, [pull request 22](https://github.com/Heartlessnobody/Lucis-Together/pull/22) |
| Joining from the main menu, in the host's world | In development, passed on two real PCs, [pull request 15](https://github.com/Heartlessnobody/Lucis-Together/pull/15) |
| Time of day | In alpha 10, works on two real PCs |
| Reviving a downed player | Planned |
| Starting, loading and watching cutscenes together | Planned |
| Playing the story together | In development, [pull request 16](https://github.com/Heartlessnobody/Lucis-Together/pull/16) |

## For developers

- `native/`: the DLL, its tests and its [reference](native/README.md) with every setting and test mode
- `src/`: the scripts that build the Flagrum mod, and the code of the [retired overlay](docs/desktop-overlay.md), which the tests still use
- `tests/`: the script and network simulators
- [How it works](docs/how-it-works.md): the game script, the DLL and the network messages
- [Development](docs/development.md): building, testing and rules for changes
- [Open problems](docs/open-problems.md): what is known, and where to start
- [AGENTS.md](AGENTS.md): the handover for Codex and other coding agents

## License

The project's own code and documentation are under the [MIT License](LICENSE). It does not cover:

- FINAL FANTASY XV itself, including its files, scripts, art and names. The built Flagrum mod contains a changed copy of one of the game's scripts, so the license doesn't cover that part of it.
- The Outfit font used in the menu, which has its own [SIL Open Font License](native/assets/Outfit-OFL.txt).

## Credits

- [Flagrum](https://github.com/Kizari/Flagrum), which builds and loads the mod
- [Outfit](https://github.com/Outfitio/Outfit-Fonts), the menu's font

This is an unofficial fan project. It is not made or endorsed by Square Enix, and FINAL FANTASY is their trademark. You need your own copy of the game.

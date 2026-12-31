# Lucis Together

Lucis Together is a two-player co-op mod for **Final Fantasy XV Windows Edition**. Each of you runs your own copy of the game, plays any of the four friends, and sees the other move in both games.

> **This is an early test version with no public download yet.** You can walk around together and switch characters. You can't fight or do quests together. It has been tested in the real game on one PC with a scripted second player, not yet on two real PCs.

![The co-op menu during a session: a list of options, four connection steps with ticks, and the two players' names on Noctis and Gladiolus](docs/images/menu-session.png)

## Start here

| You want to | Read |
| --- | --- |
| Install the mod and play with a friend | [User guide](docs/user-guide.md) |
| Fix a problem | [Troubleshooting](docs/user-guide.md#troubleshooting) |
| Understand how it works | [How it works](docs/how-it-works.md) |
| Build, test or change it | [Development](docs/development.md) |
| Look up every DLL setting and test mode | [DLL reference](native/README.md) |

## What works

| Feature | State |
| --- | --- |
| Seeing each other stand, walk, run, turn and jump | Works in the real game with a scripted second player |
| Connecting with an invite code over UDP | Works in the real game on one PC. Not yet tried between two PCs |
| Playing any of the four characters | Works in the real game, when all four are in the party. Gladiolus has fought with his own weapon. **Characters other than Noctis may not jump** |
| Distance | Up to about 100 units apart. Tested in the real game without a second player |
| Being in a game menu | The link stays up, and your friend reads that you are in a menu |
| Fights, enemies, quests, items and saves | Not shared. Each game keeps its own |

## In development

These are not in a finished build:

- **Fighting one enemy together** ([pull request 7](https://github.com/Heartlessnobody/Lucis-Together/pull/7))
- **Joining from the main menu, in the host's world** ([pull request 15](https://github.com/Heartlessnobody/Lucis-Together/pull/15))
- **Playing the whole story together** ([pull request 16](https://github.com/Heartlessnobody/Lucis-Together/pull/16))

## What you need

- Two Windows PCs, each with its own Steam copy of the game (build 6575095)
- [Flagrum](https://github.com/Kizari/Flagrum) 1.6.5, the FFXV mod manager, on both PCs
- The same home network, or a private network app such as ZeroTier or Tailscale

The mod has two parts: a Flagrum mod that changes one game script, and `dinput8.dll`, which goes in the game folder and connects the two games. An older version used a separate program, `LucisTogether.exe`. That program is [retired](docs/desktop-overlay.md), and its downloads were removed after antivirus warnings.

## Reporting a problem

[Open an issue](https://github.com/Heartlessnobody/Lucis-Together/issues) and say what you did, what you saw, and which build you have. `LucisTogether.log` from the game folder helps. It holds positions and timings, not your invite code. Check that your screenshots show no invite code either.

## Credits and legal

This is an unofficial fan project. It is not made or endorsed by Square Enix, and FINAL FANTASY is their trademark. You need your own copy of the game, and no game files or art are included here.

You may use, change and share this project's own code and documentation under the [MIT License](LICENSE). Keep the licence text with any copy. It does not cover:

- FINAL FANTASY XV itself, including its files, scripts, art and names. The built Flagrum mod contains a changed copy of one of the game's scripts, so the licence doesn't cover that part of it.
- The Outfit font used in the menu, which has its own [SIL Open Font License](native/assets/Outfit-OFL.txt).

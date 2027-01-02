# How it works

FFXV has no multiplayer to switch on. Lucis Together runs two separate single-player games and makes one party member in each copy the other player's movements.

```mermaid
flowchart LR
  subgraph A["Host's PC"]
    GA["FFXV + Flagrum mod<br/>Noctis is the player<br/>Gladiolus copies the friend"] <-->|tagged vectors<br/>in memory| DA[dinput8.dll]
  end
  subgraph B["Friend's PC"]
    DB[dinput8.dll] <-->|tagged vectors<br/>in memory| GB["FFXV + Flagrum mod<br/>Gladiolus is the player<br/>Noctis copies the host"]
  end
  DA <-->|signed UDP<br/>about 10 a second| DB
```

The time of day, the places of the other party members and one test enemy are shared too. Everything else, such as ordinary enemies, quests, items and saves, belongs to each game on its own.

This page describes mod 2.0 and the DLL on the main branch. The drawing shows the characters at the start. Both players can switch. The [DLL reference](../native/README.md) covers its modes, settings and design choices.

## The Flagrum mod

The mod replaces one script file, `worldshare_buddy.ebex`. `src/Graph.ps1` builds it from the script in your own game, so this repository holds none of the game's files.

About ten times a second the script:

1. Writes the player's position and rotation, and the companion's position.
2. Reads one command from an inbox, carries it out, and writes it back as an echo.

Two copies of this loop take turns, called phases 0 and 1. The script also reports who the player controls and who is in the party. When a player joins or picks a character, the DLL asks it to change.

## The DLL

FFXV loads `dinput8.dll` from its own folder when it asks Windows for DirectInput. The DLL passes that request on to Windows' own copy.

It finds the script's values by looking for tagged vectors in the game's private memory. Each has four numbers, and the fourth is a tag plus the phase:

| Tag | Direction | Holds |
| --- | --- | --- |
| 6517421 | From the game | Position of the player, as Noctis |
| 6617421 | From the game | Position of the player, as Gladiolus |
| 8439513 | From the game | Rotation of the player |
| 6317421 | From the game | Position of the companion |
| 7543381 | To the game | Inbox: the next command |
| 7423721 | From the game | Echo of the last command |
| 8011101 to 8011131 | From the game | Positions of Noctis, Gladiolus, Prompto and Ignis, in steps of 10 |
| 8023101 to 8023131 | From the game | Their rotations |
| 8035101 to 8035131 | To the game | An order for each, for the ones nobody plays (`src/Members.ps1`) |

The player's tag is 10000 higher during a battle.

A tag alone is not enough, because the game also keeps unused templates with the same numbers. The DLL accepts a vector only after it has seen the phase change several times.

The command slots are the only thing it writes. It swaps in a command only while the slot still holds the idle value, so it can't overwrite something the game has changed. It installs no hooks and changes no game code.

There are two exceptions. With the co-op menu mod, the DLL also writes a number that says whether a session is running. And when a tip box or dialog window pauses the game in a session, it clears the one byte that stops the world.

### Commands

The second number of a command says what it is:

| Value | Meaning |
| --- | --- |
| Negative | Do nothing. Used to test the round trip |
| 1.5 to 2.5 | Move up or down. 2 means no change in height |
| 10 and up | Walk by the given step, at most 0.9 units |
| 999997 | Turn to face a direction |
| 999998 | Stand still |
| 999905 to 999908 | Give the player control of one character. The last digit, counted from 5, is the character |
| 999910 to 999913 | Choose the companion that copies the friend |
| 999930 to 999933 | Make a new party of the same four, led by the chosen character |
| 999999 | Make Gladiolus the player, for older versions of the mod |

The characters are numbered 0 Noctis, 1 Gladiolus, 2 Prompto and 3 Ignis. The [DLL reference](../native/README.md#swapping-characters-mod-20) says why there is more than one way to change.

## The network link

The two DLLs talk directly over UDP. There is no server. The host listens on port **41771**.

An invite looks like `LT9-<address>-<key>`. The address is the host's private IPv4 address, and the key is 16 random bytes made for each session.

**Movement message, `LT19`, 114 bytes, once per script update:**

| Bytes | Content |
| --- | --- |
| 0 to 3 | `LT19` |
| 4 | 1 if sent by the friend who joined |
| 5 | 1 if in battle |
| 6 to 21 | The other side's session ID, as last heard |
| 22 to 25 | Number of the last message received |
| 26 to 81 | The pose: `PLT1`, own session ID, message number, time, position, rotation |
| 82 to 113 | HMAC-SHA256 of everything before it, using the key |

**Info message, `LTI1`, 123 bytes, about once a second:** the player's name, character, and whether their game is in a menu or loading (paused for 1.2 seconds or more) or they left on purpose. It is signed the same way. Version 1.9.1 of the old overlay ignores it.

**Party message, `LTP1`, 148 bytes, about ten times a second, from the host only:** where the host's four party members stand and face. The guest's game steers the two nobody plays there, by the same rules as the friend's character. It is signed the same way, and older versions ignore it.

**Clock message, `LTW1`, 84 bytes, once per script update, only from the host:** the hour and the day in the host's game. It is signed and tied to both session IDs. Versions without it ignore it.

Rules that keep the link safe:

- Only private addresses are accepted: `10.x`, `172.16.x` to `172.31.x`, `192.168.x`, and `100.64.x` to `100.127.x`, plus this PC itself.
- A message counts only if its signature is right, its number is new, and it answers a recent message.
- Messages are signed, not encrypted. Someone who can watch your network can read positions and names, but can't fake them. ZeroTier and Tailscale add their own encryption.

## Movement rules

- **Even walking:** the companion replays the friend's path slightly late, instead of chasing the newest position. This stops short, jerky steps.
- **Jumps:** a quick rise is read as a jump and copied as one push, sized for the height it is heading for. On two PCs the friend's character rose 1.7 to 2.7 units for a jump of about 1.5, because the mod expected too weak a gravity and learned its push from a small step. Both are fixed, but not yet seen in the game.
- **Lost messages:** the companion stands still after 0.4 seconds without news, and goes back to the game's AI after 1.2 seconds.
- **Distance:** the companion walks or is placed where the friend is, as far out as this PC's game has ground loaded, up to 1,900 units. Beyond that, it goes back to the game's AI until the players meet again.
- **Battle:** while your friend fights and you don't, their character keeps following them. While you fight, the game calls your whole party to you from any distance. So when your friend is over 40 units away, the script keeps hold of their character through the battle, and they keep following your friend. Once your friend is within 25 units, the game's AI has the character and fights beside you.
- **Renewing the hold:** the script's hold on the AI ends after 600 seconds (42 in older scripts), so the DLL renews it earlier by leaving out one order. The game uses that moment to pull a walking companion back to a far player. So the DLL waits until he has stood still for 1.5 seconds, and if he never does, it stops him for that long first.

The same movement rules exist twice, in `src/PartyLink.cs` and in `native/src/link.h` with `trail.h`. A test checks that both make the same decisions.

## Time of day

The friend's clock follows the host's. The host's clock is never changed. It works in the real game on two PCs.

Both games run their clocks at the same speed, so two players who start from the same save only need small corrections. The host's clock runs on while the friend loads, about half an hour of game time per minute, and resting moves it by hours.

- **More than 10 game minutes apart:** the friend's clock is set to the host's at once.
- **More than 20 game seconds apart:** the friend's clock stops, or runs twice as fast, until it is within 10 game seconds. A fight can cause such a small gap. The sky doesn't jump.
- **The host is loading or paused:** the host's clock stands still, so the friend's waits for it.
- **The link ends:** the friend's clock goes back to its normal speed and keeps the time it has.

`src/Clock.ps1` is the script half and `native/src/clock.h` holds the rules.

## Known limits, and why

| Limit | Cause |
| --- | --- |
| Characters other than Noctis may not jump | Not fully understood. As Gladiolus, holding the jump key made him bend down and get up, but no picture shows him off the ground |
| Switching needs all four in the party | The change makes a new party that names all four. With someone away, the DLL only hands over control, and that character can't attack or jump |
| Loading screens stop shared movement | The game stops its scripts during them. Menus, the map and tips did too, until the no-pause menus |
| One game version only | The script comes from build 6575095, and the DLL checks that file before it starts |

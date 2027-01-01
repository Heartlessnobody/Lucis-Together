# User guide

This guide takes two players from nothing installed to walking around together.

**Contents:** [Before you start](#before-you-start) · [Back up](#1-back-up-your-saves) · [Install](#2-install) · [Connect your PCs](#3-connect-your-pcs) · [Meet in the game](#4-meet-in-the-game) · [Host and join](#5-host-and-join) · [While you play](#while-you-play) · [Stop and remove](#stop-and-remove) · [Settings](#settings) · [Troubleshooting](#troubleshooting)

## Before you start

Test builds are on the [Releases page](https://github.com/Heartlessnobody/Lucis-Together/releases). You can also [build the files yourself](development.md).

The mod has been tested in the real game on one PC with a scripted second player. If you play on two real PCs, you are among the first to try it.

**You both need**

- Final Fantasy XV Windows Edition on Steam, build 6575095. The mod turns itself off on other versions.
- [Flagrum](https://github.com/Kizari/Flagrum/releases) 1.6.5, the FFXV mod manager.
- The same two mod files, from the same ZIP: `LucisTogether-2.0.fmod` and `dinput8.dll`. An older version on one PC doesn't work properly with this one.
- A spare save on foot, outside battle, that starts as Noctis with **all four characters in the party**. Both saves should be in the same place.
- Windowed or borderless display mode. Fullscreen can hide the co-op menu. Only windowed mode has been tested.

**Know the limits**

- The host starts as Noctis, and the friend who joins becomes Gladiolus. Both of you can [switch character](#switch-character).
- Fights, enemies, quests, items and saves are not shared.
- A character you switched to may not jump. Noctis can.
- Switching changes the party in your save, so don't save during a test.
- You can go far apart. The menu shows units as metres.

This guide is for the 2.0 alpha 6 ZIP and newer builds. If your co-op menu opens with **F8**, you have an old test version. Ask for the new ZIP, for both PCs.

## 1. Back up your saves

**Do this before every session, on both PCs.** The game writes autosaves when you load a save, and deletes its oldest ones, even if you never save. Also turn autosave off in the game's options.

1. Close FFXV.
2. Open **Documents > My Games** and copy the whole `FINAL FANTASY XV` folder to your desktop.

To restore it later, close FFXV, rename the `FINAL FANTASY XV` folder in My Games to `OLD`, and copy your backup into its place. If Steam asks which saves to keep, choose the ones on this PC.

## 2. Install

Do this on both PCs.

1. Close FFXV.
2. In Flagrum, delete any other version of Lucis Together. Right-click its card to find Delete. Flagrum refuses two versions at once. Also disable older co-op test mods, such as Native Reply.
3. Choose **Install Mod**, pick `LucisTogether-2.0.fmod`, and check that it appears under Active Mods.
4. In Steam, right-click the game and choose **Manage > Browse local files**. Copy `dinput8.dll` there, next to `ffxv_s.exe`.

> **If a `dinput8.dll` is already there, stop.** If it isn't from an older Lucis Together, it belongs to a different mod, and replacing it would break that mod.

Don't run the old `LucisTogether.exe`. The DLL replaces it.

### Start the game with your mods

Start the game through Flagrum, not from Steam. If **Launch Game** in Flagrum shows an API error, or the mod doesn't load, make a shortcut:

1. Open Flagrum. In Task Manager, right-click Flagrum and choose **Open file location**.
2. Right-click `Flagrum.exe` and create a shortcut on the desktop.
3. Right-click the shortcut and choose **Properties**. At the end of **Target**, after any closing quote, add a space and `--launch`:

   ```text
   "C:\Your folder\Flagrum.exe" --launch
   ```

4. Leave **Start in** as the folder that holds `Flagrum.exe`.
5. Close Flagrum. From now on, start the game with this shortcut.

## 3. Connect your PCs

**On the same home network** there is nothing to do.

**In different homes**, use a free private network app. Pick one. Don't open ports on your router.

<details>
<summary><b>ZeroTier</b></summary>

1. Both of you install it from [zerotier.com/download](https://www.zerotier.com/download/).
2. One of you signs in at [central.zerotier.com](https://central.zerotier.com), opens or creates a network, and sends its 16-character network ID to the other.
3. Both of you click the ZeroTier icon in the notification area, choose **Join New Network**, and paste the ID.
4. The network's owner opens the list of member devices on the website and authorizes both PCs.

ZeroTier's own [setup page](https://docs.zerotier.com/start/) has more detail.
</details>

<details>
<summary><b>Tailscale</b></summary>

1. Both of you install it from [tailscale.com](https://tailscale.com/download) and sign in, each with your own account.
2. The host opens the **Machines** page at [login.tailscale.com](https://login.tailscale.com), opens the "..." menu next to their PC, chooses **Share**, and copies the invite link.
3. The friend opens the link and accepts.

Tailscale's own [sharing page](https://tailscale.com/docs/features/sharing) has more detail.
</details>

The co-op menu has been seen to list a ZeroTier address. A full session over either app has not been tested yet.

## 4. Meet in the game

1. Both of you start the game and load your spare save. A small **F10 Play together** hint shows at the top right. In alpha 6 the co-op menu opens over the title screen instead. Close it with **F10** first.
2. Close any tutorial tips with **E** or a left click. Press it for a moment, because a very short tap can get lost. On a new save, a QUESTS screen opens by itself after about 10 seconds. Close it with **Esc**.
3. Stand at the same spot in both games. Inside Hammerhead is fine. Tell each other which landmark you are at.

There are enemies about 100 metres past the guard rail outside Hammerhead. Stay near the road to avoid them.

## 5. Host and join

![The co-op menu before a session, with Host a session, Join a friend, Invite, Your name, Network and Return to game](images/menu-start.png)

**The host**

1. Press **F10**. You can enter a name for your friend to see.
2. On the **Network** row, choose your network. At home, pick your Wi-Fi or Ethernet. Otherwise pick the one that names ZeroTier or Tailscale. Check it, because the first one listed may be wrong.
3. Choose **Host a session**.
4. Choose **Copy invite** and send the code to your friend in a private message.
5. If Windows asks about FFXV and the network, allow it.

> **Treat the invite like a password.** It holds your private network address and the key for this session. Don't post it, stream it or put it in a screenshot. Each new session makes a new one.

**The friend**

1. Copy the whole code, from `LT9` to `==`.
2. Press **F10** and choose **Join a friend**, which reads the code you copied.
3. Close the menu to return to the game. Your game switches to Gladiolus by itself, usually in less than a second.

**Check that it works.** Take turns walking a few steps. Each of you should see the other move, and the bar at the bottom right should show your friend's name and distance.

### Switch character

Press **F10** and pick a character in the row of four. You can take anyone your friend doesn't play, at any time outside battle. If you both want the same one, the host keeps it.

Switching needs all four characters in your party. The new character keeps their own weapon and moves.

## While you play

![The bar in the bottom right corner with a small dial, the friend's name and a distance of 2 metres](images/bar.png)

*The bar above your party's health. Up on the dial is the way your character faces, not the camera.*

- **You can split up.** Where your game has no ground loaded that far out, its AI takes over your friend's character until you meet again.
- **The game doesn't pause during a session.** You can open the main menu, map, Esc menu, quest list and tips while your friend plays on, but enemies can still hit you. Loading screens still stop your game, and your friend then reads that you are in a menu.
- **Fights are your own.** Movement stops being shared until the fight ends, and your friend sees no enemy. Your friend's character can be far behind by then. It links again once you are close.
- **Stay close where wild enemies roam.** If they attack one of you while you are far apart, that game pulls your friend's character into the fight, and it seems to jump. It goes back a few seconds after the fight. The next version has a fix: your friend's character is put back at once.
- **Avoid** cars, cutscenes, slopes and ledges.
- **Don't save.**
- If the connection drops for a moment, it comes back by itself.
- In battle, party members nobody plays act on their own in each game, so they can stand in different places on your two screens. Outside battle, alpha 9 keeps them in the same places.

## Stop and remove

**End a session:** choose **Leave session** in the co-op menu. From alpha 9 on, the other player then reads "Your friend left". If the friend left, they can join again with the same code, without restarting. If the host left, the host starts a new session and sends a new code. The friend keeps their character after leaving. Loading the save again may bring Noctis back. If not, restart the game.

**Stop playing:** close the game without saving. [Restore your backup](#1-back-up-your-saves) if you want to undo the autosaves.

**Remove the mod**

1. Close FFXV.
2. Delete `dinput8.dll` and every file starting with `LucisTogether` from the game folder.
3. In Flagrum, right-click the mod and disable or delete it.

Do this before you go back to your normal save.

## Settings

You don't need any settings to play. To change one, make a text file named `LucisTogether.ini` next to `dinput8.dll`, then restart the game:

```ini
[LucisTogether]
Jumps=0
Turns=0
```

| Setting | What it does |
| --- | --- |
| `Jumps=0` | Your friend's character stops copying jumps |
| `Turns=0` | Your friend's character stops copying turns on the spot |
| `Key=F11` | Changes the co-op menu key, F1 to F12 |
| `Controller=0` | Stops the co-op menu from using your controller |

You can also open the co-op menu with an Xbox-style controller by pressing both sticks in for half a second. The [DLL reference](../native/README.md#settings) lists the test settings.

## Troubleshooting

### The co-op menu doesn't open

- Click into the game, then press **F10**.
- Use windowed or borderless mode.
- Check that `dinput8.dll` is in the same folder as `ffxv_s.exe`.
- At the title screen the game may hold the mouse, so clicks don't register. Close the menu with **F10**, load your save and open it again.

### "This version of FFXV isn't supported"

Update the game in Steam, or right-click it and choose **Properties > Installed Files > Verify integrity of game files**.

### "Can't find the mod in this save"

The mod isn't loaded. Check that it is under Active Mods in Flagrum, and that you [started the game through Flagrum](#start-the-game-with-your-mods).

### "Waiting for your friend" or "Contacting the host" stays

Your PCs can't reach each other.

1. Check that the host picked the right network, then host again and send the new code.
2. With ZeroTier or Tailscale, check that both PCs are online and authorized there.
3. On the host's PC, open **Windows Security > Firewall & network protection > Allow an app through firewall**, and allow FFXV (`ffxv_s.exe`) on **Private** networks.
4. If that doesn't help and you use ZeroTier or Tailscale, also tick **Public**. Windows may treat those networks as public. Untick it when you finish.

The host uses UDP port 41771.

### "Exploring apart"

Your friend is farther away than your game loads the ground. Walk towards each other. The dial in the bar shows the direction. If the distance is huge, your saves are in different places.

### "Waiting for the game"

A loading screen or another window is open, or a story scene is playing. Wait, or close it. If nothing is open, load the save again.

### Your character doesn't move after joining or switching

Keep holding a direction for a few seconds. The mod then takes the character again. If that doesn't help, load the save again, walk out of Hammerhead as Noctis, cross the road, and join there.

### Your character doesn't jump

This is a known limit. Hold the jump key for a moment instead of tapping it, because a very short tap does nothing even for Noctis. If the character still doesn't jump, play Noctis.

### The menu shows your friend's character as "Free"

This happens in alpha 6 while the signal is gone, and in the first seconds of a session. Don't take that character. Your friend still plays them.

### "The old overlay is running"

Close `LucisTogether.exe` and restart the game.

### Jumps or turns look wrong

Turn them off under [Settings](#settings), and please report what you saw.

### Your antivirus reports a file

Stop. Don't turn protection off, and don't restore the file. [Report](https://github.com/Heartlessnobody/Lucis-Together/issues) the name it shows and which file it was.

### Something else

[Open an issue](https://github.com/Heartlessnobody/Lucis-Together/issues). Attach `LucisTogether.log` from **both** game folders. If you restarted the game since, the last session is in `LucisTogether-previous.log`. The logs hold positions and timings, not the invite code.

# User guide

This guide takes two players from nothing installed to walking around together.

**Contents:** [Before you start](#before-you-start) · [Back up](#1-back-up-your-saves) · [Install](#2-install) · [Connect your PCs](#3-connect-your-pcs) · [Meet outside Hammerhead](#4-meet-outside-hammerhead) · [Host and join](#5-host-and-join) · [While you play](#while-you-play) · [Stop and remove](#stop-and-remove) · [Settings](#settings) · [Troubleshooting](#troubleshooting)

## Before you start

**There is no public download yet.** Use this guide if someone from the project gave you a test ZIP, or if you [built the files yourself](development.md).

The mod has been tested in the real game on one PC with a scripted second player. If you play on two real PCs, you are among the first to try it.

**You both need**

- Final Fantasy XV Windows Edition on Steam, build 6575095. The mod turns itself off on other versions.
- [Flagrum](https://github.com/Kizari/Flagrum/releases) 1.6.5, the FFXV mod manager.
- The same two mod files: `LucisTogether-1.9.1.fmod` and `dinput8.dll`.
- A spare save on foot, outside battle, that starts as Noctis with Gladiolus in the party. Both saves should be in the same place.
- Windowed or borderless display mode. Fullscreen can hide the co-op menu. Only windowed mode has been tested.

**Know the limits**

- The host is always Noctis. The friend who joins is always Gladiolus.
- Gladiolus can't attack or jump yet, so stay away from enemies.
- Fights, enemies, quests, items and saves are not shared.
- Stay within about 12 units of each other. The newer menu shows units as metres.

### Which build do you have?

Two versions of the co-op menu exist. The key that opens it tells you which one you have.

| | Alpha 4 test ZIP | Newer build from this repository |
| --- | --- | --- |
| Key for the co-op menu | **F8** | **F10** |
| Close the menu | Hide or Return to game | Return to game or Resume |
| Host | Host / Noctis | Host a session |
| Join | Join / Gladio | Join a friend |
| Connected | "Movement linked", top left | "Together with" and a name, bottom right |
| End the session | Disconnect | Leave session |

The steps below give both names where they differ.

## 1. Back up your saves

**Do this before every session, on both PCs.** The game writes autosaves when you load a save, and deletes its oldest ones, even if you never save.

1. Close FFXV.
2. Open **Documents > My Games** and copy the whole `FINAL FANTASY XV` folder to your desktop.

To restore it later, close FFXV, rename the `FINAL FANTASY XV` folder in My Games to `OLD`, and copy your backup into its place. If Steam asks which saves to keep, choose the ones on this PC.

## 2. Install

Do this on both PCs.

1. Close FFXV.
2. In Flagrum, delete any other version of Lucis Together. Right-click its card to find Delete. Flagrum refuses two versions at once. Also disable older co-op test mods, such as Native Reply.
3. Choose **Install Mod**, pick `LucisTogether-1.9.1.fmod`, and check that it appears under Active Mods.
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

## 4. Meet outside Hammerhead

**Don't join inside Hammerhead.** If the friend becomes Gladiolus there, he freezes just past the road, and they have to load the save again.

1. Both of you start the game. The co-op menu may open by itself. Close it with F8 or F10, then load your spare save.
2. If a notice starting with "(Debug) Lucis Together 1.9.1" appears, close it.
3. Both walk out of Hammerhead as Noctis, and cross the road and the guard rail.
4. Wait about 10 seconds. On a new save, a QUESTS screen opens by itself. Close it with **Esc**.
5. Close any tutorial tips with **E**.
6. Stand at the same spot in both games, and **stay near the road**. There are enemies about 100 units past the guard rail. If a fight starts, run back towards Hammerhead.

This avoided the freeze in one test. In that test Gladiolus could also go back into Hammerhead and out again. Other outposts and later saves have not been tried.

## 5. Host and join

![The co-op menu before a session, with Host a session, Join a friend, Invite, Your name, Network and Return to game](images/menu-start.png)

*The newer menu. In the alpha 4 ZIP the same choices are laid out differently.*

**The host**

1. Press the co-op menu key, **F8** or **F10**.
2. Choose your network. At home, pick your Wi-Fi or Ethernet. Otherwise pick the one that names ZeroTier or Tailscale. Check it, because the first one listed may be wrong.
3. Choose **Host / Noctis** or **Host a session**.
4. Choose **Copy invite** and send the code to your friend in a private message.
5. If Windows asks about FFXV and the network, allow it.

> **Treat the invite like a password.** It holds your private network address and the key for this session. Don't post it, stream it or put it in a screenshot. Each new session makes a new one.

**The friend**

1. Copy the whole code, from `LT9` to `==`.
2. Press **F8** or **F10**.
3. In the alpha 4 ZIP, paste the code and choose **Join / Gladio**. In a newer build, choose **Join a friend**, which reads the code you copied.
4. If the menu is still open, close it to return to the game.
5. A notice "(Debug) LT A - requesting native change" is normal. The game waits until you close it with **E**.
6. You become Gladiolus. This can take about 20 seconds.

**Check that it works.** Take turns walking a few steps. Each of you should see the other move, and the screen should say **Movement linked** or **Together with** and a name.

## While you play

![The bar in the bottom right corner with a small dial, the friend's name and a distance of 2 metres](images/bar.png)

*The bar in a newer build. Up on the dial is the way your character faces, not the camera.*

- **Stay close.** If you get too far apart, the game's AI takes over your friend's character until you meet again.
- **Close menus, maps and tips quickly.** They stop your game's script, so your friend sees you stand still. It carries on by itself afterwards.
- **Avoid fights.** Movement stops being shared until the fight ends, and your friend's character can be far behind by then. It links again once you are close.
- **Avoid** cars, cutscenes, slopes and ledges.
- **Don't save.**
- If the connection drops for a moment, it comes back by itself.
- As Gladiolus, the game still shows Noctis's health and weapon.

## Stop and remove

**End a session:** choose **Disconnect** or **Leave session** in the co-op menu. To play again, the host starts a new session and sends a new code. The friend stays Gladiolus after leaving, and can join again. Loading the save again may bring Noctis back. If not, restart the game. To host, the friend needs to restart the game first.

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

| Setting | What it does | In the alpha 4 ZIP |
| --- | --- | --- |
| `Jumps=0` | Your friend's character stops copying jumps | Yes |
| `Turns=0` | Your friend's character stops copying turns on the spot | Yes |
| `Key=F11` | Changes the co-op menu key, F1 to F12 | No |
| `Controller=0` | Stops the co-op menu from using your controller | No |

In newer builds you can also open the co-op menu with an Xbox-style controller by pressing both sticks in for half a second. The [DLL reference](../native/README.md#settings) lists the test settings.

## Troubleshooting

### The co-op menu doesn't open

- Click into the game, then press **F8** or **F10**.
- Use windowed or borderless mode.
- Check that `dinput8.dll` is in the same folder as `ffxv_s.exe`.
- At the title screen the game may hold the mouse, so clicks don't register. Close the menu with its key, load your save and open it again.

### "Unsupported game build" or "This version of FFXV isn't supported"

Update the game in Steam, or right-click it and choose **Properties > Installed Files > Verify integrity of game files**.

### "No script data" or "Can't find the mod in this save"

The mod isn't loaded. Check that it is under Active Mods in Flagrum, and that you [started the game through Flagrum](#start-the-game-with-your-mods).

### "Waiting for player packets", "Waiting for your friend" or "Contacting the host" stays

Your PCs can't reach each other.

1. Check that the host picked the right network, then host again and send the new code.
2. With ZeroTier or Tailscale, check that both PCs are online and authorized there.
3. On the host's PC, open **Windows Security > Firewall & network protection > Allow an app through firewall**, and allow FFXV (`ffxv_s.exe`) on **Private** networks.
4. If that doesn't help and you use ZeroTier or Tailscale, also tick **Public**. Windows may treat those networks as public. Untick it when you finish.

The host uses UDP port 41771.

### "Move closer" or "Exploring apart"

You are too far apart, or at different heights. Walk towards each other. If the distance is huge, your saves are in different places.

### "Game updates stopped" or "Waiting for the game"

A menu, tip, quest screen or loading screen is open. Close it. If nothing is open, load the save again.

### Gladiolus is frozen

Load the save again, then [join outside Hammerhead](#4-meet-outside-hammerhead). You may need to restart the game.

### Gladiolus doesn't attack or jump

This is a known limit of this version. Walk away from the enemy, or let the host fight in their own game.

### "The old overlay is running"

Close `LucisTogether.exe` and restart the game.

### Jumps or turns look wrong

Turn them off under [Settings](#settings), and please report what you saw.

### Your antivirus reports a file

Stop. Don't turn protection off, and don't restore the file. [Report](https://github.com/Heartlessnobody/Lucis-Together/issues) the name it shows and which file it was.

### Something else

[Open an issue](https://github.com/Heartlessnobody/Lucis-Together/issues). Attach `LucisTogether.log` from **both** game folders. If you restarted the game since, the last session is in `LucisTogether-previous.log`. The logs hold positions and timings, not the invite code.

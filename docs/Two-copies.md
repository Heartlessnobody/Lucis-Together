# Two copies of FFXV on one PC

> **Status, 31 December 2026: stopped.** Josh reports that FFXV keeps running without focus, but Steam does not allow two copies of the same game to run. Scripts for tests 1 to 3 were not run on the real game. The rest of this page is kept for reference. The simulated two-game test in `tests/TwoCopies` still works and needs no game.

For testing the mod without a second PC. **No part of this has been tried with the real game yet.** The scripts and the overlay's same-PC mode are tested against two simulated games only (`tests/TwoCopies`).

## Recommended route

Use one Windows user, one Steam account and one installed game folder. Start the second copy through a second Flagrum profile that reaches the same folder by another path. Link the two overlays over 127.0.0.1.

Two unknowns decide whether this works. Test them in this order, because each one can end the attempt cheaply.

| Test | Question | Script |
| --- | --- | --- |
| 1 | Does the game keep updating while another window has focus? | `CheckBackground.ps1` |
| 2 | Do the game and Steam allow a second process? | `CheckSecondCopy.ps1` |
| 3 | Do two modded copies link? | `LinkCopies.ps1` |

Only one window can have focus, so if the game pauses in the background the two copies can never be live together. The link drops after 400 ms without a pose.

## What is known

| Topic | Finding | Source |
| --- | --- | --- |
| Second process, Flagrum | Flagrum refuses to launch while a game process from the current profile's folder is running. A profile with a different path is not matched. | Flagrum 1.7 source, `ProfileService.IsGameRunning`. The installed version is 1.6.5. |
| Second process, game | Unknown. No reliable report found. | Test 2 |
| Saves | `Documents\My Games\FINAL FANTASY XV\Steam\<id>\savestorage`. Copies under one Windows user and Steam account share it. | Player guides and this PC's backup |
| Graphics settings | `GraphicsConfig.ini` in the same folder, also shared. It is read at launch. | Same |
| Mods | Installed into the game's `datas\patch`, so both copies load the same mod. That is what we want: one mod holds both roles. | Flagrum source |
| Network | The host binds 127.0.0.1:41771. The joiner uses a temporary port. No port change is needed. | `PartyLink.cs` |
| Input | The keyboard goes to the focused window. Whether an unfocused copy also reads a gamepad is unknown. | |
| Pausing without focus | Unknown. Earlier notes only say to keep the game focused. | Test 1 |

## What changed in the mod

The Flagrum mod is unchanged. The overlay refused to start with two games running, allowed one overlay per PC and hid 127.0.0.1. New options cover this, and starting it with no options behaves as before.

    LucisTogether.exe --local --pid N [--role host|join --invite FILE] [--keep-active]

- `--local --pid N` attaches to one game process, offers 127.0.0.1, keeps its status panel visible without focus and logs to its own `Copy-N` folder.
- `--role` with `--invite` starts without clicks. The host writes the invite file and the joiner waits for it.
- `--keep-active` is experimental. It tells an unfocused game window that it is active. It only helps if the game trusts window messages.

## Before starting

1. Check that the 1.9.1 mod, not an LT test build, is enabled in Flagrum. Close the game. Run `LowGraphics.ps1`. It copies the save folder, then sets 1280x720 windowed at 30 FPS and half render resolution. `-Restore` undoes the settings. The lowest valid value of some settings is a guess. If the game rejects the file, restore it.
2. Copy the game's `datas\patch` folder somewhere safe.
3. Turn off autosave in the game's options. Do not save in either copy, because they share one save folder.
4. Build the overlay from this branch with `BuildUI.ps1`. The released 1.9.1 executable does not have these options.

## Test 1, one copy

Launch with the Flagrum command from test 3, load free roam on open level ground, then run:

    ./tools/two-copies/CheckBackground.ps1 -App <LucisTogether.exe>

If it says PAUSES, run it again with `-KeepActive`. If it still pauses, stop: this route cannot work.

## Test 2, a second plain copy

Leave the first copy running:

    ./tools/two-copies/CheckSecondCopy.ps1 -GameExe <ffxv_s.exe> -FlagrumDir <Flagrum folder>

If the second copy is refused, stop. Do not patch the game or replace Steam files to get past it. Watch memory during this test: the game's own minimum is 8 GB, so 16 GB may be tight for two.

## Test 3, two modded copies

1. Make another path to the game folder. It uses no disk space and removing it leaves the game alone:

       New-Item -ItemType Junction -Path E:\LucisSecond -Target <game folder>

   To remove it later, use `cmd /c rmdir E:\LucisSecond`. Do not delete it recursively.
2. In Flagrum, add a second FFXV profile whose game path is `E:\LucisSecond\ffxv_s.exe`. **Do not enable, disable, install or reset mods in this profile.** It writes to the same patch folder as the first.
3. With the first profile selected in Flagrum, start copy one with the command below. Switch Flagrum to the second profile, close Flagrum, and run the same command for copy two. Load the same spare save in both.

       Start-Process <Flagrum folder>\Flagrum.exe -ArgumentList '--launch' -WorkingDirectory <Flagrum folder>

   The working folder matters. On the test PC, Flagrum's own launch button gives a Steam API error and loads no mods, while a shortcut with this command and folder works. The likely reason is that the folder holds `steam_appid.txt`, which the game inherits.
4. Run `LinkCopies.ps1 -App <LucisTogether.exe>`, adding `-KeepActive` if test 1 needed it. The older copy hosts as Noctis. The newer one becomes Gladio.
5. Walk in one window, then the other. Each companion should follow the other window's player.

Afterwards, close both copies without saving, delete the second profile and junction, and run `LowGraphics.ps1 -Restore`.

## Other routes

| Route | Extra licence or account | Assessment |
| --- | --- | --- |
| Second Windows user on the same PC | Second Steam account and second copy of the game | Separates saves. Players report that Steam closes the first client when a second user signs in, and Windows shows one desktop at a time. Not recommended. |
| Virtual machine with a shared GPU | Second Steam account and second copy. Hyper-V also needs Windows Pro. | Separates saves, focus and input. Needs another full install and much more memory. The game uses Denuvo, which would treat it as another PC. Best fallback if two real copies are essential. |
| Nucleus Co-op or similar | | Not used. It often replaces Steam files with an emulator to run several copies, which would bypass licensing. |
| Recorded or simulated second player | None | Works with one copy. Covers network and movement but not the second game's behaviour. |

Steam Families does not lend one copy to two people at once. Steam's subscriber agreement does not directly address one owner running two processes on one PC, so treat test 2's answer as what Steam technically allows, not as Valve's approval.

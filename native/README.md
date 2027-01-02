# Lucis Together in-game DLL (2.0 alpha)

`dinput8.dll` replaces the separate `LucisTogether.exe`. FFXV loads it from the game folder, and it talks to the Flagrum mod from inside the game process. It works with the 1.9.1 mod, and with mod 2.0 either player can control any of the four characters.

Tested in the real game (Steam build 6575095) with a scripted second player on the same PC: hosting, joining, joining again, the lobby, walking, turning and jumping, and with mod 2.0 changing character in a session, walking 250 units out of Hammerhead as Gladiolus and finishing a fight as him. With mod 2.0 and no second player, all four characters could be played, all 12 companion pairs followed commands, and a companion walked and was placed up to 100 units away. Alpha 10 also passed on two real PCs. Still open: characters other than Noctis may not jump.

## Install and remove

1. Close FFXV. Enable the 1.9.1 mod or mod 2.0 in Flagrum, not both. Do not run `LucisTogether.exe`.
2. Copy `dinput8.dll` into the folder that holds `ffxv_s.exe`. If another `dinput8.dll` is already there, stop: it belongs to a different mod.
3. Launch the game as usual, in windowed or borderless mode, and load a spare save with Noctis and Gladio. A hint at the top right names the key for the co-op menu. **F10** or the tray icon opens it.
4. Enter your name if you like. One player chooses **Host a session**, then **Copy invite**, and sends it privately. The other copies it and chooses **Join a friend**. If Windows Firewall asks about FFXV on the host, allow it on private networks only.

To remove it, close the game and delete `dinput8.dll` and the `LucisTogether*` files beside it. The file has that name because Windows looks in the game folder first when FFXV asks for DirectInput. The DLL passes the game's request on to Windows' own copy.

**Leave session** ends the session. With the 1.9.1 mod, Gladio stays controlled until the game restarts, so that player can only rejoin, not host.

## Co-op menu and in-game bar

- They are drawn to look like FFXV's own menus, at the same places and sizes, and scale with the game's height. The code draws every shape itself. The font is Outfit, under the [SIL Open Font License](assets/Outfit-OFL.txt), built into the DLL. No game art or fonts are included.
- The menu works with the mouse, the arrow keys, Tab and Enter, or an Xbox-style (XInput) controller. Press both sticks in for half a second to open or close it. The game is not blocked from seeing the same buttons. `Controller=0` turns this off.
- It shows each step of connecting and says what to do when one fails.
- While you play, a bar above the party's health bars at the bottom right shows your friend's name, distance, direction and signal. A line above it appears when something changes. Up on its dial is the way your character faces, not the camera.
- The game's main menu, map and loading screens stop the script. The DLL then keeps sending the player's last position, so the link stays up, the companion stands still and the friend reads "is in a menu". Versions without this just see the player stand still.
- Names travel in a second signed message about once a second. 1.9.1 and older DLLs ignore it, and then the lobby says "Your friend".
- The lobby reads the clipboard only when you choose **Join a friend** with the Invite row empty. **Leave session** asks before it ends.

## Swapping characters (mod 2.0)

- The lobby's party row shows who plays whom. Your friend keeps their character there while the signal is gone. Choose a free character to take them, at any time outside battle. Changing character in the game's own menu works too.
- The host starts as whoever the save has, and the joiner as Gladiolus. `Character=` in the ini picks another one.
- Two players never keep the same character. If both want one, the joiner gives way. If you take your friend's character in the game's menu, you are switched back.
- The companion that stands in for your friend is always the character your friend plays, so that character must be in your party too.
- Party members nobody plays stay with each PC's own game AI. They can stand in different places on the two screens.
- The desktop overlay needs the 1.9.1 mod. A player with the DLL and the 1.9.1 mod can link with one on 2.0, but cannot swap.

The mod reports the party, the player and the companion in a status vector (tag 6817421), and the companion's rotation in another (tag 6917421). Six groups of inbox commands, each plus the game's player number, ask for a character (999900), change to one directly (999905), pick the companion (999910), send the game's own switch event (999915), make the full change (999920) or the party change (999930, feature bit 128). FFXV ignored the first in every live test, so the DLL uses it only with an older 2.0 script. "Changing character" below gives the order it tries them in.

Feature bit 4096 says that the script reports where all four party members stand, and takes orders for the two nobody plays (`src/Members.ps1`, which lists the tags and orders). It is a loop of its own, so its phase need not match the main one. The host's game should get no such orders: its AI decides, and the friend's game follows. Leave a member's order idle for one update and the game's AI has that member again, where it stands. The AI hold lasts about 42 s, as for the companion, so skip one order now and then. Passed on two real PCs in alpha 9.

## Playing in the host's story

Three live runs on one PC, with the player's own newest save in place of the host's. With alpha 8 FFXV loaded it from the co-op folder, saved a new one there and loaded that too. None of the player's 32 own files changed. Not run yet: two PCs, and a save from another Steam account. It also works between two copies of the stand-in game, see `story` in `tests/run.py`.

- A player who joins at the main menu asks for the host's story. The host is asked first, and nothing is sent before the host chooses **Send a copy**.
- The host's newest save file is copied over the session's connection. Each packet is signed with the invite's key, and the whole file is checked by its SHA-256. It is not encrypted, so use a home network or a VPN such as Tailscale, which encrypts.
- The joiner then agrees to a restart. The DLL writes a one-time request in `%USERPROFILE%\LucisTogether`, asks FFXV to close as its window's X would, and starts Flagrum as usual once it has ended. If FFXV is still open after 12 seconds, the DLL ends it, but only when its save files have been still for 3 seconds. FFXV imports `DINPUT8.dll`, so the new process runs this DLL before the game's own code. It deletes the request and sets `USERPROFILE` to that folder, in this process only. FFXV looks for its saves below it and finds only the host's. The player's settings and keys are copied there once. No function is hooked, no code is changed, and Flagrum keeps its own settings.
- The save goes into the slot folder it came from on the host's PC (the offer carries the number), and the joiner's own `universal_data.save` is copied beside it. In the first live run the save lay in `slot0` although it came from `slot2`, and there was no `universal_data.save`. FFXV listed it in row 3 and then said "Could not load saved game". Co-op saves from an earlier time move to `earlier-co-op-saves`.
- The request is void after one start or five minutes. Any other start opens the player's own saves.
- Before the game's code runs, the DLL opens every file FFXV keeps for the player: saves, system data, settings, photos, and the copies in Steam's `userdata\<user>\637650\remote`. It opens them so that Windows refuses any change to them, by any program, until FFXV ends. If one can't be held, nothing is redirected and FFXV starts as usual.
- Those files are compared by SHA-256 with a list made just before the restart, and are backed up in the `LucisTogether` folder before each restart. System data and the photo list may differ, because FFXV can write them as it closes. A difference in a save is reported as a fault. A new file beside them can't be prevented, but is reported.
- Steam Cloud must be off for FFXV on the joiner's PC. The DLL reads that setting through Steam's public interface, refuses while it is on, and never changes it. Not known yet: whether FFXV still reads Steam's copies with Steam Cloud off. If it does, the player's own saves could show in the Load list. They can't be changed even then.
- **Newest save** in the menu asks the host again later, without another restart. The joiner then loads the newest one in the list.
- The save file itself is never opened or decoded. Whether FFXV accepts one from another Steam account is not proven here. Players report that a [Microsoft Store save loads on Steam](https://steamcommunity.com/app/637650/discussions/0/2837788120353863549/). If it is refused, this does not work around it.
- Steam achievements earned while playing the host's story count for the joiner. They are not part of a save.

`Mode=story` tests this on one PC with the player's own newest save. It also tries command 999928 (feature bit 16384), which asks FFXV for an ordinary save at that moment, set up as when the player goes to the training arena. The aim is that the host can share the game as it is, not as it was last saved. It has not run in the real game, so nothing else uses it yet: a save there goes to the co-op folder only.

## Inside the game's own menus (needs the co-op menu mod)

A second Flagrum mod changes the scripts of the main menu, map, quest list, map photos and Esc menu. With it:

- A **Co-op** entry appears under the last entry of the main menu and the Esc menu while their first page shows. Press **F10** to open it. The game's own cursor cannot reach it, because the DLL draws it over the menu, and the game holds the mouse in the middle of its main menu.
- The main menu, map, Esc menu and quest list keep the game running while a session is open, and lock the player's controls so menu keys don't move the character. This passed in the live game. Enemies can hit a player who is in a menu or reading a tip. After the session they pause the game again.
- Dialog windows keep it running too, and so do small tip boxes, even without this mod. Tips passed in the live game. Dialogs passed only in tests, because none came up there.

The scripts write a tagged vector while a menu or dialog is open and only read a second one that says whether a session runs. `src/menus.h` finds both with the same kind of scan as below. It scans up to six times in the first five minutes, again when a session starts, and stops once it has seen a menu open. The only thing it writes there is the x of the second vector: 1 during a session, otherwise 0. `Menus=0` turns all of this off, tips included.

Tips and dialogs are paused by the game's program. It counts who holds the pause, and sets one byte when the count leaves 0. Once a frame it copies that byte to the one that stops the world and every field script, so no script can undo it. In a session, when a tip or dialog opens and the world ran until then, the DLL clears that byte, once. One that was already open is let go when the session starts. It leaves the count alone, so the game's own step at closing still fits. It finds the byte and the tip box through fixed places in the program and checks the objects' function tables first, so in another build of the game it does nothing. Until the tip or dialog closes, a further pause doesn't stop the game either.

## How it reaches the script

The desktop overlay already proved, in game, that the 1.9.1 graph's tagged vectors can be found in memory, read, and answered through the one-shot inbox. The DLL does the same from inside, so no named-variable (`LabeledVariableManager`) binding, engine hook or Drautos change is needed.

- It looks only in private read/write memory, skips thread stacks, and ignores compiled templates because their phase never changes.
- The only thing it writes here is the inbox vector, with a 16-byte compare-and-swap that fails if the game touched the slot first. An unaligned slot falls back to check-then-write.
- Memory the game frees mid-read is reported as a miss instead of crashing.
- It opens no process handles, hooks no functions and patches no code.
- F10 and F9 are normal Windows hotkeys, registered only while the game is in front. The DLL reads no other keys outside its own lobby. It reads the controller while the game is in front.
- It speaks LT19, so a DLL player and an overlay player can link. Movement and connection rules match `src/PartyLink.cs`, including the fixes from pull request 1.

## Time of day

The guest's clock follows the host's. The one-PC check passes in the real game: the time is set forward, back and past midnight, and the clock stops, rushes and returns to normal speed (32.1 game seconds a second). The sky matched. On two PCs, a guest who was two hours behind was set to the host's time at once and then stayed 3 to 8 game seconds behind. After a 20-second menu on the host it stayed 55 game seconds ahead, because its clock was let go too early. That is fixed, and the fix held on two PCs with alpha 10. In a shared fight there, the host's clock lost about 45 game seconds while its script kept its pace, and the guest stayed 40 ahead, even after rejoining. Gaps over 20 game seconds are now closed, at twice the normal speed instead of four times when behind. That change is only tested outside the game.

The script reads the hour and the day from `SequenceVariableWorldTimer`. It sets the time by writing a fraction of a day to that node's `setting_` pin, as the game's online mode does before camp. With `passingDay_` on, a time earlier than now means the next day. With it off, the day stays the same, so the clock can go back. `SequenceActionSetWorldTimerSpeed` runs the clock at a given speed through `start_`. 32 game seconds a second is normal. Its `stop_` input holds the clock until the next `start_`. `days_` is a kind of number that `IntToFloat` turns into 0, so the script reads it through an int variable, as the game does.

The host sends its clock in a signed message (`LTW1`, 84 bytes, 10 per second). The rules for the guest are in `src/clock.h`, and the script half is `src/Clock.ps1`. The day number is only logged. It changes on the guest when the host's time is past midnight, so it stays equal after the same save. `Mode=clock` checks each of these steps on one PC.

## Shared fight

This needs the 2.0 mod on both PCs. **F9**, on either side, puts the same enemy in both games. F9 again calls it off. Both players must be linked, outside battle and within 40 units of each other.

Each game runs its own copy of the enemy, so animations and hits stay local. Health is shared: each side sends the running total of damage dealt in its own game, and the enemy's health is its maximum minus both totals. A lost, repeated or late packet does no harm. The game's own AI fights for the friend's character, which is brought back in one jump when it strays more than 10 units from where the friend stands. 

The guest's enemy goes for the same party member as the host's, so both walk and attack alike. When the two are more than 1 unit apart, the guest's is moved to the host's in small steps. In two linked stand-in games with enemies that behave differently they stay about half a unit apart. Attacks do not start at exactly the same moment yet. The script can read the enemy's last motion and play one by its number, and `Mode=fight` measures whether that works as a way to start them together.

Three builds after that never linked in the game. `src/Combat.ps1` had reused the name `$facing` from `src/Graph.ps1`, so the movement loop wrote the companion's rotation to a node that keeps no value, and the DLL waited for it. The build now stops when that happens, the simulator rejects such a write, and the DLL logs which values change when it cannot link.

The state travels in a second signed message (`LTC2`, 124 bytes, 10 per second) on the same socket and key. Players without it reject and ignore it. The script half is `src/Combat.ps1`. The rules are in `src/fight.h`.

The script starts the battle by filling the encounter gauge. It also makes a battle area with a 40 unit radius around the enemy and keeps trying to add the enemy to it. The log says how that went once the enemy is gone. The game does not end a forced battle, so the DLL asks the script to end it when the enemy is gone. In battle a companion's own AI overrides small moves, which is why it is placed instead of walked. An enemy recovers health slowly by itself, so the last hit is sent with twice its maximum health.

Three live tests on one PC as Noctis passed every step up to then: the enemy appears, takes hits, follows a friend's damage, joins the battle area and can be defeated, the whole party fights, a companion can be placed during battle, and battle mode ends afterwards. But the enemy only walked up to the player and never attacked.

The likely reason was how it was made. The game's own scripts make fight enemies with `SequenceActionSCActorCreate`, which gives them a team and a battle role. The mod now uses that, and the plain `SequenceActionActorCreate` only if it fails.

In the next live test (one PC, alpha 6 base) the enemy attacked: six hits of 56 to 63 health on Noctis. The first came late, after the DLL had pointed the enemy at the player. Moving it in small steps worked. Telling it to go for Gladiolus did not: it kept Noctis for 5 seconds. The script now lets go of the old target first, which has not run in the game yet. If the guest's enemy still keeps its own target, the steps alone keep the copies together. A tip that pauses the game also cost up to a minute, because the DLL searched all memory again. It now watches the known values and goes on when they change. That fix has now run in the game with two PCs.

On two real PCs (alpha 7 base) one shared enemy worked: it appeared at the same spot within about a second, the two copies stayed 0.5 units apart in the middle and 2.8 at most, health matched, both copies went for Noctis for most of the fight, it fell on both PCs within about 2 seconds and battle mode ended on both. A paused PC falls behind until its tip or menu is closed. In the second fight one PC was paused for 40 seconds, the copies drifted 5.1 apart and its enemy stayed at full health, and the fight was called off before it could catch up. A friend's health, the attack moments and rewards are not shared, and party members nobody plays fight separately on each PC.

Ordinary enemies are shared by `src/herd.h`, and the host decides. The host gives each of its enemies a key, and the guest pairs its own with them: the same kind, the nearest first. Both then count damage as above and the guest's enemy is moved to where the host's is. An enemy the guest lacks is made there after a short wait, in case the game brings its own. An enemy the host lacks is taken away when it is close to one the host does have. If the guest is not in a battle, a battle area is put around a copy that is near. Without the host, the copies go. The list, up to eight enemies, travels in a third signed message (`LTC3`, 292 bytes). This passes in the simulator and between two stand-in games.

In the first test on two real PCs (1 January, alpha 9 base) ten enemies were shared and none refused. Health, damage and deaths matched, and battles ended. Three things went wrong. Running enemies were up to 12 units apart, because the correction was slower than they run. A battle stopped and began again about 4 seconds later when the enemy that held the battle area died. When the guest left in the middle of a fight, its copies and the battle stayed. All three are changed since then and pass between two stand-in games: the guest now aims at where the host's enemy will be, the area passes to the next enemy at once, and the DLL keeps running after the guest leaves until the copies and the battle are gone. In the second test (2 January) all three worked there. Nine enemies were shared and none refused, the guest's copies were 0.8 units from the host's in the middle and 5.8 at most, one battle lasted through three Sabertusks, and everything was gone 2.4 seconds after the guest left. One fault was left: after the last enemy fell, battle mode sometimes stayed on for 24 to 31 seconds on both PCs, because the DLL waited until the game had cleared the body away. It no longer waits for that. This last change passes between two stand-in games and has not run on two real PCs yet.

`src/World.ps1` gives up to eight ordinary enemies a place each, where the DLL can read, move, hurt or remove them. It can also create an enemy by its character number, using the files listed in `src/enemies.csv`. `Mode=world` rehearses the guest's side on one PC: the DLL plays a host with a Sabertusk and a small Garula, which the game has to make, move, fight and take away. Each step ends with a `WORLD ... PASS` or `FAIL` line in the log. On one real PC, moving, hurting, creating a Sabertusk and a small Garula, and removing both a created and an ordinary enemy passed. The rehearsal passed every step there too: each enemy was made in about a second, the Sabertusk stayed 1.1 units from the made-up host's on average, battle mode came on by itself, it attacked the party, and both went when the host's did. The game listed no enemies outside battle. Nobody has seen the created Garula up close yet, as the camera faced away.

The co-op menu has a Debug page for testing (`src/debug.h`). It can spawn one of 26 kinds of enemy in front of the player, up to eight at a time, beat or remove all of them, and end a battle. It also lists every enemy with its health and distance. It works alone, without a session. During a session only the host can use it, and the friend's game makes the same enemies. The page works in the real game on one PC. Sabertusk, Small Garula, Magitek Swordsman, Goblin, Flan, Anak Stag, Gigantuar, Iron Giant and Behemoth all appeared and fought there. The other 17 kinds have not been tried. Healing the party is not possible from here yet.

## Routes compared

| Route | Evidence | Verdict |
| --- | --- | --- |
| Tagged vectors, in process | 1.9.1 uses the same vectors live from outside | Built here |
| Named values via `LabeledVariableManager` | LT24 shows scripts share them; no address or layout known for the retail exe | Needs reverse engineering, gains nothing yet |
| Extending Drautos | GPLv3; fixed hooks, no per-mod callback | Not needed. It and this DLL load independently |
| Finding actors directly | FFXV Native Environment Editor finds a player position by code signature; FFXVLocalCoop has actor offsets for the debug exe only | Useful later for attacks and enemies |

Loading as `dinput8.dll` follows FFXV Native Environment Editor, which documents that name for the retail game. No code from it, FFXVLocalCoop or Drautos is used.

## Changing character

Mod 2.0 has four ways to change character. The DLL tries them in this order and moves on if the game ignores a change or puts the old character back. The log names the way of every change.

1. **Party change.** A new party with the character in the first place, then `ChangePlayer`. FFXV's multiplayer mode plays Gladiolus this way (`level/dlc/multi/template/change_player_character`), but with him alone. The mod names all four, so it needs all four present, or the DLL goes straight to the direct change. In a live test Ignis and Gladiolus took 0.3 s and stayed, and Gladiolus walked out of Hammerhead and fought with his own greatsword, with all four still in the party. He did not visibly jump. In the check of alpha 6 it also worked while hosting (Ignis and back to Noctis, who jumped afterwards) and joining (Gladiolus, from inside Hammerhead to about 250 units out, still controlled after a fight). It changes the party itself, so use a spare save and do not save.
2. **Direct change.** Only hands over control, as 1.9.1 does. It took 0.2 s and stayed in every live test, but this character cannot jump or attack, and stopped answering outside Hammerhead when changed inside it. If a direction is held for 1.5 seconds and the character does not move, the DLL takes the same character again.
3. **Game switch.** The script event `WS_BUDDY_CHANGE_PLAYER`, which one of the game's quests uses. The game accepts it and puts Noctis back 1.4 s later, even with the game's own player changes locked. Seen twice.
4. **Full change.** The direct change, then the same event. It did nothing in the same two tests.

The mod leaves the game's own on/off setting for character changes alone. FFXV's story scripts turn it off for parts of most chapters. Alpha 6 and earlier turned it on whenever the player went back to Noctis, and off for everyone else, which did not stop the game switch from being undone.

If the game undoes three changes in a row, the DLL gives up and says so. `Way=` in the settings (or `LiveTest.ps1 -Way party`) allows only one way, for tests.

### The health panel

After a character change, FFXV's health panel and weapon display can keep the old character. Both come right after the next battle or pause: opening and closing the main menu is enough. It happens on every PC and with every character.

**Tried, and not enough:** `drawMenu_` on in the party change (`src/Graph.ps1`). In a live check Noctis to Ignis gave the right weapon but the wrong health line, and Ignis to Noctis the right health line but the wrong weapon. It was taken out again.

**Next lead, not tried:** in the game's script `qt_ch03_0022_02.ebex` (`quest/ravettrice/scenario_ch03/qt_ch03_0022/`), a party change is followed by a `SequenceActionMenuLogic` node that is triggered through `triInPorts_.UpdateMembers`. Its name suggests that it refreshes the panel. The same node could follow `$play`, the last step of the party change in `src/Graph.ps1`. Three things have to be read from the game's own files first:

1. That script, as XML, for the `SequenceActionMenuLogic` node and the `SequenceVariableResidentSwfEntryEntity` wired to its `swfEntryEntity_`. Needed are `entitySearchLabelId_` with its `fixid`, `swfEntryPackagePath_` and `pinNum_`.
2. Every other `SequenceActionMenuLogic` node in the game's scripts with a pin that names members, a leader, a player, a party or a status. One of them may set the leader.
3. The script that `swfEntryPackagePath_` names, for the orders it accepts.

Do not commit any of these files. A new node needs the `fixid` number on its label, not only the name. Check the result with two changes, there and back, without a battle or a pause in between.

## Playing far apart

The old 15-unit limit came from this mod, not from the game. The companion now follows the other player up to `Motion::reach` units from you. Farther out, it is a normal party member until you meet again. No height limit applies.

A companion that is stuck for two seconds, or more than 12 units behind, is placed beside the other player with the game's own party placement action. The script reports that it has this command, so an older mod never receives it and the companion walks instead. After three failed placements the game's AI keeps the companion for 10 seconds, and then the DLL tries again.

**Whose ground is loaded.** Each PC runs its own game, which loads the world around its own player. So the ground around your friend is always there on your friend's PC. On your PC it is only needed for the companion, and FFXV keeps some of it loaded beyond you.

An earlier version stopped at 100 units because Gladio fell through the ground at about 170 in a live run. That reading was wrong. The game's height data puts the ground there at 92.6, and Gladio was at 84.9, inside a hill: the test's made-up friend had copied Gladio's own height instead of the real one. At 150 units he stood within 0.04 of the game's most detailed ground.

`reach` is 1900. In a live `Mode=ground` run around Hammerhead, the companion stood and walked on solid ground at all 11 points from 170 to 1,980 units away. That held for Noctis as the player with Gladiolus sent out, and for Gladiolus as the player with Noctis sent out. The player never lost the ground under him either. Each point took about ten seconds, so long stays and long walks far away are untested, and so are other regions.

If the ground ends sooner somewhere, the companion falls or cannot be placed. After three failed placements the DLL gives him back to the game, stays 10% inside that distance, and tries farther out again after two minutes. `Mode=ground` needs `LucisTogether-points.txt` beside the DLL: `x y z` of each point and the height eight units further along x, nearest first.

**Battles far apart.** A game in battle calls its whole party to the player, from any distance, and calls again within an update or two of every order that puts the companion back. So the script has to hold him. Its wait node for the companion's AI ended on damage, on the encounter gauge and on battle. With those three flags off, it goes on through a battle, as in the game's own Titan battle. Feature bit 32768 says that the script does this and takes orders in battle too. The DLL uses it only while the friend is over 40 units away, until they are within 25, and otherwise sends nothing, which lets the companion fight beside the player.

`Mode=far` checks this on one PC, in about three minutes. It uses the same points file, near Hammerhead. A made-up friend walks to and fro 120 to 400 units away, for a minute without a battle and then through 45 seconds of battle with the shared fight's enemy. It ends with `FAR DONE: PASS`, or with `FAIL` and how long the companion was away from the friend.

## Joining from the main menu

The joining player can choose **Join a friend** at the game's main menu, before any save is loaded. Both games then already see each other. After the joining player loads any save made in the open world (Leide, Duscae or Cleigne), they are taken to the host and become Gladiolus there. Later the co-op menu offers **Go to your friend** whenever the two are more than 100 units apart.

- **How.** Inbox commands above 1040000 carry an absolute position. The script blocks saving, goes dark and runs `SequenceActionSetAreaReStart`, set up as in FFXV's own "return to the dungeon entrance". FFXV loads the area anew around the player and holds them until there is ground. The player is put 0.25 units too high, so the DLL knows that there is ground when they drop. Only then is the trip done, and command 999927 shows the game again. The DLL waits up to four minutes. In live runs, trips of 1622 and 7952 units had ground after 24 and 37 seconds. One of about 11085 units never finished, in three runs out of three: FFXV loaded its scripts anew and the loading screen stayed for up to nine minutes.
- **Far away.** So a trip is never longer than 8000 units if it can be helped. For a friend farther away the DLL first takes the player to one of eight places on the way, to which FFXV itself returns the party, and goes on from there about a minute and a half later. This has passed only the tests here. That the distance is the cause is a guess that fits every run so far. If FFXV is still loading after five minutes, the log says so.
- **Second way.** If that fails, a position between 1060000 and 1080000 has the script move the player itself, as FFXV does on the way back to a distant Regalia: `SequenceActionActorSetTransform`, then `SequenceActionWaitTerrainLoading`. It then looks for ground every 3 seconds, with the player's gravity off until the end. In a live run without that, the player fell through the world at a dungeon's entrance, before and after the wait. The script shows the game again after 90 seconds in any case.
- **Story progress stays with each player.** The joining player sees the host's place with their own quests, story characters and time of day. FFXV has no way to load another player's story state.
- **Saves.** Before the trip the script blocks saving with the game's own `SequenceActionForbidAutoSave`, and the DLL repeats that after the trip (999925 blocks, 999926 allows). Saving is allowed again only if the player never left. In the real game **Save in the pause menu can still be chosen after a trip** (whether it then saves was not tried), so the block is only sure to be meant for FFXV's own autosaves. The mod tells the player not to save. Only the co-op folder keeps a player's own saves safe. The player should restart FFXV before playing alone. Loading a save makes FFXV write autosaves by itself, before the trip, as always. A backup is still needed.
- **Displays.** FFXV's event mode hides the health display and the main menu. It is on in cutscenes, and FFXV's own script turns it on when an area is loaded anew. In two live runs of alpha 12 it stayed on after the first trip, though that began ten seconds after the save was there, and never after a later trip. Why is not known. So the script reports the mode (feature bit 8192, and 1024 while it is off), and if it is still on 2.5 seconds after a trip, command 999929 ends it. One try was enough both times, with a wait of 12 seconds then. The shorter wait has not run in FFXV yet. Trips also wait for a running scene, for three minutes at most.
- **Refused.** The trip waits while either player is in battle or the character is changing. It is not made if either is outside the main map, such as Altissia or a story chapter's own area. The script says which with feature bit 256, and a third small signed message (`LTW1`, 74 bytes, about once a second) tells the friend. Alpha 5 ignores that message. An alpha 5 host cannot say it, so then only the position is checked.
- A save is still needed. FFXV's title screen loads saves through its own list, and no script was found that loads one without it.

This follows the game's own scripts and passes the tests here, and trips of up to 7952 units work in the real game, as do a longer way with a stop and a change of character afterwards. `Mode=go` checks it on one PC. Not run yet: two PCs.

## Keeping both players in the story

The story often sends companions away, for example in a solo chapter. `KeepParty=1` in both players' ini files brings the missing one back. It is **off by default**. In the first live test the game's party changed each time and the health panel followed, but the mod could not tell, because it only looked at who was standing there. In the second one people whose bodies were gone came back with bodies and clothes, but about 150 units away, and walked for over a minute. The script now places them beside you. In the third test they stood 1.6 to 2.8 units away, Gladiolus followed the mod, and he could be played. In the fifth one he was tied as in chapter 13 and untied again, and a whole session in a staged solo chapter worked with the scripted player, hosting and joining. **A session between two PCs, and a real solo chapter, have not been tried yet.**

- **The party and the bodies.** FFXV keeps them apart. Taking Gladiolus out of the party removes him from the health panel at once and leaves him standing where he was. The story's scripts take the body away themselves. So the script reports both, from the game's own party check (`SequenceActionCheckParty`) and from who has a body. Somebody counts as back only when he has both.
- **How the game does it.** Its scripts set the party with `SequenceActionChangeParty`. No area setting that forbids companions was found in them, but code inside the game could still refuse.
- **How the mod does it.** Commands 999940 plus one bit per member (1 Noctis, 2 Gladiolus, 4 Prompto, 8 Ignis) run the same action with the settings the game uses when it returns the party to Gralea. Noctis is always in, and the script refuses to remove the character being played. It does nothing in battle or during a character change. Feature bit 512 says the script has these commands. The even numbers, one lower, also release a party override, as most of the story's own uses do. The DLL tries them when the first way did not bring somebody back. Commands 999957 to 999959 take away the body of Gladiolus, Prompto or Ignis, and only if he is not in the party.
- **Chapter 13.** Its script doesn't take the bodies away. It moves the companions to a spot, forbids them to catch up, binds them and attaches them there. So after somebody who stood outside the party is back in it, the DLL sends 999933 plus his number. The script then undoes all of that with the same three actions, in the order the chapter uses when they return, and places him beside you. Until then nobody can play him. When you leave the session, 999937 (everybody) or 999938 (only Prompto) asks the chapter's own script to tie them again. Elsewhere nothing listens to that. This was read from the game's script and has **not run in chapter 13 yet**.
- **Where they appear.** Whoever had no body, or was tied, is placed beside you with the game's own placement, up to three seconds after the change. A joining player takes their character only after that.
- **When.** Only while your friend is connected, never while FFXV is in its event mode, such as a cutscene, and after someone has been missing for 5 seconds. Only the two players' characters are added. If the game removes them again, the DLL tries three times and then says that the story keeps them out.
- **Afterwards.** Leaving the session puts the story's party back, and takes away the body of anyone the mod brought to a place where he had none. If the story has set the party itself since, that stays. Closing the game, or leaving while a menu or battle is open, does not put it back.
- **Saves.** An autosave made while the party is changed may hold the changed party. This is not known yet, so use spare saves.
- Each PC changes only its own party. The story itself is not shared by this.

`Mode=party` checks it on one PC.

## Settings

Normal play needs no settings. For tests, put `LucisTogether.ini` beside the DLL:

```ini
[LucisTogether]
Mode=lobby            ; lobby (default), probe, demo, moves, roam, ground, far, swap, fight, world, clock, leave, go, story, party, smooth, all, short, host, join or off
Address=192.168.1.20  ; host mode only: this PC's private address
Invite=               ; join mode: the host's LTX code
SecondCopy=0          ; 1 allows two games on one PC and offers 127.0.0.1
Name=                 ; the name your friend sees, saved by the lobby
Character=            ; mod 2.0: start as noctis, gladio, ignis or prompto
Controller=1          ; 0 ignores the controller
Menus=1               ; 0 ignores the co-op menu mod
Key=F10               ; the key that opens the co-op menu, F1 to F12. The game's defaults leave F2, F3 and F9 to F12 free, and Steam uses F12
Jumps=1               ; 0 stops the companion from copying jumps
Turns=1               ; 0 stops the companion from copying turns on the spot
TestSolo=0            ; tests only: 1 sends everybody but Noctis away when a session starts, as a solo chapter does. Autosaves are off from then on
KeepParty=0           ; 1 brings both players' characters back when the story sends them away. Not proven yet
Way=                  ; tests only: change character only by switch, full, direct or party
Trace=0               ; 1 logs every update, with the way the companion faces if the mod is 2.0
```

- `probe` makes 100 round trips with no movement and no network.
- `demo` walks Gladio around a small circle for a minute, with no network.
- `moves` makes Gladio turn, walk and jump, then logs the result of each step. It needs no network and no second player.
- `fight` creates one enemy, acts as a second player who hits it, and logs a PASS or FAIL for each step. Stand on open ground away from an outpost and press F9 to start. `FightDelay=5` starts it by itself after 5 seconds instead. Fight normally when the log asks, and let it hit you when nobody was hurt yet. It needs the 2.0 mod, but no second player. `Character=Gladiolus` runs it as Gladiolus.
- `clock` checks the time of day in about a minute, and logs a PASS or FAIL for each step. It reads the clock, sets it to noon, to night, past midnight and back, stops it, rushes it, and puts the time back. The day ends up one later, so don't save. It needs a mod with the clock, but no network and no second player.
- `roam` leads Gladio away from Noctis, up to 800 units, and logs what the game does with him. It needs the 2.0 mod, takes up to five minutes, and needs no second player.
- `swap` needs mod 2.0. It plays each party member in turn and walks the other three a few steps with each. No network or second player.
- `leave` checks that a changed character still answers the keys outside an outpost. Each time you load a save, it becomes Gladiolus in the next way: the game's switch, the full change, and the direct change. Hold W and walk out. It logs where he stops or that he got 120 units away. With the 1.9.1 mod it checks that mod's join instead.
- `go` checks the trip to a friend with one PC. Load a save in the open world. It goes to three places that FFXV itself returns players to: one, one in another area, and one back in Leide. Then it becomes Gladiolus. For each trip it logs how long the loading took and how far from the target the player arrived. It ends at `GO DONE`.
- `party` needs a mod with the party commands, and no second player. With a full party it takes Gladiolus out, then his body, brings him back and walks him a few steps. Then it takes out all three, brings back only Gladiolus, walks him, plays him for a few seconds, and brings back the rest. Where the story has fewer, it brings everyone in, walks and plays Gladiolus, and puts the story's party back. Autosaves are off meanwhile. It ends at `PARTY DONE`, and `LiveTest.ps1` says whether a save file changed. Don't save during it.
- `short` is the last check before a release, in one load. It changes to Ignis, back to Noctis and then to Gladiolus, with Noctis following and turning on the spot. Then the tester holds W and walks out of the outpost as Gladiolus. If the game puts Noctis back, the log says so, and whether the mod got Gladiolus back and by which way. It ends at `SHORT DONE`.
- `all` runs `swap`, `smooth`, `moves` and `roam` one after the other, so one launch of the game answers everything.
- `smooth` walks Gladio at four speeds behind a made-up second player with uneven arrivals. It logs how even each leg was, and how his position moved between frames. It needs no network and no second player.
- `host` writes its code to `LucisTogether-invite.txt`. Keep that file private.
- Results go to `LucisTogether.log`. The log never holds the invite. The desktop overlay and the DLL refuse to run together unless `SecondCopy=1`.

## Player package

`python3 package.py <2.0 .fmod> <output .zip>` packs the built DLL, the mod and [PLAYER.txt](PLAYER.txt). It checks that the mod is the exact file tested with this DLL.

## Build and test

`./build.sh` needs mingw-w64. `python3 tests/run.py` needs wine, mono, mcs, Xvfb, openbox, xdotool and ImageMagick. The tests run the DLL in a stand-in `ffxv_s.exe` that follows the graph's data protocol. It has no AI, collision, animation or engine timing.

The lobby test uses a real mouse and keyboard path on two virtual screens. `python3 tests/run.py lobby` runs the unit checks and that test only, and `menus` does the same for the entry in the game's menus. The other parts are `unit`, `singles`, `short`, `clock`, `linked`, `story` and `picker`, and `travel`, `detour` and `refused` for the trips to a friend. Run them one at a time, because they share a network port. `preview.exe` draws every lobby and panel state, and GitHub keeps the pictures it makes on Windows. GitHub builds the DLL on every push, scans it with Defender and runs the probe on Windows.

`../tests/GraphSim.py graph.xml` runs the nodes of the built mod script outside the game, for every pair of player and companion. It shows the wiring is right, not how FFXV reacts.

`LiveTest.ps1` installs, reads and removes the DLL for a real check.

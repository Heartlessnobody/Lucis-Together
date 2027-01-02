# To-do list

**The end goal: the world is fully synced to the host.** Both players see the same enemies, fights, time of day and story, and the host's game decides.

Last updated January 1, 2027. Notes on the hardest items, and where to start, are in [open problems](docs/open-problems.md).

- `[ ]` not started, `[~]` in progress, `[x]` done
- *Found in testing*: seen in the real game
- *Suggested*: not asked for yet, but a synced world probably needs it. How the game behaves here with two players is not tested yet

## Next

**A friend pulled into a far fight.** See [Fix in what already works](#fix-in-what-already-works).

## Fix in what already works

- [x] **Position after a character switch.** For up to about 3 seconds, the other player stood 3 to 16 units off. Alpha 9 takes hold of the character after 0.3 seconds instead of 2 and puts them in place at once. Passed on two real PCs. *Found in testing*
- [ ] **Weapon display.** Gladiolus's still says "Daggers" after switching back from Ignis. *Found in testing*
- [ ] **Health panel.** After a character change it shows the old character until a battle or a pause. What was tried, and the next lead, are in [the health panel](native/README.md#the-health-panel). *Found in testing*
- [ ] **Gladiolus can't jump.** *Found in testing*
- [~] **Short dropouts while running.** When the friend sprinted, the menu left "Together" several times for up to 2 seconds. The link was fine: the character starts to run a little late and catches up. Alpha 9 says so only if it lasts. A friend who sprints can still be a few units ahead of the character you see. *Found in testing*
- [ ] **The friend's real health.** The bar shows only a name and a distance. *Found in testing*
- [x] **Leaving a session.** Alpha 9 tells the other player "Your friend left", where they read "Lost contact" before. Passed on two real PCs. Closing the whole game still reads as lost contact. *Found in testing*
- [ ] **Inviting again.** The host had to leave and host again to get a new invite. A friend who left can use the old one while the host stays in the session. *Found in testing*
- [x] **Tips and menus.** The main menu, map, Esc menu, quest list and tip boxes no longer pause the game during a session. All passed in the real game on one PC, and menus and tips on two.
  - [~] Dialog windows, such as choices. Built and passed in tests, but none came up in the real game.
  - [ ] The battle report draws on top of the Esc menu when both are open. *Found in testing*
- [x] **Distance.** The friend is followed up to 1,900 units away. Alpha 10 passed with two real PCs 500 units apart.
- [~] **A friend pulled into a far fight.** When wild enemies attacked one player while the other was far away, both games pulled the friend's character over 200 units. It also happened twice for a moment on a long walk, with no fight. A first fix put them back each time and failed on two PCs in alpha 11, because the game called them again at once. The second keeps hold of them during the battle, and passed only in the stand-in game so far. *Found in testing*

## Fights

- [x] **One shared enemy.** F9 creates it in both games. Health and position stayed together on two real PCs. See [pull request 7](https://github.com/Heartlessnobody/Lucis-Together/pull/7).
  - [ ] A PC that is paused by a tip or menu falls behind. Nothing should pause the game in co-op, so the enemy won't wait. Until that works, a paused PC has to catch up afterwards. *Found in testing*
- [~] **Ordinary enemies.** The enemies the game creates by itself are separate on each PC. At night an Iron Giant appeared by one game's own rules, so one player can meet an enemy the other doesn't have. An earlier build of [pull request 22](https://github.com/Heartlessnobody/Lucis-Together/pull/22) shared them on two real PCs. Later changes to it are only simulated. *Found in testing*
- [ ] **One fight for both.** A fight on one PC doesn't start on the other. Until it ends, movement isn't shared and the friend acts as an ordinary party member. *Found in testing*
- [ ] **Attack timing.** The moment of each swing isn't synced, for players or enemies.
- [ ] **Death handling.** A player who goes down can be revived, instead of getting a game over. When Noctis went into the danger state, nothing in the log showed that the friend was told. *Found in testing*
  - [ ] Show that the other player is down
  - [ ] Let the other player revive them
  - [ ] After a game over, both load the same save. See [Story and saves](#story-and-saves)
- [ ] **Party members the game's AI plays.** They fight separately on each PC. *Found in testing*
- [ ] **Items and magic used in a fight,** such as healing the other player. *Suggested*
- [ ] **Rewards.** Experience, items and battle goals are separate on each PC. Decide what both players get. *Found in testing*

## The world

- [~] **Time of day.** The friend's clock is set to the host's when they link, then corrected when it drifts, for example after loading or a rest. Works on two real PCs in alpha 10. In the test the clocks drifted about 40 game seconds apart during the shared fight and stayed so. The next version closes gaps from 20 game seconds on, not yet tried in the game. A rest or a loading screen on the host is not tried there yet. Without it each game runs its own clock, and the main menu and tips stop it. From the same save, loaded about 10 minutes apart, one game read 23:00 and the other 19:00, so the two players met different enemies. *Found in testing*
- [ ] **Weather.** The game's scripts can read the weather and override it. Whether it follows the clock is not known yet. *Suggested*
- [ ] **Resting.** Camps and hotels move time forward and give out experience, so both players need to rest together. *Suggested*
- [x] **Party members nobody plays.** Each game ran them by itself, so they stood in different places on each PC, and a character jumped on the other screen when a player switched to them. From alpha 9 on, the host's game decides where they stand outside battle. Passed on two real PCs. While the host runs they can trail by 2 to 3 units. *Found in testing*
- [ ] **People, traffic and animals.** *Suggested*
- [ ] **The Regalia and chocobos.** *Suggested*
- [ ] **Item pickups, treasure and shops.** Decide what is shared and what each player keeps. *Suggested*

## Story and saves

- [ ] **Start the game together.**
- [ ] **Load together.** Whenever a save is loaded in co-op, including after a game over, both players load into that same save.
- [ ] **Shared cutscenes.** Both players watch them together, and vote to skip them.
- [~] **Join from the main menu, in the host's world.** [Pull request 15](https://github.com/Heartlessnobody/Lucis-Together/pull/15). Joining passed on two real PCs. Not in a stable version yet. A trip can start a quest where it ends.
- [~] **Play from a copy of the host's save.** Also in pull request 15. Not tried with a save from another Steam account.
- [~] **Keep the friend's character in chapters without them.** [Pull request 16](https://github.com/Heartlessnobody/Lucis-Together/pull/16). Off by default. Passed on two real PCs in a staged solo chapter. Chapter 13 is untested.
- [ ] **Quests and story progress.** They start equal from a copied save, but don't stay in step.
- [ ] **Loading screens.** Both players wait for each other. *Suggested*

## Tests still to do

- [ ] Two real PCs: each new part of the world sync, starting with time of day and ordinary enemies
- [ ] A long session, to see whether the games drift apart. *Suggested*
- [ ] The friend dropping out and joining again in the middle of a fight. *Suggested*

## Done

- [x] First tests on two real PCs: walking, switching characters and one shared enemy
- [x] See each other stand, walk, run and turn
- [x] Connect with an invite code from a menu inside the game
- [x] Switch between the four characters
- [x] Replace the separate program with a DLL

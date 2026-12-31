# To-do list

**The end goal: the world is fully synced to the host.** Both players see the same enemies, fights, time of day and story, and the host's game decides.

Last updated January 1, 2027, during the first tests on two real PCs with alpha 7. More will be added as the tests go on.

- `[ ]` not started, `[~]` in progress, `[x]` done
- *Found in testing*: seen in the real game
- *Suggested*: not asked for yet, but a synced world probably needs it

## Fix in what already works

- [ ] **Position after a character switch.** For up to about 3 seconds, the other player stands 3 to 16 units off. *Found in testing*
- [ ] **Weapon display.** Gladiolus's still says "Daggers" after switching back from Ignis. *Found in testing*
- [ ] **Health panel.** It still showed Noctis as leader for a player who was Prompto. *Found in testing*
- [ ] **Gladiolus can't jump.** *Found in testing*
- [~] **Tips and menus.** A tip box or the main menu pauses that PC, and its movement stops until it is closed. A menu mod that avoids the pause has not been tested in its latest version. *Found in testing*
- [~] **Distance.** Players can go about 100 units apart. [Pull request 4](https://github.com/Heartlessnobody/Lucis-Together/pull/4) raises that to 1,000, untested in the game.

## Fights

- [~] **One shared enemy.** Health and position are shared in [pull request 7](https://github.com/Heartlessnobody/Lucis-Together/pull/7). It works on one PC with a simulated friend. The test on two PCs is next.
- [ ] **Ordinary enemies.** The enemies the game creates by itself are separate on each PC.
- [ ] **One fight for both.** A fight on one PC doesn't start on the other.
- [ ] **Attack timing.** The moment of each swing isn't synced, for players or enemies.
- [ ] **Death handling.** Decide and build what happens on both PCs when either player goes down: danger state, rescue, and game over.
- [ ] **Items and magic used in a fight,** such as healing the other player. *Suggested*
- [ ] **Rewards.** Experience, money and drops for both players. *Suggested*

## The world

- [ ] **Time of day.** Both PCs follow the host's clock.
- [ ] **Weather.** *Suggested*
- [ ] **Resting.** Camps and hotels move time forward and give out experience, so both players need to rest together. *Suggested*
- [ ] **Party members nobody plays.** They act on their own on each PC and can stand in different places.
- [ ] **People, traffic and animals.** *Suggested*
- [ ] **Cars and chocobos.** *Suggested*
- [ ] **Treasure, shops and items.** Decide what is shared and what each player keeps. *Suggested*

## Story and saves

- [~] **Join from the main menu, in the host's world.** [Pull request 15](https://github.com/Heartlessnobody/Lucis-Together/pull/15). Loading a co-op save worked on one PC. Taking the friend to the host doesn't work reliably yet.
- [~] **Play from a copy of the host's save.** Also in pull request 15. Not tried with a save from another Steam account.
- [~] **Keep the friend's character in chapters without them.** [Pull request 16](https://github.com/Heartlessnobody/Lucis-Together/pull/16). Off by default, and the first test in the game passed only in part.
- [ ] **Quests and story progress.** They start equal from a copied save, but don't stay in step.
- [ ] **Cutscenes and loading screens.** Both players start and finish them together. *Suggested*

## Tests still to do

- [~] Two real PCs: walking, switching characters and the shared enemy
- [ ] A long session, to see whether the games drift apart. *Suggested*
- [ ] The friend dropping out and joining again in the middle of a fight. *Suggested*

## Done

- [x] See each other stand, walk, run and turn
- [x] Connect with an invite code from a menu inside the game
- [x] Switch between the four characters
- [x] Replace the separate program with a DLL

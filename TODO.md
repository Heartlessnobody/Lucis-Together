# To-do list

**The end goal: the world is fully synced to the host.** Both players see the same enemies, fights, time of day and story, and the host's game decides.

Work goes **one item at a time, from the top**. An item is done when it has worked in the real game, on two PCs where it says so. Last updated January 2, 2027.

*Suggested* marks things nobody has asked for yet, but that a synced world probably needs.

## 1. Finish what has been started

The first item covers most of the code that is already written. What is known about each problem, and where to start, is in [open problems](docs/open-problems.md).

1. **Test the experimental build on two PCs.** It holds joining from the main menu, shared enemies, story companions and the fix for far fights. It has never run in the real game as one build. Use spare saves, and check in the same test:
   - Joining from the main menu lands the friend beside the host.
   - Shared enemies match on both PCs, also after the friend leaves and joins again.
   - A fight far away no longer pulls the friend's character in.
   - The friend's copy jumps as high as the friend (item 3) and battles end on time (item 4).
2. **Companions that stop doing damage.** In one fight they did none for 44 seconds. Compare the same fight in alpha 10 and in the experimental build. [Details](docs/open-problems.md#companions-that-stop-doing-damage)
3. **Jump height.** The friend's copy jumped too high. The fix has only passed without the game. [Details](docs/open-problems.md#jump-height)
4. **Lingering battles.** Battle mode stayed on for 24 to 31 seconds after the last enemy. The fix has only passed without the game. [Details](docs/open-problems.md#lingering-battles)
5. **Health panel and weapon display.** They can show the old character after a switch. [Details](docs/open-problems.md#health-panel-and-weapon-display)
6. **Chapter 13 with both players' characters.** Needs a save from that chapter. [Details](docs/open-problems.md#chapter-13)
7. **A tip that doesn't close in danger.** A short check that hasn't been run. [Details](docs/open-problems.md#a-tip-that-doesnt-close-in-danger)
8. **Make the experimental build the new stable version.** Merge [pull request 31](https://github.com/Heartlessnobody/Lucis-Together/pull/31) once the items above allow it, and publish it.

## 2. Smaller fixes

9. **Jumping** as Gladiolus, Ignis or Prompto, which may not work.
10. **Inviting again.** The host has to leave and host again to get a new invite.
11. **The friend's real health.** The bar shows only a name and a distance.
12. **Short dropouts while running.** A friend who sprints can be a few units ahead of the character you see.
13. **Menus.** The battle report draws on top of the Esc menu. Dialog windows, such as choices, should no longer pause the game, but none came up in a test yet.

## 3. Fights

14. **Reviving.** A player who goes down can be revived by the other, instead of a game over. Both see when the other is down.
15. **Attack timing.** The moment of each swing, for players and enemies, and whom an enemy attacks.
16. **Party members the game's AI plays.** They fight separately on each PC.
17. **Rewards.** Experience, items and battle goals are separate. Decide what both players get.
18. **Items and magic used in a fight,** such as healing the other player. *Suggested*

## 4. Story and saves

19. **Load together.** Whenever a save is loaded in co-op, also after a game over, both players load that same save.
20. **Start the game together.**
21. **Shared cutscenes,** with a vote to skip them.
22. **Quests and story progress.** They start equal from a copied save, but don't stay in step.
23. **Loading screens.** Both players wait for each other. *Suggested*

## 5. The rest of the world

24. **Resting together.** Camps and hotels move time forward and give out experience. *Suggested*
25. **Weather.** *Suggested*
26. **Item pickups, treasure and shops.** Decide what is shared. *Suggested*
27. **The Regalia and chocobos.** *Suggested*
28. **People, traffic and animals.** *Suggested*
29. **A long session on two PCs,** to see whether the games drift apart. *Suggested*

## Done

All of these passed on two real PCs, in alpha 10 or earlier, unless it says otherwise.

- Seeing each other stand, walk, run, turn and jump
- Connecting with an invite code from a menu inside the game
- Switching between the four characters, with the party in the same places on both PCs
- Following each other up to 1,900 units apart (tested at 500)
- One shared test enemy, on F9
- The time of day follows the host. `main` also closes smaller gaps
- Menus, the map and tips no longer pause the game
- "Your friend left" when a player leaves

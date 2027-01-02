# Open problems

What is known about each problem, and where to start. All of them need the real game to confirm a fix. The [to-do list](../TODO.md) has the full list of plans. Written on January 1, 2027.

## Health panel and weapon display after a character change

The game's panel can keep showing the old character until the next battle or pause. Opening and closing the main menu fixes it. It happens on every PC and with every character.

What was tried, the next lead and what has to be read from the game's own files first are in [the health panel](../native/README.md#the-health-panel). Check a fix with two character changes, there and back, with no battle or pause in between.

Josh's PC already has all the game's scripts extracted for this, in `work\story-route` (raw and XML), including `qt_ch03_0022_02.ebex.xml`. They must stay out of the repository.

## A friend pulled into a far fight

When enemies attack one player while the other is far away, that game pulls the friend's character over 200 units into the fight. Start with [PR 30](https://github.com/Heartlessnobody/Lucis-Together/pull/30). Its first version failed on two PCs, because the game's battle AI called the character back at once. The new version keeps hold of him, which needs a changed mod script.

- **Passed on one PC** (`Mode=far`): with a simulated friend 247 units off, the friend's character was never away from them, in 551 readings on the walk, 429 in battle and 185 after. The distance was 3 units at most. It has not been tried on two PCs.
- **To watch:** in one close fight the companions did 625 damage in about 12 seconds, then none for 44. Gladiolus once stood still for about 8 seconds with the enemy 7 to 12 units away. This was not compared with alpha 10, so the cause is unknown.

## Shared enemies

Start with [PR 22](https://github.com/Heartlessnobody/Lucis-Together/pull/22). An earlier build shared nine enemies on two real PCs, with matching health and deaths. Only simulated so far:

- Battle mode ending about 2 seconds after the last enemy falls.
- The host's enemies leaving at once when the host quits.
- The same enemies coming back for a guest who leaves and joins again while they are alive.

The moment of each attack, enemy targets, the friend's health and rewards are still separate on each PC.

## Joining from the main menu, and story companions

Start with [PR 15](https://github.com/Heartlessnobody/Lucis-Together/pull/15) and [PR 16](https://github.com/Heartlessnobody/Lucis-Together/pull/16), which contains it. Joining passed on two real PCs, and so did companions in a staged solo chapter. Still open:

- A trip to the host can start a quest at the place where it ends.
- Chapter 13 has its own rules for companions and is untested. Use spare saves only.
- The friend's copy jumped too high. The fix passes in the stand-in game, but is not confirmed in the real one.
- A save from another Steam account has not been tried.

## Blue screen during a long trip

One PC stopped with `DPC_WATCHDOG_VIOLATION` during the third trip of a test of PR 15. That PC had graphics card timeouts before, so its driver is the main suspect, but the cause is not known. If it happens again, note the build, the trip and what Windows reports.

## A tip that doesn't close in danger

In one test, a tip that opened while Noctis was in danger did not seem to close. From the game's files, only **E** or a left click closes a tip, with one press, and a press shorter than one frame can be lost. `main` logs each press since [PR 32](https://github.com/Heartlessnobody/Lucis-Together/pull/32). This check has not been run yet. In a session on a spare save:

1. Let Noctis drop to danger in a fight, so that a tip opens. Wait 1 second.
2. Press **E** once for about 200 ms, and note whether the tip closed.
3. If not, press **E** again after 2 seconds, then left click, before trying anything else.
4. If a tip also opens outside danger, compare a very short tap with a 200 ms press.

Then look in `LucisTogether.log` for `Tip: key pressed after` and `Tip: closed after`.

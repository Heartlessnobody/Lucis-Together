# Open problems

What is known about each problem, and where to start. The order of work is in the [to-do list](../TODO.md). A fix only counts once it has run in the real game. Last updated January 2, 2027.

"The experimental build" is [pull request 31](https://github.com/Heartlessnobody/Lucis-Together/pull/31).

## Companions that stop doing damage

In one close fight, tested with the fix for far fights ([pull request 30](https://github.com/Heartlessnobody/Lucis-Together/pull/30)), the companions did 625 damage in about 12 seconds, then none for 44. Gladiolus once stood still for about 8 seconds with the enemy 7 to 12 units away.

It was not compared with alpha 10, so nobody knows whether the mod causes it. Start with the same fight in both versions. If only the newer one does it, look at how the script holds the companion's AI during battle in `src/Graph.ps1`.

## Jump height

The friend's copy rose 1.7 to 2.7 units for a jump of about 1.5. The fix is in the experimental build and passes in the stand-in game. Details are in [pull request 16](https://github.com/Heartlessnobody/Lucis-Together/pull/16).

## Lingering battles

On two real PCs, battle mode twice stayed on for 24 to 31 seconds after the last enemy fell, because the DLL waited until the game had cleared the body away. The experimental build ends it after about 2 seconds. That part is only simulated. Details are in [pull request 22](https://github.com/Heartlessnobody/Lucis-Together/pull/22).

## Health panel and weapon display

After a character change, the game's panel can keep showing the old character until the next battle or pause. Opening and closing the main menu fixes it. It happens on every PC and with every character.

What was tried, the next lead and what has to be read from the game's own files first are in [the health panel](../native/README.md#the-health-panel). Check a fix with two character changes, there and back, with no battle or pause in between.

The game's scripts have to be extracted from your own copy of the game. They must stay out of this repository.

## Chapter 13

The mod can keep both players' characters in chapters that send them away (`KeepParty=1`, off by default). That passed on two real PCs in a staged chapter. Chapter 13 has its own rules: it ties the companions to a spot instead of removing them. How the mod unties them is in [pull request 16](https://github.com/Heartlessnobody/Lucis-Together/pull/16).

It has never run there, because the test needs a save from that chapter. Use a spare copy of it.

## A tip that doesn't close in danger

In one test, a tip that opened while Noctis was in danger did not seem to close. From the game's files, only **E** or a left click closes a tip, with one press, and a press shorter than one frame can be lost. `main` logs each press. In a session on a spare save:

1. Let Noctis drop to danger in a fight, so that a tip opens. Wait 1 second.
2. Press **E** once for about 200 ms, and note whether the tip closed.
3. If not, press **E** again after 2 seconds, then left click, before trying anything else.
4. If a tip also opens outside danger, compare a very short tap with a 200 ms press.

Then look in `LucisTogether.log` for `Tip: key pressed after` and `Tip: closed after`.

## A friend pulled into a far fight

When enemies attack one player while the other is far away, alpha 10 pulls the friend's character over 200 units into the fight. A first fix failed on two PCs. The second is in the experimental build and keeps hold of the character during the battle, which needs a changed mod script.

It passed on one PC (`Mode=far`) with a simulated friend 247 units off: 3 units away at most, in 551 readings on the walk, 429 in battle and 185 after. It has not been tried on two PCs. Details are in [pull request 30](https://github.com/Heartlessnobody/Lucis-Together/pull/30).

## Shared enemies

An earlier build shared nine ordinary enemies on two real PCs, with matching health and deaths. Only simulated so far:

- The host's enemies leaving at once when the host quits.
- The same enemies coming back for a friend who leaves and joins again while they are alive.

Details are in [pull request 22](https://github.com/Heartlessnobody/Lucis-Together/pull/22).

## Joining from the main menu

Passed on two real PCs in an earlier build. Details are in [pull request 15](https://github.com/Heartlessnobody/Lucis-Together/pull/15). Still open:

- A trip to the host can start a quest at the place where it ends.
- A save from another Steam account has not been tried.

## Blue screen during a long trip

One PC stopped with `DPC_WATCHDOG_VIOLATION` during the third trip of a test of joining. That PC had graphics card timeouts before, so its driver is the main suspect, but the cause is not known. If it happens again, note the build, the trip and what Windows reports.

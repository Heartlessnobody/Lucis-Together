# For AI coding agents

Lucis Together is a two-player co-op mod for Final Fantasy XV Windows Edition (Steam build 6575095). Each player runs their own game. A Flagrum mod changes one of the game's scripts, and a `dinput8.dll` in the game folder reads and steers that script, draws the co-op menu and links the two games over UDP. The goal is a world that is fully synced to the host.

The project's owner decides what goes in. Last updated January 2, 2027, so check the pull requests for what has changed since.

## Where things stand

- **Stable: 2.0 alpha 10** ([PR 28](https://github.com/Heartlessnobody/Lucis-Together/pull/28)). Passed on two real PCs. There is no public download yet.
- **`main`:** alpha 10 plus a clock fix ([PR 29](https://github.com/Heartlessnobody/Lucis-Together/pull/29)) and extra log lines ([PR 32](https://github.com/Heartlessnobody/Lucis-Together/pull/32)).
- **Experimental:** 2.0 experimental 1, on branch `claude/project-thread-91ybca` ([PR 31](https://github.com/Heartlessnobody/Lucis-Together/pull/31), a draft that must not be merged yet). It is `main` plus PRs 15, 16, 22 and 30, which are closed because it contains them. This build has never run in the real game. It can't link with alpha 10: its invites start with `LTX`, not `LT9`. Don't push to this branch.

Work goes one item at a time, in the order of the [to-do list](TODO.md). Most of its items need the real game.

Read next: [how it works](docs/how-it-works.md), [development](docs/development.md) (layout, building, tests), [to-do list](TODO.md) and [open problems](docs/open-problems.md).

## Build and test without the game

On Linux or WSL. Install the packages that [development](docs/development.md#build-the-dll) lists first.

```sh
sh native/build.sh                    # the DLL and test programs, to native/out/
sh tests/sim.sh                       # two simulated players on 10 networks
python3 native/tests/run.py unit      # quick rule checks
python3 native/tests/run.py           # everything. Run this before a DLL change is done
```

- `run.py` also takes the names of single parts, which are listed at its end. Run only one copy at a time.
- `tests/GraphSim.py` needs a `graph.xml` built from the game's files, so it can't run here. Say so in the pull request instead of skipping it silently.
- If a test fails, run it on `main` too before you blame your change. Never weaken or skip a test to make it pass.

## Rules

Work on your own branch and open a pull request against `main`. One task per pull request. In it, say what you ran and what you didn't.

**Ask the owner first. Never do these on your own:**

- Merge or push to `main`, rewrite history, delete branches, or push to the branches of open pull requests.
- Change the link protocol: message names, sizes, fields, signing, the invite format or the port.
- Change the script's commands or feature bits, or the `MOD` hash in `native/package.py`.
- Publish, replace or edit a release or its ZIPs.
- Install anything into a game folder, run `LiveTest.ps1`, or touch saves, Documents or Steam files.
- Turn off or work around antivirus software.

**Always:**

- Keep game files, extracted scripts, game art, built mods, logs, invite codes, IP addresses and personal details out of the repository. It is public.
- Don't write "works" or "tested" about the real game unless the owner says it ran there. Say "passes in the stand-in game".
- Change movement rules in `src/PartyLink.cs` and `native/src/` together. `run.py unit` compares them. Movement changes need a real-game test, so leave them to the owner.

## Safe tasks

None of these needs FFXV or a second PC. Take them in any order.

1. **Check the user guide against the menu.** Compare every label and message that `docs/user-guide.md` and `native/PLAYER.txt` quote with the text in `native/src/`. Change only the documents.
   *Done when* each quoted label exists in the code and all links work.
2. **Give `tests/GraphSim.py` a usage message.** Without a file it ends in an `IndexError`.
   *Done when* it prints one line on how to use it and exits with an error, and nothing else in it changed.
3. **Write a log reader.** A small Python script, standard library only, such as `tests/readlog.py`. It reads one or two `LucisTogether.log` files and lists the version, link and "Lost contact" times, character changes, battles and errors. Take the wording from the log calls in `native/src/`, and test it on logs from the stand-in game.
   *Done when* it has a test with a short made-up log, handles an empty or cut-off file, and never prints an invite or an IP address.
4. **Run the quick checks on GitHub.** Add `run.py unit` to the Linux job in `.github/workflows/native-scan.yml`.
   *Done when* the job passes on your pull request, and the existing jobs and their permissions are unchanged.
5. **Add rule tests.** In `native/tests/rules.cpp`, cover edge cases of code that has no test yet, such as damaged messages, odd names and invites. If one finds a bug, report it and don't change the protocol.
   *Done when* `run.py unit` passes and no file in `native/src/` changed.

The [open problems](docs/open-problems.md) are not on this list. You can read the code and write down ideas for them, but a fix needs the real game.

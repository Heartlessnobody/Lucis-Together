# Lucis Together 1.9.2

Two-player movement prototype for Final Fantasy XV Windows Edition. Both PCs use the same mod and overlay. The host controls Noctis. The joining player controls Gladio with the game's own camera. Each copy moves its local companion toward the other player's position.

## Upgrading to 1.9.2

Only LucisTogether.exe has changed since 1.9.1. The game mod is the same file, so if you already have the 1.9.1 mod in Flagrum, leave it. Otherwise replace the old mod with the included one. Update both PCs. Close the game and old overlay, extract the complete ZIP into a new folder, and run the new executable after launching through Flagrum. F8 has been retired. Use Hide and the Lucis Together notification icon to reopen the lobby. Generate a fresh invite for each new host session.

## If Windows Defender warns you

Some copies of versions 1.8 and 1.9.1 were reported as Trojan:Script/Wacatac.B!ml or Trojan:Win32/Wacatac.B!ml. The "!ml" means a machine-learning guess, not a match with a known virus. We believe it is a mistake, but Microsoft has not confirmed that.

- Do not turn Defender off or add an exclusion. If it blocks the app, leave it blocked and open an issue with the exact detection name, the file it names and the version.
- The app is not signed. Compare the ZIP's SHA-256 with the one on the release page: `Get-FileHash LucisTogether-1.9.2.zip`.
- What it does that can look suspicious: while a session is running it reads the memory of ffxv_s.exe to find this mod's own fields, and writes one 12-byte movement command to a field the mod provides. It also exchanges UDP packets with the other player's private address. It never runs as administrator, starts with Windows, changes Defender or downloads anything.

## Before you start

- Both players need their own Steam installation on build 6575095, Flagrum 1.6.5 and a spare free-roam save with Noctis and Gladio. Use the same open, flat location outside combat. Start on foot as Noctis.
- Use a trusted LAN or a private VPN with direct IPv4 connectivity. Choose windowed or borderless display mode. The clickable menu is a Windows overlay aligned with the game. Exclusive fullscreen can hide it.
- Movement includes sprint catch-up, stationary facing and experimental jump height on flat ground. Native jump animations, attacks, enemies, quests, zones, terrain and saves are independent. Avoid vehicles, cutscenes, slopes, ledges and saving. Do not use this with public matchmaking.
- The bridge reads the active game's custom telemetry fields and writes a bounded command to the mod's own alternating inbox. Only run a build you trust.

## Install on both PCs

1. Extract the entire LucisTogether-1.9.2.zip to a writable folder. Close FFXV and any older Lucis Together viewers or bridges.
2. In Flagrum, remove the old Lucis Together entry if you have one. Install LucisTogether-1.9.1.fmod and enable it. Both roles are in this one file.
3. Launch the game **through Flagrum**. Once the game window is open, run LucisTogether.exe from the extracted folder. Return to the game window. Click Hide to dismiss the lobby. Click the Lucis Together icon in the Windows notification area to reopen it.
4. Load the spare save. You can select a role before loading. Return focus to the game so its clock advances. No mod changes are needed to switch roles on the next launch.

## Host as Noctis

1. Pick the adapter your friend can reach. For a shared home network use your LAN address. For a shared private VPN use that adapter.
2. Click **Host / Noctis**, then **Copy invite**. Send the entire code privately. It contains the selected address and a temporary session key.
3. Click **Return to game**. Stay near the other player's starting area. Click the tray icon to check status or copy the invite again.

## Join as Gladio

1. Paste the complete invite in **Invite code**. Click **Join / Gladio**. The adapter selector only applies to hosting.
2. Keep FFXV focused and wait for the native player change. Discovery and the fallback can take several seconds. Check the status panel for **Movement linked**.
3. When both players are connected, take turns walking a short line, stopping and turning. Confirm each screen shows the other player's movement. Stay within 12 game units on level ground.

## Reading the live panel

Both computers need the 1.9.1 mod and the 1.9.2 overlay. Generate a fresh LT9 invite. Older invites and 1.8 game fields are intentionally incompatible.

After you select a role, return to the game. The panel stays at top left. The tray icon opens invite controls and shows the same counters.

| Panel | Meaning |
| --- | --- |
| Searching or no script data | No local poses yet. Use Flagrum, load free roam and keep the game focused. If the message persists after loading, restart through Flagrum. |
| Switching to Gladio | The local character change was requested. No poses are sent until Gladio is verified. |
| Game updates stopped | The local pose went stale. Resume gameplay and check your party. |
| Waiting for player or host packets | The local game is updating. No fresh authenticated peer pose has arrived. Check both panels before changing network settings. |
| Peer online | The network is working. Move closer on level ground or wait for movement confirmation. |
| Connection unstable | Packets stopped a moment ago. The companion is held in place until they resume or 1.2 seconds pass. |
| Move closer | The second line shows how far away your friend is, whether they are ahead or behind, any height difference, and whether the gap is closing. |
| Movement linked | The local game echoed a movement command and the peer is sending fresh positions. Verify this on both screens. |

RX counts authenticated peer poses. OK counts commands echoed by the game. ACK measures time until the peer acknowledges a pose, including both game update intervals. If no pose arrives for 400 ms the companion is held in place, and after 1.2 seconds it returns to the party AI. The link retries automatically. A local or peer battle suspends movement commands. A lost game script, player change or missing party member may still require a reload.

## First 1.9.2 test

1. Start with both characters still. Turn on the spot and verify the other screen settles without spinning. Take turns sprinting in a straight line and jumping on flat open ground. Jump height is estimated from a fast rise and landing. Check for visible vertical drift.
2. Briefly interrupt the session by closing the joining overlay using **Disconnect and exit** on the tray icon context menu. Reopen the overlay and join with the same live host invite. A client already controlling Gladio can reattach. A restarted host generates a new invite.
3. Optional local attack diagnostic on a spare save only. Leave the service station, enter a real low-risk encounter as Gladio and wait for the local battle indicator. Try a normal attack. Check whether Gladio remains controlled, draws his weapon and can hit an enemy. End the encounter and check for automatic recovery. Do not save. Damage and enemies are local, so each player must avoid danger independently.

## Disconnect or change roles

Close the game without saving. The overlay exits with it. Closing just the overlay stops sending commands but does not switch the player back. Restart both for a role change. A joining player can reopen the overlay for a fresh invite while Gladio remains active. Disable the mod in Flagrum before normal play.

## Troubleshooting

- **No menu** — Bring FFXV to the foreground, use borderless mode and click the Lucis Together notification icon. Check the hidden icons menu if needed. Launch LucisTogether.exe once after the game window appears. The overlay only takes typed text in its own invite field and does not poll keyboard state.
- **Waiting for free roam** — Check the mod is enabled, the game started through Flagrum and both party members are present. Load on foot outside combat. Close older tools.
- **Waiting for player or host** — Check the host adapter and invite. The host listens on UDP 41771 on the selected interface. If needed, allow the executable on your trusted private network only. Do not port-forward. The joiner uses a temporary source port.
- **Move closer** — Match locations on both saves. There is no automatic teleport or zone matching.
- **Switch blocked or wrong role** — Exit without saving and relaunch. Use an idle Noctis save. The role is selected once per game session.
- Every session writes its own Session.log, Movement.csv and Link.csv in the logs folder next to LucisTogether.exe, named by date, time and role. The newest 20 sessions are kept. Send the matching set from both PCs for troubleshooting. Keep invite codes out of screenshots and reports.

## Building from source

Windows x64, PowerShell 7 and the .NET Framework 4.x C# compiler are required. Run ./BuildUI.ps1 to compile the executable and run offline tests without the game. Run ./tests/NetSim.ps1 to play two simulated players over slow, lossy and interrupted networks. On Linux or macOS with mono-mcs, use ./tests/sim.sh. The simulator runs the real networking and movement code against a model of the game, so it does not replace a live test. GitHub runs both on every push. GitHub also scans the finished ZIP with Microsoft Defender. The preview in work may show your adapter information. Do not share it.

For the full package use the local game folder, the Flagrum 1.6.5 application directory containing Flagrum.Core.dll and Flagrum.Application.dll, and Flagrum's XmlBinary2Writer.cs source from the Flagrum.Core Entities/Xml2 directory. The builder applies the pointer serialization adjustment in memory and checks the resulting archive. The writer tested locally has SHA-256 D33D6ACCC0FB6E4D02DC061A0053079FFC7408C73D2BB06F0C4C913B62E8FF25.

```powershell
./Build.ps1 -GameDir 'D:\SteamLibrary\steamapps\common\FINAL FANTASY XV' -FlagrumDir 'D:\Flagrum\app' -WriterPath 'D:\FlagrumSource\XmlBinary2Writer.cs'
```

The generated player ZIP is under dist. The repository excludes game files, third-party dependencies, generated archives, logs and credentials. Do not commit a generated package to the source repository.

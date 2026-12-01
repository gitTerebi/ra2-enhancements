# RA2Enhancements

Engine fixes and a game speed control for **Command & Conquer: Red Alert 2**, **Yuri's
Revenge** and **Mental Omega**. One small DLL, no launcher, no patched game exe.

- **Game speed keys.** `[` slows the game down a step, `]` speeds it up. Seven steps run
  from 30fps (stock) to 60fps. The window title shows the current step. RA2 paces frames in
  whole 60Hz ticks, so its own speeds are only 60, 30, 20, 15, 12 and 10fps; this holds each
  frame to an exact target length instead, which is how it reaches rates in between.
- **Speed is remembered.** The DLL writes the chosen step to the game's own ini under
  `[RA2Enhancements] GameSpeedStep`, and reads it back on the next launch. Each game keeps
  its own value: `game.exe` uses `RA2.ini`, `gamemd.exe` uses `RA2MD.ini`, and Mental Omega
  uses `RA2MO.ini`.
- **One voice on select-all.** Select-all-of-type (T, whole map) and select-all-combatants
  (Q) call `Select()` on every matching unit without clearing the engine's `AllowVoice`
  flag, so every unit shouts its select line at once and the mix clips. Team select and
  band-box already clear the flag after the first unit; this does the same for those two
  commands.
- **Shift-queue five.** Shift-click a sidebar cameo to queue 5 of that unit, shift
  right-click to remove 5. This stays off in any mod that loads Ares, such as Mental Omega and
  C&C Reloaded, because those already do the same.
- **Healers escort the group.** When a selection attacks, the stock game sends a Repair
  IFV straight at the target, because the vehicle order code treats "can't act on this" as a
  move. Now every healer in the selection (any vehicle or infantry whose weapon does negative
  damage) gets Area Guard anchored on an armed unit from the same selection, the same order
  as a Ctrl+Alt escort. Healers are spread evenly across the width of the army, so each
  armed unit gets its share and each healer stays on its own flank. Flanks are worked out again
  when the selection changes or an order turns more than 45 degrees from the one that set
  them, and a healer whose unit stays the same gets no new order. This covers normal
  attacks, force attack on buildings and units, force fire on empty ground, and move orders
  to the ground. A move with no armed unit in the selection stays a plain move. In waypoint
  mode (Z) healers take the stock waypoint orders. A healer cannot attack, so those orders put
  it on its own path, and the game's check that every selected unit is on the same path now
  compares only the armed units. When the path starts, healers do not follow their own path.
  Every selected healer gets the same escort instead, with flanks set by the last waypoint. A
  path with no armed unit on it runs as in the stock game. The escort order goes out as a
  normal network event, so it also works in multiplayer.
- **Healers leave civilian vehicles alone.** In the campaign, a Repair IFV, a Mechanic or a
  Medic on guard would drive off to fix map decorations such as civilian cars, because the
  civilian house counts as an ally. Now your healers skip any unit owned by a civilian house
  (a country with `MultiplayPassive=yes`, such as Neutral and Special) when they look for a
  patient on their own. This is the same rule the stock game already applies in
  multiplayer. You can still order a healer to fix a civilian vehicle by clicking it.
- **Spawner units fight on Guard Area.** Units with `CanPassiveAquire=no` never pick their
  own targets. Now your own spawner units (any unit with `Spawns=`) pick targets while they
  are on Guard Area (the Guard Area key, G by default). In stock RA2 that is the Aircraft
  Carrier, the Dreadnought and the V3 Launcher. Stock Guard Area only looks at cells in the
  unit's own movement zone, so a ship never picks a land target. These units search their
  full weapon range with no zone limit instead, which is 25 cells for the Carrier and the
  Dreadnought and 18 for the V3. They hold their position: when a target leaves weapon range,
  the unit drops it and picks another one in range instead of chasing it. An idle unit still
  waits for orders. Other passive
  units such as Harriers and Terrorists behave as before, and so do AI units. This works only
  in campaign and skirmish, because it changes game logic.
- **Quick save and quick load.** In a campaign mission or a skirmish game, F5 saves over the
  older of `QUICK.SAV` and `QUICK2.SAV` (`QUICKMD.SAV` and `QUICKMD2.SAV` in Yuri's Revenge),
  and F9 loads the newer one. If one quick save is ever
  damaged, the other still holds the save before it. Both keys call the same code as the Save
  and Load buttons, and they run at the same point in the frame, so the files also show up in
  the Load menu as "Quick Save" and "Quick Save 2". F9 also works on the main menu, where it
  loads the newer quick save straight away. The Save menu no longer asks before overwriting a
  save, and no longer shows a "Game saved" box afterwards. This works in Mental Omega too. Its
  CnCNet spawner moves every save into `Saved Games\`, so the quick saves sit there, and F9
  looks in whatever folder the Load menu lists.
- **Mental Omega mission start saves have names.** The game saves each campaign mission as it
  starts and titles the save with the mission name from `MISSIONMD.INI`. Mental Omega launches
  missions through its client, which leaves that name empty, so every mission start save was
  called `[]`. The DLL now takes the name from the client's `INI\BattleClient.ini`, for example
  `[Soviet 01: BLEED RED]`, and falls back to the map file name.
- **Mission start saves load with working controls.** The game writes a mission start save
  while it still holds the brief input lock it takes as a mission begins, and a load restores
  that lock with nothing left to lift it. The mission then runs, but only Esc works, so F9 and
  the scroll keys do nothing. After a load the DLL clears a stored lock that no trigger holds,
  and the game then locks and unlocks input as it does at any mission start.
- **Old quick saves heal themselves.** An earlier build saved on F5 in the middle of a frame,
  after some particles had died but before the game deleted them. Those saves hold leaked
  particles, and once their particle system is gone a later save crashes on load. Before every
  save the DLL now deletes leaked particles and clears pointers to deleted particle systems, and
  a quick load clears any broken pointers it still finds in an older save.
- **Attack move on F.** Press F, and the cursor turns into the red attack move cursor. Click
  the ground and the selection moves there, fighting every enemy on the way. Click an enemy and
  they attack it. Right-click cancels, because it deselects the group as usual. The units'
  order lines are yellow while they attack move. This arms the game's own Ctrl+Shift attack
  move, so it also works in multiplayer. A mixed selection works too: units that can't attack
  move just move. In campaign and skirmish, your units also fight the way newer games do. Stock
  attack move only looks for enemies inside weapon range and walks past anything further away,
  and a unit keeps driving toward the attack move point while it shoots. Now, when nothing is in
  range, a unit also looks as far as Guard Area does (twice its weapon range, at most 16 cells, in
  its own movement zone), chases what it finds while it stays that close, stops at weapon range
  to fight, and goes back to the attack move afterwards. Among the enemies in that reach, each
  unit picks the one closest to the attack move point, not the one closest to itself, so a
  group pushes toward the click instead of splitting up after enemies to the side. A unit that loses its target also resumes
  the attack move instead of stopping, and the Stop key (S) now really ends it.
- **Real hotkey commands.** Quick Save, Quick Load, Game Speed Down, Game Speed Up and Attack
  Move are added to the game's own command list, so they sit in the Keyboard options menu and
  in `[Hotkey]` in `Keyboard.ini` / `KeyboardMD.ini` like any stock command. The game delivers
  their key presses, so none are missed. On the first launch the DLL binds them to F5, F9, `[`,
  `]` and F, and unbinds whatever stock command held those keys (Taunt 1 and Taunt 5 by
  default). Rebind Attack Move in the Keyboard menu, under the same category as Guard. Mental
  Omega reads the same `KeyboardMD.ini` as Yuri's Revenge.
- **Difficulty message.** In a Yuri's Revenge campaign mission, the game prints "Difficulty:
  Easy", "Normal" or "Hard" on the first frame after a mission starts, restarts or loads from
  a save. A restart (Esc, Abort Mission, Restart) reloads the map at the difficulty set in the
  main menu's Game Options, not the one the save was made on, so the message confirms which
  one the mission now runs at.

Pairs with [`hwcursor`](../hwcursor) in this repo, which adds a hardware mouse cursor and
WASD map scrolling, and ships the `dsound.dll` loader this DLL needs.

32-bit, Windows only, matching the game.

## Install

Copy files into your game folder (the one with `gamemd.exe` / `game.exe` in it).

### Any install, vanilla or Syringe

| Copy | From |
| --- | --- |
| `RA2Enhancements.dll` | here |
| `dsound.dll` | [`hwcursor`](../hwcursor) |

The game statically imports DirectSound, so Windows loads `dsound.dll` from the exe's folder
whatever the working directory is. That proxy forwards all 12 exports to the real
`C:\Windows\SysWOW64\dsound.dll`, so **audio is untouched**, then loads this DLL beside it.
The same two files work on Mental Omega, C&C Reloaded and other Syringe mods.

### Uninstall

Delete `RA2Enhancements.dll`. Nothing else depends on it.

## Speed steps

| Step | Speed | Frame rate | Frame length |
| --- | --- | --- | --- |
| 0 | 1.00x (stock) | 30fps | 33.33ms |
| 1 | 1.17x | 35fps | 28.57ms |
| 2 | 1.33x | 40fps | 25.00ms |
| 3 | 1.50x (default) | 45fps | 22.22ms |
| 4 | 1.60x | 48fps | 20.83ms |
| 5 | 1.67x | 50fps | 20.00ms |
| 6 | 2.00x (max) | 60fps | 16.67ms |

You can set `GameSpeedStep` by hand in the ini. The DLL falls back to 3 for an
out-of-range value.

Every step holds one frame length, so the motion stays even. An earlier version faked the
in-between rates by alternating 16.67ms and 33.33ms frames, which gave the right average
fps but juddered badly, because the apparent speed of anything moving swung by 2:1 from
frame to frame. Measured on `game.exe`, scroll speed varied 37.8% under the alternating
scheme and 3.2% once each frame was held to 22.22ms.

**Multiplayer:** the speed keys change how fast the local client paces frames. They do not
touch game logic, units, or the network protocol, but the RA2 netcode does not expect a
client running ahead of its peers. Use the speed keys in single player.

## Compatibility

Verified against Steam Yuri's Revenge 1.001 (`gamemd.exe`) and Red Alert 2 (`game.exe`),
and against Mental Omega via Syringe 0.7.3.0.

The DLL checks the exe it lands in and refuses to patch anything it does not recognise, so
a mismatched build no-ops rather than crashing. Before every write, it compares the bytes in
memory with the exe file on disk. If another mod already changed any site a feature needs,
that whole feature stays off and `campaignspeed.log` names the site. The other features
still install.

## Build

Needs the VS 2022 x86 toolset.

```
build.cmd
```

The script outputs `RA2Enhancements.dll` into `_dist\` and copies it into the game folder
three levels above this folder.

## Source layout

| File | What |
| --- | --- |
| `src/ra2enhancements.cpp` | the install list, run when `dsound.dll` calls `RA2Enhancements_Install` |
| `src/gameprofile.cpp` | game detection and which ini each game reads |
| `src/patch.cpp` | the stub page, and `ForThisGame` in `patch.h`, which picks a table's row for the running exe |
| `../shared/patchguard.cpp` | the log, byte checks, the write guard, and call and jump writes, shared with `hwcursor` |
| `src/gamespeed.cpp` | speed steps, the frame pacer hook, and `ShowGameMessage` for in-game text |
| `src/difficulty.cpp` | the difficulty message after a mission start, restart or load |
| `src/commands.cpp` | the hotkey commands in the Keyboard menu and their default keys |
| `src/quicksave.cpp` | F5 and F9, the main menu quick load, and the pre-save particle cleanup |
| `src/missionsavename.cpp` | the Mental Omega mission name in mission start save titles |
| `src/loadunlock.cpp` | the input lock cleared after a load |
| `src/selectvoice.cpp` | one voice on select-all |
| `src/shiftqueue.cpp` | shift-click queues five |
| `src/healerescort.cpp` | healer escort hooks |
| `src/escort.h` | pairs healers with armed units across the width of the army |
| `src/healertargets.cpp` | your healers skip civilian units when they pick a patient |
| `src/attackmove.cpp` | the Attack Move key, yellow order lines, and the wider attack move search |
| `src/rangedguard.cpp` | lets your spawner units on Guard Area pick targets at weapon range |

`dsound.dll` calls `RA2Enhancements_Install` on the exe's first `GetCurrentThreadId` call, at
the top of WinMain. Syringe has written every mod's hooks by then, and the hotkeys have not
loaded yet. `DllMain` installs nothing.

`InstallPatch` in `../shared/patchguard.cpp` wraps each feature. It collects the feature's writes, checks
each site against the exe on disk, and applies all of them or none. A new feature needs only
a line in the install list and its writes through `WriteCall`, `WriteJmp` or `WriteBytes`.

`IsDebuggerPresent` also tells Mental Omega from stock Yuri's Revenge: both run the same
`gamemd.exe`, but MO always launches through Syringe and reads `RA2MO.ini`.

The hardcoded addresses live in tables at the top of each section, one row per exe. The DLL
confirms the exe by matching bytes at an address nothing else patches, never at a hook site.

Credit: the speed hook sites come from Phobos, `src/Misc/Hooks.Gamespeed.cpp`.

## Licence

MIT, see [`LICENSE`](../LICENSE) at the repo root.

Not affiliated with or endorsed by EA. Red Alert 2 and Yuri's Revenge are EA's trademarks.
This ships no game content, so you need your own copy of the game.

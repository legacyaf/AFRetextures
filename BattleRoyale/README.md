# Battle Royale Prototype (Unreal Engine 5, C++)

A first-person battle royale built entirely in C++. Everything is made at runtime from Unreal's
built-in shapes, so there are no art assets to import: the map, the buildings, loot, bots, zone
and HUD all come from code. Press Play and you get a full match.

> **Status: untested.** This was written without an Unreal Engine install, so it has not been
> compiled or played yet. Expect to fix a few compile errors the first time you build it.

## What's in a match

1. **Warmup.** You spawn on the ground with a pistol. Damage is off. A countdown runs (15 s).
2. **Drop.** Empty seats fill with bots (16 players by default), loot appears, and everyone is
   dropped from the sky at a random spot. Steer the skydive with WASD.
3. **Loot and fight.** Weapons, ammo, med kits and armor lie in buildings, by crate stacks and in
   the open. You hold two weapons. Dead players drop everything they carried.
4. **The zone.** A blue circle shrinks in six phases. Outside it you take damage that ignores armor.
   The minimap shows the current circle (blue) and the next one (white).
5. **Last one standing wins.** The dead spectate (click to switch players). After 12 s the match
   resets to warmup.

### Weapons

| Weapon        | Ammo   | Damage      | Mode       | Notes                                   |
| ------------- | ------ | ----------- | ---------- | --------------------------------------- |
| Pistol        | Light  | 22          | Semi       | Starting weapon in warmup               |
| SMG           | Light  | 15          | Auto       | Fast, inaccurate at range               |
| Assault Rifle | Heavy  | 24          | Auto       | All-rounder                             |
| Shotgun       | Shells | 11 × 9      | Pump       | Brutal up close                         |
| Sniper Rifle  | Sniper | 95 (×2.5 HS)| Bolt       | Scope overlay when aiming               |

Headshots do extra damage. Damage falls off to 60% over the second half of a weapon's range.
Spread grows when moving, jumping or firing fast, and shrinks when crouching or aiming.

### Controls

| Action            | Keyboard / mouse   | Gamepad       |
| ----------------- | ------------------ | ------------- |
| Move / look       | WASD / mouse       | Sticks        |
| Fire / aim        | LMB / RMB          | RT / LT       |
| Jump              | Space              | A             |
| Sprint            | Left Shift (hold)  | L3            |
| Crouch (toggle)   | Ctrl or C          | R3            |
| Reload            | R                  | X             |
| Pick up           | E or F             | B             |
| Weapon 1 / 2      | 1 / 2              |               |
| Switch weapon     | Mouse wheel or Q   | Y             |
| Spectate next     | LMB or Space (dead)| RT or A       |

## Getting it running

You need **Unreal Engine 5.4 or newer** (from the Epic Games Launcher) and a C++ compiler:
Visual Studio 2022 with the "Game development with C++" workload on Windows, or Xcode on macOS.

1. Copy this `BattleRoyale` folder somewhere outside this repository if you like (it is self-contained).
2. Right-click `BattleRoyale.uproject` and pick **Generate Visual Studio project files**.
   If your engine is not 5.5, first pick **Switch Unreal Engine version...** and choose yours.
3. Open `BattleRoyale.sln`, set the configuration to **Development Editor**, and build.
   (Or just double-click the `.uproject` and say yes when it offers to build the module.)
4. The editor opens on an empty map. Press **Play**. The arena is generated when the game starts,
   so the viewport stays empty until then.

**Multiplayer test:** in the Play dropdown set *Number of Players* to 2 or more and *Net Mode* to
*Play As Listen Server*. Humans take seats first and bots fill the rest. Each match needs at least
`MinHumanPlayersToStart` humans before the countdown runs.

**Using your own level:** create a level, add a floor and lighting, set
`bAutoGenerateArena=False` in `Config/DefaultGame.ini`, and place `BR Loot Spot` actors where
items should appear. Players drop from `DropHeight` over a square of `MapHalfExtent`.

## Tuning

Most numbers can be changed in `Config/DefaultGame.ini` without recompiling: player count, bots,
warmup and post-match time, map size, drop height, map seed, loot density and every zone phase.
Weapon stats are in `Source/BattleRoyale/Game/BRTypes.cpp`.

## How the code is laid out

```
Source/BattleRoyale/
  Game/     BRGameMode       match flow, bots fill, loot, eliminations, spectating, reset
            BRGameState      phase, players alive, zone pointer, kill feed (replicated)
            BRPlayerState    kills, alive, placement
            BRPlayerController  input mapping context, spectate input
            BRInput          all Enhanced Input actions and key bindings, built in code
            BRTypes          enums, weapon stat table, zone phase struct
  Player/   BRCharacter      first-person body, view model, input, damage, death, skydive
            BRCharacterMovement  predicted sprint and skydive fall
            BRHealthComponent    health + armor
  Weapons/  BRWeaponComponent    two slots, reserve ammo, hitscan firing, reload, switching
            BRTracer         client-only bullet tracers
  World/    BRArenaGenerator procedural map from a replicated seed (instanced meshes)
            BRZone           shrinking circle, zone damage
            BRPickup         floating loot
            BRLootSpot       placeable loot marker for hand-made levels
  AI/       BRAIController   bots: loot, fight, flee the zone (no navmesh needed)
  UI/       BRHUD            canvas HUD: crosshair, vitals, ammo, minimap, kill feed, scope...
```

Multiplayer is server-authoritative. Clients predict their own shots (tracers, ammo, recoil) and
send shot directions to the server. The server checks fire rate, ammo and the shot's origin, runs
the traces and applies damage. Sprint goes through the character movement's saved moves so it is
predicted without corrections. The zone replicates only each stage's start, end and timing, and
every machine animates the circle itself. The map replicates only its seed.

## Known gaps / next steps

- **Placeholder art.** Bodies are a cylinder and a sphere, guns are boxes. Swap in skeletal meshes
  and animations on `ABRCharacter`, and real gun models on the view model and world gun.
- **No sound.** Add `USoundBase` fields to `FBRWeaponStats` and play them in `PlayShotFX`.
- **Zone wall** is drawn with debug lines, which do not appear in Shipping builds. Make a
  translucent material and assign it to `ABRZone::WallMaterial` (via a Blueprint subclass) for a
  real wall.
- **No lag compensation.** Hits are checked against where targets are on the server now, so at
  high ping you need to lead a little.
- **Bots** steer directly with no navmesh. They handle open ground well and doorways less well.
- **No main menu, lobby or matchmaking.** Use `open <map>?listen` and `open <ip>` from the console,
  or the Play-In-Editor network settings, to test.
- Ideas: vehicles, inventory with attachments, healing items with use time, team modes,
  a flight path instead of random drops, a real terrain heightmap.

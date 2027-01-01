# Pokémon Emerald Rumble (`v0.9-beta`)

Full cartridge-slot rumble support for **Pokémon Emerald**, built from the `[pokeemerald` decompilation](https://github.com/pret/pokeemerald). Designed primarily for the **Analogue Pocket** running the **OpenFPGA GBA core** with a **Nintendo DS Rumble Pak** in the cartridge slot, with a standard-header build also included for emulators and compatible flashcarts.

> **Status:** `v0.9-beta` — Feature-rich and ready for a full playthrough. Your existing vanilla Pokémon Emerald battery saves (`.sav`) are compatible, and both 128 KB Flash saving (`FLASH1M_V103`) and the Real-Time Clock (`SIIRTC_V001`) remain fully intact.

---

## Features

### Battle & Move Choreography
- **40 Hand-Choreographed Signature & High-Power Moves:** Frame-synced hit pulses, charge-ups, silence gaps, and climactic impacts with **zero animation frame drift** vs. retail Emerald — including *Thunder*, *Thunderbolt*, *Blizzard*, *Hyper Beam*, *Ice Beam*, *Fire Blast*, *Flamethrower*, *Hydro Pump*, *Psychic*, *Rock Tomb*, *Leaf Blade*, *Volt Tackle*, *Blast Burn*, *Hydro Cannon*, *Frenzy Plant*, *Meteor Mash*, *Dragon Claw*, *Overheat*, *Psycho Boost*, *Luster Purge*, *Mist Ball*, *Eruption*, *Water Spout*, *Sacred Fire*, *Aeroblast*, *Solar Beam*, *Explosion*, *Self-Destruct*, *Dynamic Punch*, *Zap Cannon*, *Guillotine*, *Horn Drill*, *Sheer Cold*, *Sky Uppercut*, *Hyper Voice*, *Blaze Kick*, *Sludge Bomb*, *Shadow Ball*, *Rock Slide*, and *Megahorn*. (*Earthquake* runs continuous 100% MAX strength.)
- **Dynamic Power Scaling & Critical Hits:** Attacks scale PWM motor strength (`33%` / `50%` / `80%` / `100%`) based on move power and damage dealt. Critical hits boost active hits to full strength, and **One-Hit KOs** rumble continuously while the HP bar drains.
- **Multi-Hit Moves:** Punchy per-hit impact taps on every strike (*Bullet Seed*, *Fury Swipes*, *Pin Missile*, *Rock Blast*, *Double Kick*, *Bonemerang*, *Triple Kick*, etc.).
- **Poké Balls, Switching & Fainting:**
  - Strong send-out burst when your Pokémon leaves its Poké Ball; light rumble when switching.
  - Wild Pokémon appearances scale rumble intensity by species strength & level.
  - Poké Ball throws rumble on each ground bounce, shake, and capture click.
  - Medium rumble when your Pokémon faints; self-inflicted damage (confusion / recoil) scales by HP lost.
- **HP Warnings (Player Side Only):**
  - **Yellow HP:** Gentle periodic pulse that pauses cleanly during attacks and waits until your Pokémon has entered battle.
  - **Red HP:** Full-strength pulse locked directly to the low-HP audio beep cadence.
- **Status Afflictions & Weather:**
  - Distinct, animation-synced rumbles for **Poison** (in-battle & overworld poison step ticks), **Burn**, **Paralysis**, **Freeze**, **Sleep**, **Confusion**, and **Infatuation**.
  - Synced **Sandstorm** gusts, **Hail** pelts, light **Rain** patter, and weather chip-damage impacts.

### Story Cutscenes & Boss Intros
- **Global Camera Shakes:** Automatic amplitude-scaled rumble during earthquakes and major story events (Groudon & Kyogre awakenings, Sootopolis clash, Mirage Tower, Sky Pillar, Regi chambers, Jagged Pass, Navel Rock).
- **Signature Scenes:** Opening moving van ride, Rayquaza descent cutscene, Mt. Chimney Cable Car clicks, Egg Hatching (escalating cracks + hatch burst), Evolution flashes, Hall of Fame reveals & applause, and Title Intro legendary roars.
- **Selective Battle Intros:** Legendary boss intros (Groudon, Kyogre, Rayquaza, Regirock, Regice, Registeel), Team Magma / Team Aqua logos, Battle Frontier transitions, and Trainer `[!]` spotted alerts. *(Regular wild/route battles, Gym Leader intros, and Elite Four/Champion mugshots stay quiet so rumble doesn't feel spammy.)*

### Overworld, HMs, Gyms & Environment
- **HMs:** **Cut** (tree slicing), **Strength** (boulder pushes), **Rock Smash**, **Fly** (takeoff & landing), **Dig** (normal & Braille seal), **Dive**, and **Waterfall**.
- **Exploration & Traps:** Bicycle movement texture, ledge-jump landings (timed to touchdown), **Fishing Bites** (*"Oh! A bite!"*), cracked-floor falls, Lavaridge Gym geyser launches, Sootopolis Gym ice cracks/breaks, Birth Island Deoxys triangle shatter, overworld thunderstorms, and Pokémon Center healing (ball placements + 5-chime melody sync!). *(Wall bumps are intentionally left off.)*

### Battle Frontier, Contests & Minigames
- **Battle Frontier & Battle Tent:** Battle Arena / Verdanturf Battle Tent 3-turn judging stamps & verdict slam, Battle Pyramid light-radius expansion, and Battle Pike status traps.
- **Pokémon Contests:** Move appeals, crowd hearts, and boos.
- **Minigames:** Berry Blender (`PERFECT` / `GOOD` / `MISS`), Mauville Game Corner Slots (reel stops, wins, 777 jackpots, ReelTime explosion), Roulette (ball pocket bounces & wins), and Safari Zone (ball throws/bounces + time-up buzz).

---

## Which Patch Should I Use?

Download the patches from the **Releases** page:

| Patch File | Target Platform | Header Game Code |
| :--- | :--- | :--- |
| `pokeemerald_rumble_openFPGA_V49E.ips` | **Analogue Pocket (OpenFPGA GBA core)** with a DS Rumble Pak in the cartridge slot | `V49E` (*Drill Dozer* ID — required by OpenFPGA to enable cartridge-slot rumble) |
| `pokeemerald_rumble_standard_BPEE.ips` | **Emulators (mGBA, etc.)** and **flashcarts** (e.g., EZ-Flash Omega DE / InsideGadgets rumble carts) that support rumble natively | `BPEE` (original retail Emerald header) |

---

## Required Base ROM

Apply the `.ips` patch to a **clean, unmodified** US/Europe Pokémon Emerald ROM:

- **ROM:** `Pokemon - Emerald Version (USA, Europe).gba` (`16,777,216` bytes)
- **SHA-1:** `f3ae088181bf583e55daf962a92bb46f4f1d07b7`

---

## Installation Instructions

### Step 1: Patch Your Clean ROM
Use any standard IPS patcher:
- **Web (easiest):** [Rom Patcher JS](https://www.marcrobledo.com/RomPatcher.js/)
- **Desktop:** [Floating IPS (Flips)](https://github.com/Alcaro/Flips) or Lunar IPS

1. Select your clean `Pokemon - Emerald Version (USA, Europe).gba` ROM.
2. Select either `pokeemerald_rumble_v7_openFPGA_V49E.ips` (Analogue Pocket) or `pokeemerald_rumble_v7_standard_BPEE.ips` (Standard/Emulator).
3. Apply the patch and save the resulting `.gba` file.

---

### Option A: Analogue Pocket (OpenFPGA) Setup
1. Patch your clean ROM using **`pokeemerald_rumble_v7_openFPGA_V49E.ips`**.
2. Copy the patched `.gba` ROM onto your Pocket's SD card in:
   ```
   /Assets/gba/common/
   ```
   *(If bringing over an existing retail Emerald `.sav`, copy it to `/Saves/gba/common/` and give it the exact same filename as your patched `.gba` ROM.)*
3. Insert a **Nintendo DS Rumble Pak** (or GBA rumble cartridge such as *Drill Dozer* / InsideGadgets rumble cart) into the Analogue Pocket's cartridge slot.
4. Launch the **openFPGA GBA** core (`spiritualized1997/openFPGA-GBA`) and run the patched ROM from your SD card.
5. In-game, make sure **Options → Battle Scene** is set to **ON** so move-synced battle rumbles play during attack animations.

---

### Option B: Standard / Emulator / Flashcart Setup
1. Patch your clean ROM using **`pokeemerald_rumble_v7_standard_BPEE.ips`**.
2. **Emulators (e.g., mGBA):**
   - Load the patched `.gba` ROM.
   - Make sure rumble / Game Boy Player rumble output is enabled for your controller in **Tools → Settings → Controllers**.
3. **Flashcarts (EZ-Flash Omega Definitive Edition, InsideGadgets Rumble Cart, etc.):**
   - Copy the patched `.gba` ROM to your flashcart and enable Rumble / Mode B (if applicable on your cart) per your flashcart's instructions.
   - Because this build uses standard GBA GPIO bit 3 (`0x080000C4`) with full SII RTC coexistence, both rumble and real-time clock events work together.
4. In-game, keep **Options → Battle Scene** set to **ON**.

---

## Important Notes & Compatibility

- **Not stackable with other ROM hacks:** Because this project is compiled from the `pokeemerald` decompilation, the `.ips` patch **only works on a clean vanilla Pokémon Emerald (USA, Europe) ROM**. Stacking it on top of other Emerald ROM hacks (such as *Emerald Seaglass*, *Inclement Emerald*, etc.) in either order will fail or crash.
- **For `pokeemerald` ROM Hack Developers:** Want to add this rumble engine to your own `pokeemerald`-based hack? Grab `pokeemerald_rumble_v0.9-beta.patch` (based on `pokeemerald` commit `5a3fc2a61b6f355f8144eb0aaa35b1bd90a54733`) and apply it directly to your source tree:
  ```bash
  git apply pokeemerald_rumble_v0.9-beta.patch
  ```
- **Battle Scene Option:** If battle move animations aren't playing (or move rumbles feel cut short), double-check that **Battle Scene** is set to **ON** in the in-game Options menu.

---

## Feedback & Bug Reports

This is a **beta release (`v0.9-beta`)**, and I'd love your feedback before locking in `v1.0`! Please open a GitHub Issue or comment with:
- **What hardware/setup you tested on** (Analogue Pocket + DS Rumble Pak, EZ-Flash Omega DE, InsideGadgets cart, mGBA + controller, etc.).
- **Rumble feel & strength tuning** — Anything that feels too strong, too weak, too long, or slightly off-beat.
- **New moments you'd love rumble added to** — Specific moves, cutscenes, puzzles, or Frontier facilities.
- **Any bugs or save/RTC issues** — Include where it happened and whether you used `V49E` or `BPEE`.

---

## License & Disclaimer

The original rumble driver (`src/rumble.c`, `include/rumble.h`), helper scripts, and patch files in this repository are released under the **MIT License**.

*Pokémon and Pokémon Emerald are trademarks of Nintendo, Creatures Inc., and GAME FREAK inc. This repository contains only original patch code and contains no copyrighted ROMs or game assets.*

# Mega Man X4 – Nintendo 64 Native Port

**An independent clean-room homebrew & systems engineering project**

> **Legal & Clean-Room Notice:** This repository contains **zero copyrighted Capcom assets, ROMs, ISOs, or original source code**. Building this project requires supplying your own legally obtained retail PlayStation copy of *Mega Man X4*, which is verified and unpacked locally at build time.

---

## About the Project

This project brings *Mega Man X4* (originally released on PlayStation) to the **Nintendo 64** through a native C/C++ implementation rather than emulation. The goal is to recreate the game's core gameplay, physics, and presentation while adapting its rendering, memory streaming, and asset pipelines specifically for N64 hardware using **libdragon** and **RDPQ**.

### Engineering Overview
I built the initial playable AI assisted prototype in 30 days using an iterative, clean-room engineering pipeline:
1. **Core Physics & State Machines:** Started with a primitive physics box and N64 controller polling, then implemented X and Zero's movement, dash-jump state machines, and buster/saber charge-shot hitboxes using decoupled test sprites.
2. **Retail Disc Asset Extraction:** Reverse-engineered Capcom's PS1 disc layout, dynamic VRAM sprite-streaming behavior, and `.ARC`/FMV structures to build automated extraction utilities that pull poses, palettes, and stage geometry directly from legal retail media.
3. **Hardware-Isolated Debugging:** Built custom frame-stepping animation debuggers and standalone RDP diagnostic ROMs to isolate transparency compositing, attachment stacks, and fillrate performance for validation on real N64 hardware.
4. This is partially vibe coded, AI assisted with tons of research done on the sozud decomilation of Mega Man X4 based on the Sony Playstation and Sega Saturn ports, tons of trial and error and a lot has been figured out how to render the game on actual N64 silicon

---

## Target Platform & Tech Stack

- **Platform:** Nintendo 64 (Native Execution)
- **SDK / Graphics:** `libdragon` & `RDPQ`
- **Asset Tooling:** Custom Python extractors & converters (`.ARC`, VRAM/CLUT, STR/XA FMV)
- **Target Milestone:** 2027

---

## Development Status

**Early Development – Active Hardware Validation Phase**

* **Implemented in Prototype:** Title screen sequence, Intro Stage (Sky Lagoon) scrolling and collision, X & Zero movement/combat state machines, hit detection, and destructible barriers, damage HUD, character select.
* **Current Focus:** Real-silicon RDP validation via **SummerCart64** to resolve hardware-specific transparency compositing, object-local palette flashes, and title transition timing.
* **Note:** This project is experimental and is not yet a completed or publicly playable release.

---

## Repository Structure

* `/src` — Native N64 runtime, character state machines, stage collision, and `rdpq` rendering code.
* `/scripts` — Build automation, retail disc verification, and asset conversion pipelines.
* `/tools` — Reverse-engineered `.ARC` unpackers, VRAM/CLUT inspectors, and FMV utilities.
* `/sprite debug` — Standalone frame-stepping animation debuggers and RDP diagnostic test ROMs.
* `/docs` — Engineering development reviews, technical findings, and hardware test roadmaps.

---

## Project Philosophy

Rather than brute-forcing PlayStation GPU behavior, this project approaches the Nintendo 64 as its own distinct hardware architecture—respecting its 4 KB TMEM cache, RDRAM bandwidth, and RDP combiner/blender pipeline while preserving the authentic feel and responsiveness of the original game.

## Implemented features as of 12/27/26

* Native N64 implementation using libdragon.

* Sky Lagoon stage rendering and scrolling.

* Independent 60 Hz gameplay simulation.

* X and Zero basic movement.

* Wall sliding, wall jumping, dashing and slope collision.

* Normal X buster shooting and charge mechanics.

* Destructible stage objects and explosion effects.

* Moving searchlights.

* Experimental glass transparency.

* Rendering optimizations

* Triple buffering. (was a significant FPS boost)

* CI4 texture-region residency.

* Efficient TLUT rebinding.

* Single-pass texture-region planning.

* Indexed visible-tile traversal.

* Phase-bounded terrain traversal.

* Static texture fast path.

* Real-hardware testing

* Tested on original Nintendo 64 hardware using SummerCart and Expansion Pak.  (This helped advance the project even further, along with cleaning up dead code and merging code together)

* Historical optimized gameplay captures averaged approximately 38.8 FPS, with lighter stationary scenes reaching approximately 60 FPS.

* Performance varies by scene and workload.

* Latest searchlight and experimental glass effects show no noticeable performance loss during user hardware testing; quantitative validation remains pending.

* Sky Lagoon completion part 1 90%

* searchlights working

* transparent glass partially working

* Expansion Pak support (8 MB required).

* Native title screen and character selection.

* Normal X, Fourth Armor X and Zero with fouth armor needing more work

* Destructible stage objects and explosion effects.

* Train Soldier enemy implementation.

* Player health, contact damage, knockback and death.

* Corrected Zero damage collision.

* Corrected health bar rendering.

## Current development priorities

Glass blending accuracy.

Enemy behavior and combat.

## Known issues

* Normal X hurt animation artwork requires further PS1 runtime verification.

* Damage palette flashing requires further investigation.

* Stage rendering performance requires optimization.

* Gameplay and level implementation remain incomplete.



## Defered features

Sound effects and music.

more levels

bosses

Title screen completion.

Final presentation polish.

---

## Disclaimer

This is an independent, non-commercial fan and technical research project and is not affiliated with, endorsed by, or sponsored by Capcom or Nintendo. All original intellectual property, trademarks, and game assets belong to their respective owners.

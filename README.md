# Mega Man X4 – Nintendo 64 Native Port
# Scheduled release date June/July 2027.

**An independent, AI-assisted homebrew and systems engineering project**

> **Asset and Legal Notice:** This project is designed to require a legally obtained retail PlayStation copy of *Mega Man X4*. Original game assets are extracted and converted locally rather than distributed with the project.

---

## About the Project

This project aims to bring *Mega Man X4*, originally released on PlayStation and Sega Saturn, to the Nintendo 64 through a native implementation rather than emulation.

The goal is to recreate the original gameplay, physics, animation and presentation while adapting the rendering, memory management and asset pipelines specifically for Nintendo 64 hardware using **libdragon** and **RDPQ**.

### Engineering Overview

The initial playable, AI-assisted prototype was developed in approximately 30 days through iterative research, implementation and testing.

- **Physics and State Machines:** Development began with a primitive physics box and N64 controller polling, progressing to character movement, dash-jumping, collision and combat.
- **Retail Disc Asset Extraction:** Research into PlayStation disc structures, `.ARC` archives, dynamic VRAM uploads and CLUT palettes enabled automated extraction and conversion of game resources.
- **Reverse Engineering:** Development references existing Mega Man X4 decompilation research, including the Sozu project, alongside independent technical investigations.
- **Hardware-Isolated Debugging:** Custom animation debuggers and diagnostic ROMs isolate rendering, transparency, sprite composition and performance issues.
- **AI-Assisted Development:** AI coding tools assist with implementation, debugging, research and code review, supported by manual gameplay verification and original hardware testing.
  Development moving at a much more rapid pace now by cleaning up and fixing broken code

---

## Target Platform and Technology

| Component | Technology |
|---|---|
| Platform | Nintendo 64 — native execution |
| Memory | 8 MB Expansion Pak required |
| SDK | libdragon |
| Graphics | RDPQ |
| Runtime | C/C++ |
| Asset tooling | Python |
| Hardware testing | Original N64 with SummerCart64 |
| Target milestone | 2027 |

---

## Development Showcase — December 2026

[![Watch the Mega Man X4 Nintendo 64 Development Showcase](https://img.youtube.com/vi/-0H0fkSmdoY/0.jpg)](https://www.youtube.com/watch?v=-0H0fkSmdoY)

Click the thumbnail above to watch the latest development footage on YouTube.


## Development Screenshots

### Title Screen
![Title Screen](title%20screen.png)

### Character Selection
![Character Selection](player%20select.png)

### Transparency Effects
![Transparency Effects](trasnparency_effect.png)

### Running on Real Nintendo 64 Hardware
![Real Hardware](real%20hardware.jpeg)

*Work in progress — December 2026.*


## Development Status

**Early development — playable prototype and active hardware validation**

Last updated: December 28, 2026.

The project currently supports a playable portion of Sky Lagoon, including character selection, movement, combat, stage collision, environmental effects and initial enemy behavior.

This is an experimental development project, not a completed or publicly playable release.

### Implemented Gameplay Features

- Native title screen sequence and character selection.
- Normal X, Fourth Armor X and Zero, with Fourth Armor requiring additional development.
- Independent 60 Hz gameplay simulation.
- Walking, jumping, dashing and dash-jumping.
- Wall sliding and wall jumping.
- Terrain and slope collision.
- Normal X Buster shooting and charge mechanics.
- Zero Saber combat.
- Destructible stage objects and explosion effects.
- Initial Train Soldier enemy implementation.
- Player health, contact damage, knockback and death.
- Corrected Zero damage collision.
- Corrected health bar rendering.
- sound samples are slowly being implemented.

### Stage and Environmental Features

- Sky Lagoon stage rendering and scrolling.
- Moving searchlights.
- Alpha channel on the see through glass
- Experimental glass transparency.
- Destructible environmental barriers.
- Estimated 90% completion of the initial Sky Lagoon section, excluding deferred features and remaining polish.
- Optimized timing on X for walk and jump dash, needs some more polishing in further development

### Rendering and Performance Optimizations

- Triple buffering.
- CI4 texture-region residency.
- Efficient TLUT rebinding.
- Single-pass texture-region planning.
- Indexed visible-tile traversal.
- Phase-bounded terrain traversal.
- Static texture fast paths.
- Removal of obsolete debugging code and consolidation of repeated logic.

### Original Hardware Testing

The project has been tested on original Nintendo 64 hardware using SummerCart64 and the Expansion Pak.

Historical optimized gameplay captures averaged approximately **40-50 FPS**, with lighter stationary scenes reaching approximately **60 FPS**.

Performance varies depending on scene complexity and rendering workload. Recent searchlight and experimental glass effects showed no noticeable performance regression during manual hardware testing, although quantitative validation remains pending.

The gameplay simulation operates independently of rendering performance.

---

## Current Development Priorities

- Improve stage rendering performance.
- Expand enemy behavior and combat.
- Resolve remaining character animation discrepancies.
- Continue original hardware validation alongside porting.
- Improve code maintainability and reduce technical debt.

## Known Issues

- Damage palette flashing requires further investigation.
- Glass transparency is mostly implemented.  It uses a alpha channel to replicate transparency, using the correct effect on Nintendo 64 causes slowdown due to the way it renders
- Fourth Armor X requires additional development.
- Enemy behavior and level implementation remain incomplete.

## Deferred Features
- Text boxes 
- Additional stages.
- Boss encounters.
- Title screen completion.
- Final presentation polish.

---

## Repository Structure

| Directory | Purpose |
|---|---|
| `/src` | Native runtime, character state machines, collision and rendering |
| `/scripts` | Build automation, disc verification and asset conversion |
| `/tools` | ARC extraction, VRAM/CLUT inspection and FMV utilities |
| `/sprite debug` | Animation debuggers and rendering diagnostic tools |
| `/docs` | Engineering research, technical findings and development roadmaps |

---

## Project Philosophy

Rather than brute-forcing PlayStation GPU behavior, this project treats the Nintendo 64 as a distinct hardware architecture.

Development focuses on respecting the N64's 4 KB TMEM capacity, RDRAM bandwidth and RDP combiner/blender pipeline while preserving the authentic gameplay and responsiveness of the original game.

The project also serves as a technical exploration of retro console development, reverse engineering, native ports and AI-assisted software engineering.

---

## Disclaimer

This is an independent, non-commercial fan and technical research project. It is not affiliated with, endorsed by or sponsored by Capcom or Nintendo.

All original intellectual property, trademarks and game assets belong to their respective owners.

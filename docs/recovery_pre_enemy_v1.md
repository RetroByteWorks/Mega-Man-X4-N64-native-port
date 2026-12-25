# Pre-enemy recovery milestone

This public-safe milestone records the recovered pre-enemy native N64 source
baseline. It transfers source code, host regression tests, build scripts and
engineering rules without publishing ROMs, ELF/DFS files, extracted disc
data, proprietary assets or private archives.

The milestone preserves the pre-enemy boundary: no enemy runtime, enemy pool,
Train Soldier assets or enemy-specific gameplay integration is included.

The accepted private validation artifact remains outside this public
repository. Its user-confirmed behavior was the moving-landing animation
correction. Public validation should use locally supplied, legally obtained
inputs and should not commit generated binaries.

## Transferred components

- Native runtime source under `src/`.
- Host regression tests under `tests/`.
- Public-safe build and validation tools under `tools/`.
- The locked development profile in `Makefile`.
- Sanitized engineering rules in `AGENTS.md`.

## Build boundary

The N64 build requires a local libdragon installation and locally supplied
asset/stage inputs. Proprietary disc-derived archives, converted assets and
runtime filesystem content are intentionally external and are not part of
this repository. `STG0_LAYOUT_SOURCE` and `STG0_BACKGROUND_SOURCE` default to
`external/stage_layouts.c` and `external/background.c`; set them to authorized
local copies when regenerating the stage.

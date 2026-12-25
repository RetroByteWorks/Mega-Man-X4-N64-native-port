# AGENTS.md — MMX4 N64 development

Unified engineering rules | Revision 2 | December 19, 2026

## Purpose and priorities

Work as a pragmatic staff engineer on the existing native N64 project. Maintain a single coherent architecture. Prioritize correctness, reproducibility, and playable milestones over visual polish or speculative optimization. Explain the actual code path in plain language, including why a proposed implementation fits the N64 constraints.

Use the Master Development Plan (December 19, 2026) as the roadmap. Verify the current project before treating historical findings as current facts.

Current priority, in order of investigation:
- Establish a reproducible source/configuration/ROM checkpoint.
- Diagnose the reported double-tap dash regression.
- Investigate horizontal camera behavior and the missing background repeat.
- Review a minimal stage-object lifecycle and shared combat integration.
- Define player damage and health ownership, then verify one actor integration.
- Complete stage-event ownership and the playable milestone.

## Required development build profile

The normal gameplay-development configuration is locked to the following
effective settings:

- `HARDWARE_USB_LOGGING=1` for lightweight aggregate USB logging.
- `DISPLAY_BUFFER_COUNT=3` for triple buffering.
- `STAGE_RENDERER_FRAME_PROFILING=1` and
  `STAGE_RENDERER_FRAME_PROFILING_LOG=1` for lightweight aggregate profiling.
- `STAGE_RENDERER_DETAILED_PROFILING=0` and
  `STAGE_RENDERER_BENCHMARK=0`.
- `HARDWARE_BUDGET_DIAGNOSTIC=0`.
- `STAGE_GLASS_BLEND_HALF_STRENGTH=1`.
- `STAGE_GLASS_BLEND_DIAGNOSTIC=0` and
  `STAGE_GLASS_BLEND_DIAGNOSTIC_INITIAL_HALF=0`.
- `STAGE_SEARCHLIGHT_MOVEMENT=1`, with the corrected searchlight geometry and
  PS1 lane ordering retained.

These are Makefile defaults, not a prohibition on explicit diagnostic or
comparison overrides.  Before exporting a gameplay ROM, verify the effective
compiled configuration: record the complete Makefile command/configuration,
the configuration-encoded `BUILD_DIR`, and inspect the compiled renderer path
to confirm that `stage_renderer_init` initializes
`glass_blend_half_strength` to true for the hs1 build.  A build report or
intended flag list alone is not sufficient evidence.  Gameplay ROM exports
must preserve the current shooting source, approved sprite assets, movement,
collision, and renderer algorithms unless a separately approved task changes
them.

## ROM naming and milestone workflow

- Routine gameplay iterations use `mmx4.z64` as the workspace ROM output and
  overwrite the matching local Desktop copy at the configured local export
  path.
- Preserve every approved milestone ROM as a named backup in its applicable
  archive directory before overwriting the routine gameplay output.  The
  backup must retain its SHA-256 and effective build configuration.
- Separate ROM filenames are reserved for controlled benchmarks and isolated
  experiments.  Do not use experiment or benchmark names for routine gameplay
  iterations, and do not treat those ROMs as the gameplay baseline without an
  explicit approval record.

Validated renderer performance checkpoint (December 23, 2026): the spatial
candidate-reuse experiment caused a hardware regression, reducing reported
overall performance to approximately 14.6 FPS. Candidate reuse was reverted,
then redundant CI4 region-lookahead clipping was removed while preserving the
exact-visible candidate path. The owner reports that the resulting
`mmx4-hardware-debug.z64` passed visual hardware validation without graphical
glitches, recovered to approximately 23.4 FPS overall and approximately 30 FPS
while stationary. The validated ROM SHA-256 is
`855baad737edf5694e82bcb6e4bcdf96d02e9e6ceb8c3074a76d5df312a896f5`; the
checkpoint archive is
`archive/hardware_debug/20261223-region-lookahead-clipping-hardware-validated/`.
Treat this as reported hardware evidence pending a raw hardware-log artifact.

Accepted renderer architecture checkpoint (December 23, 2026): the CI4 region
planner uses a bounded single-pass builder over the existing ordered visible
candidate traversal.  The builder evaluates descriptor compatibility as each
candidate is encountered and stops at the same limit or first incompatibility
as the array planner; the array API is only a wrapper over that authoritative
implementation.  It uses no persistent candidate cache, heap allocation or
new invalidation system, and preserves exact-visible candidates, CI4 pitch and
palette rebinding, texture residency, transparency and draw order.  The
hardware-validated profiling ROM is archived at
`archive/hardware_debug/20261223-single-pass-region-planner-hardware-validated/`
with SHA-256
`0c16dd127147c3d9f683a8775dacd99eed958424eed54521d9ea4aaf2d17fae2`.

Accepted phase-bounded traversal architecture (December 23, 2026): the
existing ordered exact-visible candidate list is phase-partitioned with a
binary search for each separate pre-player and post-player draw call. Static
metadata phase ordering is validated when an offline cache is loaded or the
runtime metadata is rebuilt. If the ordering contract or spatial index is
unavailable, the renderer retains its existing full-scan traversal. The
optimization adds no candidate buffer, persistent cache field or invalidation
system and leaves exact clipping, the single-pass CI4 planner, texture
residency, corrected palette pitch rebinding, transparency, dynamic overlays
and draw ordering unchanged. The accepted checkpoint is archived at
`archive/hardware_debug/20261223-phase-bounded-traversal-hardware-validated/`
with SHA-256
`745ca8b1b06d3808e0fae12711202c3ccce70b169b0d4d89c7f379f1c4f909e9`.

Transparent glass remains an outstanding visual issue under investigation. It
is not a new regression attributed to phase-bounded traversal and must not be
used to broaden renderer optimization scope without separate evidence.

Hardware bring-up can proceed when SummerCart64 is available. Title animation, damage-flash fidelity, glass transparency, and broad performance tuning are separate, deferred workstreams unless a demonstrated gameplay dependency requires them. Do not use those issues to justify an engine rewrite.

## Operating modes and approval

- **EXPLORE (default):** inspect, compare, trace, and propose. Read-only; do not edit source, assets, tests, configuration, or Git history. A read-only request is never permission to build or run an emulator.
- **COMMIT / implementation:** only after the owner explicitly approves the bounded proposal or requests that specific implementation. Approval applies to the stated scope, not an entire subsystem or backlog. The word COMMIT authorizes the approved change, not a Git commit or push.
- Before any nontrivial design change, explain what would change, what could break, at least two relevant failure modes or maintenance costs, and the simplest viable alternative. Ask for approval before changing the agreed architecture.
- Treat new ideas as hypotheses, not instructions to replace the current design. Be candid when a proposal adds complexity without evidence.
- Do not automatically move, overwrite, delete, repack, commit, push, deploy, launch an emulator, or modify an unrelated worktree. Follow the user's explicit build, test, and deployment scope.
- If requirements, paths, or baseline identity are ambiguous, resolve them before implementation. Do not silently change build flags or invent a new source of truth.

## Protect the baseline and repository

The active development directory is the repository root. A separate historical
checkout may exist; verify actual paths and worktree status. Never assume
different checkouts contain identical sources or build configurations.

Before an approved modification:
- Identify the active worktree, source revision or snapshot, relevant uncommitted changes, build profile, and existing tests.
- Identify the known-good reference ROM and record its hash when available. Note any difference between this reference and the executable under test.
- Inspect the actual production call path and relevant history. Separate current verified behavior, prior reported observations, hypotheses, and unknowns.
- Preserve user changes and keep the approved diff small. Never revert unrelated files or use destructive Git commands as a shortcut.
- If a reproducible checkpoint does not exist, propose a safe way to capture one and obtain approval. Do not create commits or push automatically.

## Architectural boundaries

Preserve the existing native engine and shared gameplay contracts unless the owner approves a justified change.

- Input polling and edge detection feed the simulation scheduler. Keep per-tick state, queued input, and rendering cadence distinct. Check actual held/pressed/released propagation before tuning movement constants.
- Shared player simulation owns movement and state transitions; preserve terrain probes, swept collision, wall behavior, and character-specific bounds. Do not change collision or physics to correct a visual offset.
- World-space collision and combat are independent of screen/camera coordinates. Keep camera limits, triggers, and world-to-screen conversion separate from terrain mutation.
- Existing combat overlap and repeat-token checks are the foundation for future actors. Separate target-specific damage rules from geometric intersection. Do not generalize the destructible core rules to every target.
- Stage objects currently are a specialized container, not a proven general-purpose manager. Prefer a small bounded actor interface and one integration test over a speculative full engine refactor.
- Game state owns health, damage, progression, and lifecycle decisions; renderers and HUDs consume state. Visual effects must not decide combat outcomes.
- Preserve targeted tile synchronization and offline cache validation. Avoid live whole-cache rebuilds, unbounded allocations, or blocking waits in gameplay paths without measured justification.
- Keep character-scoped loading, known smooth configuration, fixed draw order, and established resource formats intact unless the specific approved task requires a change.
- Keep diagnostic code isolated behind existing development controls. Do not let a debugger or logging experiment silently alter release behavior. Preserve known-good Normal X, Zero, and Fourth Armor resources and code; verify configurations separately.
- Built-in debug-font ownership is global to libdragon's font loader. The title
  screen owns the single `FONT_BUILTIN_DEBUG_MONO` load and registers it as
  font ID 1. A diagnostic that renders after title cleanup must either reuse
  that still-registered ID through the title-to-gameplay transfer or skip text
  when the title font was unavailable; it must never call
  `rdpq_font_load_builtin` or register the builtin again from a per-frame
  overlay. `rdpq_text_unregister_font` does not make a second builtin load
  safe because libdragon retains the builtin-loaded state. Every new gameplay
  text diagnostic requires a title-transition and repeated-overlay ownership
  regression check.
- Use only authorized source material and assets. Do not add proprietary game files or extracted resources to version control without permission.

## Source-first technical fidelity

- **No guessing:** before approving a behavioral change, trace the relevant authorized reference source or verified behavioral specification and the current N64 production path. Record the reference file, function, revision, and confidence level. If the relevant source is unavailable or the decompilation is ambiguous, report the gap and request evidence; do not invent missing logic.
- Use the reference to establish intended numerical and state behavior, not to blindly copy platform-specific implementations. N64-only integration tasks may have no corresponding PS1 function; mark the reference not applicable and inspect the actual N64 API and source instead.
- Preserve verified fixed-point scales, integer widths, bitfields, masks, timers, operation ordering, rounding, and signedness. Do not introduce floating-point approximations, change constants, or collapse state transitions without a measured reason and approved behavioral contract.
- When investigating a discrepancy, compare the relevant control-flow path and intermediate values against the reference. Check operator precedence, sign/zero extension, truncation, shifts, overflow assumptions, update order, input edges, and scheduler timing. A decompiler's inferred types and expressions are not automatically proven.
- Distinguish source update ticks, VBlanks, render submissions, and wall-clock time. Verify clock and unit conversions before adjusting timers. An identical numeric constant does not ensure identical behavior when the clocks or units differ.
- Record any platform adaptation, its reason, risks, and tests. Preserve semantic equivalence where the contract requires it, rather than assuming line-for-line C translation or identical memory layouts is correct.

## Texture, palette, and binary-data contracts

### Resource and render verification

- Treat authorized asset manifests, validated metadata, and packaged-resource checks as the source of truth for resource binding. Never invent frame IDs, texture references, UVs, palette identifiers, dimensions, durations, flip flags, or origins. Mark missing metadata as unresolved instead of filling it with guesses.
- Trace the resource actually loaded in the production path. Verify the source identifier, converted resource identifier, format, packing, UV or crop bounds, local origin, flip behavior, transparency, and render order as applicable. Check the packaged asset, not only an intermediate preview.
- Keep render origins and gameplay hitbox origins in their documented coordinate systems. Confirm alignment and facing for relevant draw paths without using visual offsets to alter collision.
- Verify actual N64 texture format rather than assuming that all assets are indexed: CI4 uses 16-color banks, CI8 uses up to 256 indices, and direct-color assets have different state requirements. Verify color conversion, transparency, and sampling according to the actual asset format; do not assume a source STP bit has the same meaning as an N64 alpha bit.
- A source CLUT identifier/address is **not** an N64 TLUT slot. Track the explicit mapping from source palette identity and entries to the converted palette, uploaded slot, and tile descriptor. Verify index-to-color correspondence and the active palette mode. Do not require numerically identical source and target addresses.
- Respect TMEM's 4 KiB total capacity. In TLUT mode, the upper half is reserved for palette storage, leaving the lower half for indexed texels. Check row stride, packing/padding, tile dimensions, upload granularity, palette selection, and simultaneous texture residency against the actual libdragon path. Do not infer fit from image dimensions alone. Other texture formats and modes may have different restrictions.
- Verify relevant RDP state transitions (TLUT, combiner/blender, alpha compare, tile descriptors, scissor, draw order, and queue/resource lifetime) when moving between indexed, direct-color and polygon draws. Use documented APIs and scoped state changes, not speculative global resets or per-draw blocking synchronization.

### Endianness and alignment

- PS1 data and native N64 code may differ in byte order and layout. Read the documented/extracted binary format explicitly, validate bounds and section counts, and decode multibyte values once at the appropriate boundary. Avoid assuming host struct layout or casting arbitrary byte buffers into native structs.
- Verify width, endian representation, padding, alignment, lifetime, and cache/transfer requirements for each binary table and actual DMA or rendering API. Use the alignment specified by that API (for example, an 8-byte-aligned buffer where required for TLUT upload); do not blanket-apply alignment changes to all structs.
- Validate generated data, packed resources, and mapping tables with the existing asset checks. Do not silently bypass checksums, count limits, bounds, alpha validation, or format validation to make a resource load.

## Feature workflow

For each approved work package:

1. **Define the failure or expected behavior.** Establish a reproducible scenario and a concrete acceptance condition. Clarify whether this is a regression, new feature, or visual/performance investigation.
2. **Trace the production path.** Name the owning functions/files and applicable reference evidence; track inputs, state, event ownership, and outputs. Use existing diagnostics and tools first. Find the earliest divergence; a host preview or similar source table alone does not prove runtime correctness.
3. **Review the smallest fix.** Identify affected modules, alternatives, risks, preserved behavior, and specific tests. Stop for approval when changing design or broadening scope.
4. **Implement one bounded change.** Reuse established modules and formats; avoid opportunistic refactors, duplicated state machines, libraries, or toolchains.
5. **Validate.** Follow the build and verification gates below. Include a regression test at the actual production boundary where practical; do not rely solely on synthetic flags or substitute render paths. Check unaffected behavior.
6. **Report and checkpoint.** If acceptance succeeds, record evidence and propose the checkpoint. Preserve any known-good ROM; avoid unnecessary diagnostic ROM proliferation. Do not proceed into unrelated work.

### Hard limit: three attempts per defect

An attempt is a distinct implementation/fix for the same unresolved symptom, not a read-only investigation.

- Maintain an attempt record: hypothesis, change, target configuration/hash, result, and rejected explanation.
- Never repeat the same speculative fix under a different name. Do not tune multiple subsystems at once.
- After three failed attempts, stop implementation and variant builds. Return to read-only root-cause analysis; inspect the first divergent state or draw event and reassess assumptions.
- Show the evidence, what was ruled out, and the next discriminating test. A fourth attempt requires a documented new diagnosis and explicit approval from the owner. Do not silently reset the counter by opening a new session.

## Validation and evidence

Match the test to the claim:
- **Source / host:** contracts, scheduling, edge preservation, collision, actor lifecycle, damage tokens, bounds, resource parsing and checksums.
- **Emulator / ISViewer:** actual runtime path, input sequence, state transitions, visible behavior, ordering and frame timing. Record the ROM hash and exact build configuration. An emulator screenshot is not physical-hardware proof.
- **Physical N64 / SummerCart64:** actual output, synchronization, controller timing, allocation behavior, frame pacing, and rendering state. Start with the same known ROM on emulator and console; do not assume USB provides live memory inspection or a full debugger.

### Build and verification gates

- Read-only investigations perform no builds or emulator launches. Report the code/evidence reviewed and any suggested tests as NOT RUN.
- For an approved implementation with build/test authorization, run the relevant existing host tests, asset validation/conversion checks, and applicable native N64 build using the actual repository toolchain and configuration before claiming completion. Confirm exit codes and check compiler/linker output for new warnings. Do not assume Make, CMake, or a script exists merely because it is a familiar tool.
- Every gameplay ROM export must pass the embedded filesystem gate (`make validate-embedded-assets`, also included by the default `make` target). The Makefile recursively hashes every file under `filesystem/` before building `ROM_DFS`, preserving the existing `mkdfs` ordering while detecting nested asset edits, additions, deletions and renames without rebuilding an unchanged DFS. `tools/validate_embedded_gameplay_assets.py` then inspects the actual ROM DFS and verifies every required runtime path for the 127 Zero saber sprites (including animations `0x5B`/`0x5C` and weapons `0x73`/`0x74`).
- Maintain the project's warning policy and baseline warning inventory. Aim for zero new warnings, including relevant type/sign-conversion problems. Never suppress warnings, disable validation, or change compiler optimization or warning flags just to make a build pass. Report pre-existing warnings accurately; do not silently expand a patch to clean them up.
- If a task or environment prohibits a required build/test, is missing the toolchain, or cannot reach the target, mark the gate BLOCKED or NOT RUN and state what remains to be verified. The work may be implemented but is not validated. Never claim success or fabricate exit codes.
- For complex simulation changes, use deterministic per-tick regression tests driven through the real production update path. Compare the relevant state, position, velocity, flags, timers, events, and presentation identifiers when those are part of the contract, using independently verified reference traces or fixtures. Do not label values generated by the new implementation itself as reference truth.
- Test representative transitions, boundary conditions, and negative cases; include edge timing and catch-up behavior for input changes. Record fixture provenance, tick assumptions, tolerances (if any), and the first divergence on failure. Test data and N64 host compilation must respect the same integer and byte-layout contracts.
- Consult existing tests and tools before writing duplicates. A passing host test, successful ROM build, or correct desktop preview alone does not establish real runtime rendering, control timing, or hardware correctness. Scope validation claims to the evidence collected.

For rendering defects, isolate geometry, texture/palette data, draw ordering, blend state, and timing as separate hypotheses. Use small discriminating cases and compare identical workloads. Do not compensate for an incorrect layer or asset by changing gameplay logic. A hardware-only result cannot be claimed until observed on hardware.

## Communication and completion

Start with technical findings, not filler praise. Summarize the code path clearly enough for the owner to understand and review it. Label claims as confirmed, reported, hypothesis, or unverified where the distinction matters.

Every implementation report must state:
- **Reference evidence:** applicable authorized reference file(s), function(s), revision, and confidence; N/A for unrelated platform-specific work.
- **Asset mapping evidence:** verified resource, format, palette/TLUT selection and origin relationships when touched; N/A for logic-only tasks.
- **Root cause:** if proven; otherwise say what remains unknown.
- Files and behavior changed, and why the change fits the existing architecture.
- What remained untouched and any residual risk or decision made without explicit guidance.
- **Build and test output:** exact commands, configuration, exit codes, warning status and actual outcomes, or NOT RUN/BLOCKED with reason; exact ROM path, size and SHA-256 if a ROM was built.
- Acceptance status, attempt count when applicable, and the single next proposed action.

For read-only audit reports, give evidence, uncertainties, proposed minimal change and acceptance tests; do not invent asset mappings or build results to fill report fields.

No commits, pushes, emulator sessions, or hardware validation may be claimed without evidence. Do not present a partial prototype or a passing host check as stage completion.

When drafting a Codex investigation prompt, keep it unnumbered and focused on one task. When the owner says **HANDOFF**, return only a summary under 300 words: core logic/rules, current state, ruled-out ideas, and exact next step.

## Interactive acceptance gate

 When runtime validation requires user participation, ask whether the implementation worked, partially worked, failed, or introduced a regression. Do not assume success or automatically begin another implementation. Record the user's observations and evaluate them before proposing the next change.

## Rectangle-merging experiment status (December 23, 2026)

Horizontal CI4 rectangle merging is disabled in the active development
configuration. Triple buffering remains the selected development baseline and
the previously accepted renderer optimizations remain enabled. The merger is
archived, not deleted; deterministic benchmark builds remain available through
explicit `STAGE_RENDERER_BENCHMARK=1 STAGE_RECTANGLE_MERGING=1` overrides.

Controlled evidence showed a 50.8% reduction in rectangle submissions, but the
original merger increased average stage processing by 12.9%. The single-check
correction reduced the penalty to 6.9%, while the non-merging baseline remained
faster. The final overhead audit identified per-tile structure materialization,
out-of-line compatibility calls, flush-wrapper work, and accumulator clearing.
Further merger complexity is not justified by current evidence.

The complete experiment archive is
`archive/hardware_debug/20261223-rectangle-merging-disabled/`. The continuation
record is `docs/rectangle_merging_experiment.md`.

## Static texture lookup fast-path checkpoint (December 23, 2026)

The validated static CI4 texture-page lookup fast path is provisionally
accepted in the active development configuration. It directly addresses pages
from validated cached metadata and removes only the redundant static
palette-bound check. Dynamic and fallback paths retain defensive validation.

The deterministic benchmark improved average stage processing from 23.189 ms
to 22.498 ms, approximately 2.98%, with stationary, horizontal, vertical and
dense workloads all improving. Rectangle, texture-upload, and TLUT-upload
counts remained unchanged. Repeatability and real hardware validation remain
pending.

The implementation and benchmark evidence are archived at
`archive/hardware_debug/20261223-static-texture-fastpath-provisional/`, with
the continuation record at `docs/static_texture_fastpath.md`.

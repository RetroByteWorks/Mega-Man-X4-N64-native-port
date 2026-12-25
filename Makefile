# Required development profile: keep lightweight aggregate USB logging enabled.
HARDWARE_USB_LOGGING ?= 1
ifneq ($(filter 0 1,$(HARDWARE_USB_LOGGING)),$(HARDWARE_USB_LOGGING))
$(error HARDWARE_USB_LOGGING must be 0 or 1)
endif

GAMEPLAY_CLOCK_TRACE ?= 0
ifneq ($(filter 0 1,$(GAMEPLAY_CLOCK_TRACE)),$(GAMEPLAY_CLOCK_TRACE))
$(error GAMEPLAY_CLOCK_TRACE must be 0 or 1)
endif

# Profiling changes object layout and executable instrumentation.  Keep those
# variants isolated just like the USB and gameplay-trace configurations.
STAGE_RENDERER_FRAME_PROFILING ?= 1
STAGE_RENDERER_FRAME_PROFILING_LOG ?= 1
STAGE_RENDERER_DETAILED_PROFILING ?= 0
STAGE_RENDERER_BENCHMARK ?= 0
HARDWARE_BUDGET_DIAGNOSTIC ?= 0
# Normal development keeps the accepted triple-buffer configuration but
# disables the rejected horizontal rectangle-merging experiment.  The
# diagnostic benchmark remains available with explicit STAGE_RECTANGLE_MERGING=1
# and STAGE_RENDERER_BENCHMARK=1 overrides.
STAGE_RECTANGLE_MERGING ?= 0
STAGE_SEARCHLIGHT_MOVEMENT ?= 1
ifneq ($(filter 0 1,$(STAGE_RENDERER_BENCHMARK)),$(STAGE_RENDERER_BENCHMARK))
$(error STAGE_RENDERER_BENCHMARK must be 0 or 1)
endif
STAGE_SEARCHLIGHT_RECORD_ID_DIAGNOSTIC ?= 0
ifneq ($(filter 0 1,$(STAGE_SEARCHLIGHT_RECORD_ID_DIAGNOSTIC)),$(STAGE_SEARCHLIGHT_RECORD_ID_DIAGNOSTIC))
$(error STAGE_SEARCHLIGHT_RECORD_ID_DIAGNOSTIC must be 0 or 1)
endif
STAGE_GLASS_BLEND_DIAGNOSTIC ?= 0
ifneq ($(filter 0 1,$(STAGE_GLASS_BLEND_DIAGNOSTIC)),$(STAGE_GLASS_BLEND_DIAGNOSTIC))
$(error STAGE_GLASS_BLEND_DIAGNOSTIC must be 0 or 1)
endif
STAGE_GLASS_BLEND_DIAGNOSTIC_INITIAL_HALF ?= 0
ifneq ($(filter 0 1,$(STAGE_GLASS_BLEND_DIAGNOSTIC_INITIAL_HALF)),$(STAGE_GLASS_BLEND_DIAGNOSTIC_INITIAL_HALF))
$(error STAGE_GLASS_BLEND_DIAGNOSTIC_INITIAL_HALF must be 0 or 1)
endif

# Select the production Sky Lagoon glass source scale independently from the
# optional swatch/controller diagnostic overlay.
# Required development profile: use the visually accepted half-strength glass
# source scale.  Explicit overrides remain supported for controlled comparisons.
STAGE_GLASS_BLEND_HALF_STRENGTH ?= 1
ifneq ($(filter 0 1,$(STAGE_GLASS_BLEND_HALF_STRENGTH)),$(STAGE_GLASS_BLEND_HALF_STRENGTH))
$(error STAGE_GLASS_BLEND_HALF_STRENGTH must be 0 or 1)
endif
ifneq ($(filter 0 1,$(HARDWARE_BUDGET_DIAGNOSTIC)),$(HARDWARE_BUDGET_DIAGNOSTIC))
$(error HARDWARE_BUDGET_DIAGNOSTIC must be 0 or 1)
endif
ifneq ($(filter 0 1,$(STAGE_RECTANGLE_MERGING)),$(STAGE_RECTANGLE_MERGING))
$(error STAGE_RECTANGLE_MERGING must be 0 or 1)
endif
ifneq ($(filter 0 1,$(STAGE_SEARCHLIGHT_MOVEMENT)),$(STAGE_SEARCHLIGHT_MOVEMENT))
$(error STAGE_SEARCHLIGHT_MOVEMENT must be 0 or 1)
endif
STAGE_RENDERER_STATIC_ISOLATION_DIAGNOSTIC ?= 0
ifneq ($(filter 0 1,$(STAGE_RENDERER_STATIC_ISOLATION_DIAGNOSTIC)),$(STAGE_RENDERER_STATIC_ISOLATION_DIAGNOSTIC))
$(error STAGE_RENDERER_STATIC_ISOLATION_DIAGNOSTIC must be 0 or 1)
endif
STAGE_RENDERER_INTEGRITY_DIAGNOSTIC ?= 0
ifneq ($(filter 0 1,$(STAGE_RENDERER_INTEGRITY_DIAGNOSTIC)),$(STAGE_RENDERER_INTEGRITY_DIAGNOSTIC))
$(error STAGE_RENDERER_INTEGRITY_DIAGNOSTIC must be 0 or 1)
endif
# Keep the selected display buffering configuration explicit and isolated in
# its own object tree.  Triple buffering is the accepted development baseline;
# diagnostic variants can still select another value explicitly.
DISPLAY_BUFFER_COUNT ?= 3
ifneq ($(filter 2 3,$(DISPLAY_BUFFER_COUNT)),$(DISPLAY_BUFFER_COUNT))
$(error DISPLAY_BUFFER_COUNT must be 2 or 3)
endif

# Keep USB/logging configurations in separate object trees so changing either
# diagnostic flag cannot reuse incompatible compiled objects.
BUILD_DIR := build/hw$(HARDWARE_USB_LOGGING)_ct$(GAMEPLAY_CLOCK_TRACE)_buf$(DISPLAY_BUFFER_COUNT)_p$(STAGE_RENDERER_FRAME_PROFILING)_pl$(STAGE_RENDERER_FRAME_PROFILING_LOG)_pd$(STAGE_RENDERER_DETAILED_PROFILING)_b$(STAGE_RENDERER_BENCHMARK)_bd$(HARDWARE_BUDGET_DIAGNOSTIC)_rm$(STAGE_RECTANGLE_MERGING)_sl$(STAGE_SEARCHLIGHT_MOVEMENT)_sid$(STAGE_SEARCHLIGHT_RECORD_ID_DIAGNOSTIC)_gb$(STAGE_GLASS_BLEND_DIAGNOSTIC)_gh$(STAGE_GLASS_BLEND_DIAGNOSTIC_INITIAL_HALF)_hs$(STAGE_GLASS_BLEND_HALF_STRENGTH)_si$(STAGE_RENDERER_STATIC_ISOLATION_DIAGNOSTIC)_ri$(STAGE_RENDERER_INTEGRITY_DIAGNOSTIC)
N64_INST ?= /opt/libdragon
N64_ROM_TITLE := "MMX4"
N64_MKDFS_ROOT := filesystem

include $(N64_INST)/include/n64.mk

# Run the normal ROM with the packaged STG0 scene.  Set
# STAGE_LOADING_ENABLED=0 explicitly when a character-only prototype build is
# needed for isolated sprite work.
STAGE_LOADING_ENABLED ?= 1
STAGE_SUBSTAGE ?= 00
STAGE_CHUNK_CACHE_EXPERIMENTAL ?= 0
STAGE_CHUNK_COMPOSITION_ENABLED ?= 1
STAGE_RUNTIME_DIAGNOSTICS ?= 0
STAGE_CAMERA_RUNTIME_DIAGNOSTICS ?= 0
STAGE_EFFECT_RUNTIME_DIAGNOSTICS ?= 0
STAGE_GLASS_CPU_DIAGNOSTIC ?= 0
STAGE_GLASS_SPAN_CPU_DIAGNOSTIC ?= 0
STAGE_RENDERER_OFFLINE_CACHE ?= 1
STAGE_RENDERER_CACHE_COMPARE ?= 0
STAGE_RENDERER_OFFLINE_RUNTIME_ALLOC_ORDER ?= 1
STAGE_RENDERER_MEMORY_DIAGNOSTICS ?= 0
STAGE_RENDERER_FRAME_PROFILING ?= 1
STAGE_RENDERER_FRAME_PROFILING_LOG ?= 1
STAGE_RENDERER_DETAILED_PROFILING ?= 0
STAGE_RENDERER_BENCHMARK ?= 0
STAGE_RECTANGLE_MERGING ?= 0
STAGE_RENDERER_STATIC_ISOLATION_DIAGNOSTIC ?= 0
STAGE_RENDERER_INTEGRITY_DIAGNOSTIC ?= 0
STAGE_RENDERER_DIAGNOSTIC_PATH ?= 0
STAGE_PALETTE_ANIMATION_DIAGNOSTICS ?= 0
STAGE_CORE_PALETTE_SILHOUETTE_ENABLED ?= 0
TITLE_RUNTIME_DIAGNOSTICS ?= 0
NORMAL_X_DASH_INPUT_DIAGNOSTICS ?= 0
TITLE_ANIMATION_DEBUGGER ?= 0
STARTUP_CHARACTER ?= NORMAL_X
STARTUP_CHARACTER_SCOPED_INIT ?= 1
STARTUP_SKIP_CI4_SUPPORT ?= 1
STARTUP_PROFILE ?= 1
ROM_BASENAME ?= mmx4
ROM_OUTPUT ?= $(ROM_BASENAME).z64

ifeq ($(STARTUP_CHARACTER),NORMAL_X)
STARTUP_CHARACTER_VALUE := 0
else ifeq ($(STARTUP_CHARACTER),ZERO)
STARTUP_CHARACTER_VALUE := 2
else
$(error STARTUP_CHARACTER must be NORMAL_X or ZERO)
endif

CFLAGS += -DSTAGE_LOADING_ENABLED=$(STAGE_LOADING_ENABLED) \
	-DSTAGE_SUBSTAGE=$(STAGE_SUBSTAGE) \
	-DSTAGE_CHUNK_CACHE_EXPERIMENTAL=$(STAGE_CHUNK_CACHE_EXPERIMENTAL) \
	-DSTAGE_CHUNK_COMPOSITION_ENABLED=$(STAGE_CHUNK_COMPOSITION_ENABLED) \
	-DSTAGE_RUNTIME_DIAGNOSTICS=$(STAGE_RUNTIME_DIAGNOSTICS) \
	-DSTAGE_CAMERA_RUNTIME_DIAGNOSTICS=$(STAGE_CAMERA_RUNTIME_DIAGNOSTICS) \
	-DSTAGE_EFFECT_RUNTIME_DIAGNOSTICS=$(STAGE_EFFECT_RUNTIME_DIAGNOSTICS) \
	-DSTAGE_GLASS_BLEND_DIAGNOSTIC=$(STAGE_GLASS_BLEND_DIAGNOSTIC) \
	-DSTAGE_GLASS_BLEND_DIAGNOSTIC_INITIAL_HALF=$(STAGE_GLASS_BLEND_DIAGNOSTIC_INITIAL_HALF) \
	-DSTAGE_GLASS_BLEND_HALF_STRENGTH=$(STAGE_GLASS_BLEND_HALF_STRENGTH) \
	-DSTAGE_GLASS_CPU_DIAGNOSTIC=$(STAGE_GLASS_CPU_DIAGNOSTIC) \
	-DSTAGE_GLASS_SPAN_CPU_DIAGNOSTIC=$(STAGE_GLASS_SPAN_CPU_DIAGNOSTIC) \
	-DSTAGE_RENDERER_OFFLINE_CACHE=$(STAGE_RENDERER_OFFLINE_CACHE) \
	-DSTAGE_RENDERER_CACHE_COMPARE=$(STAGE_RENDERER_CACHE_COMPARE) \
	-DSTAGE_RENDERER_OFFLINE_RUNTIME_ALLOC_ORDER=$(STAGE_RENDERER_OFFLINE_RUNTIME_ALLOC_ORDER) \
	-DSTAGE_RENDERER_MEMORY_DIAGNOSTICS=$(STAGE_RENDERER_MEMORY_DIAGNOSTICS) \
	-DSTAGE_RENDERER_FRAME_PROFILING=$(STAGE_RENDERER_FRAME_PROFILING) \
	-DSTAGE_RENDERER_FRAME_PROFILING_LOG=$(STAGE_RENDERER_FRAME_PROFILING_LOG) \
	-DSTAGE_RENDERER_DETAILED_PROFILING=$(STAGE_RENDERER_DETAILED_PROFILING) \
	-DSTAGE_RENDERER_BENCHMARK=$(STAGE_RENDERER_BENCHMARK) \
	-DHARDWARE_BUDGET_DIAGNOSTIC=$(HARDWARE_BUDGET_DIAGNOSTIC) \
	-DSTAGE_RECTANGLE_MERGING=$(STAGE_RECTANGLE_MERGING) \
	-DSTAGE_SEARCHLIGHT_MOVEMENT=$(STAGE_SEARCHLIGHT_MOVEMENT) \
	-DSTAGE_SEARCHLIGHT_RECORD_ID_DIAGNOSTIC=$(STAGE_SEARCHLIGHT_RECORD_ID_DIAGNOSTIC) \
	-DSTAGE_RENDERER_STATIC_ISOLATION_DIAGNOSTIC=$(STAGE_RENDERER_STATIC_ISOLATION_DIAGNOSTIC) \
	-DSTAGE_RENDERER_INTEGRITY_DIAGNOSTIC=$(STAGE_RENDERER_INTEGRITY_DIAGNOSTIC) \
	-DSTAGE_RENDERER_DIAGNOSTIC_PATH=$(STAGE_RENDERER_DIAGNOSTIC_PATH) \
	-DSTAGE_PALETTE_ANIMATION_DIAGNOSTICS=$(STAGE_PALETTE_ANIMATION_DIAGNOSTICS) \
	-DSTAGE_CORE_PALETTE_SILHOUETTE_ENABLED=$(STAGE_CORE_PALETTE_SILHOUETTE_ENABLED) \
	-DTITLE_RUNTIME_DIAGNOSTICS=$(TITLE_RUNTIME_DIAGNOSTICS) \
	-DNORMAL_X_DASH_INPUT_DIAGNOSTICS=$(NORMAL_X_DASH_INPUT_DIAGNOSTICS) \
	-DTITLE_ANIMATION_DEBUGGER=$(TITLE_ANIMATION_DEBUGGER) \
	-DMMX4_STARTUP_CHARACTER=$(STARTUP_CHARACTER_VALUE) \
	-DMMX4_CHARACTER_SCOPED_INIT=$(STARTUP_CHARACTER_SCOPED_INIT) \
	-DMMX4_SKIP_CI4_SUPPORT=$(STARTUP_SKIP_CI4_SUPPORT) \
	-DHARDWARE_USB_LOGGING=$(HARDWARE_USB_LOGGING) \
	-DGAMEPLAY_CLOCK_TRACE=$(GAMEPLAY_CLOCK_TRACE) \
	-DMMX4_DISPLAY_BUFFER_COUNT=$(DISPLAY_BUFFER_COUNT) \
	-DMMX4_STARTUP_PROFILE=$(STARTUP_PROFILE)

OBJS := $(BUILD_DIR)/src/main.o \
	$(BUILD_DIR)/src/gameplay_clock_trace.o \
	$(BUILD_DIR)/src/combat.o \
	$(BUILD_DIR)/src/combat_effects.o \
	$(BUILD_DIR)/src/stage_objects.o \
	$(BUILD_DIR)/src/normal_x_ci4_frame0.o \
	$(BUILD_DIR)/src/render_queue.o \
	$(BUILD_DIR)/src/stage_camera.o \
	$(BUILD_DIR)/src/stage_collision.o \
	$(BUILD_DIR)/src/player_simulation.o \
	$(BUILD_DIR)/src/player_simulation_scheduler.o \
	$(BUILD_DIR)/src/normal_x_shooting.o \
	$(BUILD_DIR)/src/normal_x_presentation.o \
	$(BUILD_DIR)/src/directional_input.o \
	$(BUILD_DIR)/src/player_wall_logic.o \
	$(BUILD_DIR)/src/stage_loader.o \
	$(BUILD_DIR)/src/stage_renderer.o \
	$(BUILD_DIR)/src/stage_renderer_profile.o \
	$(BUILD_DIR)/src/stage_palette_source.o \
	$(BUILD_DIR)/src/stage_layer_transform.o \
	$(BUILD_DIR)/src/stage_texture_region_planner.o \
	$(BUILD_DIR)/src/stage_rectangle_merger.o \
	$(BUILD_DIR)/src/stage_renderer_benchmark.o \
	$(BUILD_DIR)/src/hardware_budget_diagnostic.o \
	$(BUILD_DIR)/src/stage_ci4_descriptor.o \
	$(BUILD_DIR)/src/stage_palette_animator.o \
	$(BUILD_DIR)/src/stage_searchlight.o \
	$(BUILD_DIR)/src/stage_glass_diagnostic.o \
	$(BUILD_DIR)/src/ps1_clut.o \
	$(BUILD_DIR)/src/title_screen.o

ifeq ($(TITLE_ANIMATION_DEBUGGER),1)
OBJS += $(BUILD_DIR)/src/title_animation_debugger.o
endif

ifeq ($(STAGE_RENDERER_INTEGRITY_DIAGNOSTIC),1)
OBJS += $(BUILD_DIR)/src/stage_renderer_integrity.o
endif
ROM_ELF := $(BUILD_DIR)/$(ROM_BASENAME).elf
ROM_DFS := $(BUILD_DIR)/$(ROM_BASENAME).dfs

FRAME0_ARCHIVE := output/full_game_extraction/general_resources/archives/originals/PL00_U.ARC
FRAME0_STAMP := $(BUILD_DIR)/normal_x_ci4_frame0_assets.stamp
FULL_CHARGE_STAMP := $(BUILD_DIR)/normal_x_ci4_full_charge_assets.stamp
CORE_EFFECT_BUILDER := tools/build_core_visual_effect_assets.py
CORE_EFFECT_ARCHIVE := output/full_game_extraction/general_resources/archives/originals/PL00_U.ARC
CORE_EFFECT_PALETTE_ARCHIVE := output/full_game_extraction/general_resources/archives/originals/COL00_0X.ARC
CORE_EFFECT_VRAM_REFERENCE := references/duckstation_dumps/vram/baseline_vram.bin
CORE_EFFECT_ROOT := filesystem/effects/core_explosion
CORE_EFFECT_STAMP := $(BUILD_DIR)/core_visual_effect_assets.stamp

STG0_CONVERTER := tools/convert_st00_stg0.py
STG0_STAGE_NAME := ST00_$(STAGE_SUBSTAGE)
STG0_STAGE_ARCHIVE := assets/ST00/$(STG0_STAGE_NAME).ARC
STG0_PALETTE_SUBSTAGE := $(patsubst 0%,%,$(STAGE_SUBSTAGE))
STG0_PALETTE_ARCHIVE := output/full_game_extraction/general_resources/archives/originals/COL00_$(STG0_PALETTE_SUBSTAGE)X.ARC
STG0_LAYOUT_SOURCE ?= external/stage_layouts.c
STG0_BACKGROUND_SOURCE ?= external/background.c
ifeq ($(STAGE_SUBSTAGE),01)
STG0_DIAGNOSTIC_ATLAS := output/non_pl00_arc_scan_20261206/previews/indexed_record/ST00_01_record_002.png
STG0_STATS_ARG :=
else
STG0_DIAGNOSTIC_ATLAS := tools/tilemap_diagnostics/engine_map/entry3_background_texture_vram_order.png
STG0_STATS_ARG := --stats-json tools/tilemap_diagnostics/engine_map/engine_map_reconstruction_stats.json
endif
ifeq ($(STAGE_SUBSTAGE),00)
STG0_OUTPUT_DIR := output/st00_stg0_production
else
STG0_OUTPUT_DIR := output/$(STG0_STAGE_NAME)_stg0_production
endif
STG0_ASSET := $(STG0_OUTPUT_DIR)/$(STG0_STAGE_NAME)_X.stg
STG0_FILESYSTEM_ASSET := filesystem/stages/$(STG0_STAGE_NAME)_X.stg
STAGE_PALETTE_ANIMATION_SOURCE := output/full_game_extraction/general_resources/archives/records/ST00_00/record_009_h0_a13_o0.bin
STAGE_PALETTE_ANIMATION_FILESYSTEM := filesystem/stages/ST00_00_palette_anim.bin
NORMAL_X_WALL_LAYER_ROOT := filesystem/X/Normal\ X/wall_layers
NORMAL_X_WALL_LAYER_FRAME_IDS := 039 055 057 059 061 063 065
NORMAL_X_WALL_LAYER_NAMES := legs head hands_arms torso
NORMAL_X_WALL_LAYER_FILES := $(foreach frame,$(NORMAL_X_WALL_LAYER_FRAME_IDS),$(foreach layer,$(NORMAL_X_WALL_LAYER_NAMES),$(NORMAL_X_WALL_LAYER_ROOT)/frame_$(frame)/$(layer).sprite))
NORMAL_X_AUTHENTIC_WALL_ROOT := filesystem/X/Normal\ X/wall_authentic
NORMAL_X_AUTHENTIC_WALL_SPRITE := $(NORMAL_X_AUTHENTIC_WALL_ROOT)/x_wall_atlas.sprite
NORMAL_X_ATTACK_VARIANT_BUILDER := tools/build_normal_x_attack_variants.py
NORMAL_X_ATTACK_VARIANT_MANIFEST := assets/X/Normal\ X/attack\ variants/normal_x_attack_alignment_manifest.json
NORMAL_X_ATTACK_VARIANT_STAMP := $(BUILD_DIR)/normal_x_attack_variant_assets.stamp
N64_TITLE_ASSET_BUILDER := tools/package_n64_title_screen.py
N64_TITLE_SOURCE_DIR := output/title_screen/n64
N64_TITLE_RUNTIME_DIR := filesystem/title
N64_TITLE_RUNTIME_FILES := $(N64_TITLE_RUNTIME_DIR)/n64_title_base.sprite \
	$(N64_TITLE_RUNTIME_DIR)/n64_press_start.sprite
N64_TITLE_STAMP := $(BUILD_DIR)/n64_title_screen_assets.stamp
N64_TITLE_ANIMATION_BUILDER := tools/build_n64_title_animation.py
N64_TITLE_ANIMATION_SOURCE_DIR := output/title_screen/n64/animation
N64_TITLE_ANIMATION_RUNTIME_DIR := $(N64_TITLE_RUNTIME_DIR)/animation
N64_TITLE_ANIMATION_LOGO_FILES := $(foreach n,00 01 02 03 04 05 06 07,$(N64_TITLE_ANIMATION_RUNTIME_DIR)/n64_title_logo_phase_$(n).sprite)
N64_TITLE_ANIMATION_PALETTE_FILES := $(foreach n,00 01 02 03 04 05 06 07 08 09 10 11 12 13,$(N64_TITLE_ANIMATION_RUNTIME_DIR)/n64_title_palette_phase_$(n).sprite)
N64_TITLE_ANIMATION_SPARKLE_FILES := $(foreach n,00 01 02 03 04 05 06 07,$(N64_TITLE_ANIMATION_RUNTIME_DIR)/n64_title_sparkle_$(n).sprite)
N64_TITLE_ANIMATION_X4_PHASES := $(foreach n,00 01 02 03 04 05 06 07 08 09 10 11 12 13 14,$(N64_TITLE_ANIMATION_RUNTIME_DIR)/n64_title_x4_outline_left_phase_$(n).sprite $(N64_TITLE_ANIMATION_RUNTIME_DIR)/n64_title_x4_outline_right_phase_$(n).sprite)
N64_TITLE_ANIMATION_RUNTIME_FILES := \
	$(N64_TITLE_ANIMATION_RUNTIME_DIR)/n64_title_background.sprite \
	$(N64_TITLE_ANIMATION_RUNTIME_DIR)/n64_title_settled_overlay.sprite \
	$(N64_TITLE_ANIMATION_RUNTIME_DIR)/n64_title_megaman.sprite \
	$(N64_TITLE_ANIMATION_RUNTIME_DIR)/n64_title_press_start_us.sprite \
	$(N64_TITLE_ANIMATION_RUNTIME_DIR)/n64_title_star.sprite \
	$(N64_TITLE_ANIMATION_LOGO_FILES) \
	$(N64_TITLE_ANIMATION_PALETTE_FILES) \
	$(N64_TITLE_ANIMATION_SPARKLE_FILES) \
	$(N64_TITLE_ANIMATION_X4_PHASES) \
	$(N64_TITLE_ANIMATION_RUNTIME_DIR)/n64_title_x4_four.sprite
N64_TITLE_ANIMATION_STAMP := $(BUILD_DIR)/n64_title_animation_assets.stamp
N64_TITLE_COMMAND_TABLE_TOOL := tools/convert_title_command_table.py
N64_TITLE_COMMAND_TABLE_CHECK := tools/check_title_command_table_checksum.py
N64_TITLE_COMMAND_TABLE_SOURCE := references/title_command_audit/ps1_title_frame_commands_continuous_x.json
N64_TITLE_COMMAND_TABLE_RUNTIME := $(N64_TITLE_RUNTIME_DIR)/title_command_table.bin
N64_TITLE_COMMAND_TABLE_MANIFEST := output/title_screen/n64/animation/title_command_table_manifest.json

# The DFS recipe consumes the complete filesystem tree.  Keep the build
# producing prerequisites separate from the content manifest so generated
# assets finish before the recursive inventory is hashed.
DFS_ASSET_BUILD_PREREQS := $(FRAME0_STAMP) $(FULL_CHARGE_STAMP) $(CORE_EFFECT_STAMP) $(STG0_FILESYSTEM_ASSET) \
	$(STAGE_PALETTE_ANIMATION_FILESYSTEM) \
	$(NORMAL_X_WALL_LAYER_ROOT) $(NORMAL_X_WALL_LAYER_FILES) \
	$(NORMAL_X_AUTHENTIC_WALL_ROOT) $(NORMAL_X_AUTHENTIC_WALL_SPRITE) \
	$(NORMAL_X_ATTACK_VARIANT_STAMP) \
	$(N64_TITLE_STAMP) $(N64_TITLE_RUNTIME_FILES) \
	$(N64_TITLE_ANIMATION_STAMP) $(N64_TITLE_ANIMATION_RUNTIME_FILES) \
	$(N64_TITLE_COMMAND_TABLE_RUNTIME) \
	filesystem/X/Normal\ X/buster_charge_effects \
	filesystem/X/Normal\ X/buster_charge_effects/mid_projectile \
	filesystem/X/Normal\ X/buster_charge_effects/mid_muzzle \
	filesystem/X/Normal\ X/buster_charge_effects/full_projectile \
	filesystem/X/Normal\ X/buster_charge_effects/full_ring

DFS_ASSET_MANIFEST := $(BUILD_DIR)/dfs_asset_manifest.sha256
EMBEDDED_GAMEPLAY_ASSET_VALIDATOR := tools/validate_embedded_gameplay_assets.py

all: validate-embedded-assets

FORCE:

# A recursive content manifest catches nested additions, deletions, renames and
# edits.  The temporary output is only moved into place when its content
# changes, so unchanged builds do not make ROM_DFS out of date.
$(DFS_ASSET_MANIFEST): FORCE $(DFS_ASSET_BUILD_PREREQS)
	@set -eu; \
	  mkdir -p $(dir $@); \
	  tmp="$@.tmp"; \
	  (cd "$(N64_MKDFS_ROOT)" && \
	    LC_ALL=C find . -type f -print | LC_ALL=C sort | \
	    while IFS= read -r path; do sha256sum "$$path"; done) > "$$tmp"; \
	  if test -r "$@" && cmp -s "$$tmp" "$@"; then \
	    rm -f "$$tmp"; \
	  else \
	    mv -f "$$tmp" "$@"; \
	  fi

$(ROM_OUTPUT): $(ROM_ELF) $(ROM_DFS)

$(ROM_ELF): $(OBJS)

$(ROM_DFS): $(DFS_ASSET_MANIFEST)

validate-embedded-assets: $(ROM_OUTPUT) $(EMBEDDED_GAMEPLAY_ASSET_VALIDATOR)
	python3 -B $(EMBEDDED_GAMEPLAY_ASSET_VALIDATOR) --rom $(ROM_OUTPUT)

$(NORMAL_X_ATTACK_VARIANT_STAMP): $(NORMAL_X_ATTACK_VARIANT_BUILDER) \
		$(NORMAL_X_ATTACK_VARIANT_MANIFEST)
	python3 -B $(NORMAL_X_ATTACK_VARIANT_BUILDER) \
		--manifest $(NORMAL_X_ATTACK_VARIANT_MANIFEST)
	@mkdir -p $(dir $@)
	@touch $@

$(N64_TITLE_RUNTIME_FILES): $(N64_TITLE_STAMP)

$(N64_TITLE_ANIMATION_RUNTIME_FILES): $(N64_TITLE_ANIMATION_STAMP)

$(N64_TITLE_COMMAND_TABLE_RUNTIME): $(N64_TITLE_COMMAND_TABLE_TOOL) \
		$(N64_TITLE_COMMAND_TABLE_CHECK) src/title_screen.c \
		$(N64_TITLE_COMMAND_TABLE_SOURCE) \
		output/title_screen/n64/animation/title_animation_manifest.json
	@mkdir -p $(dir $@)
	python3 -B $(N64_TITLE_COMMAND_TABLE_TOOL) \
		--table $(N64_TITLE_COMMAND_TABLE_SOURCE) \
		--manifest output/title_screen/n64/animation/title_animation_manifest.json \
		--output $@ --metadata $(N64_TITLE_COMMAND_TABLE_MANIFEST)
	python3 -B $(N64_TITLE_COMMAND_TABLE_CHECK) \
		--table $@ --manifest $(N64_TITLE_COMMAND_TABLE_MANIFEST) \
		--source src/title_screen.c

$(N64_TITLE_STAMP): $(N64_TITLE_ASSET_BUILDER) \
	$(N64_TITLE_SOURCE_DIR)/n64_title_screen_prompt_hidden.png \
	$(N64_TITLE_SOURCE_DIR)/press_start.png \
	$(N64_TITLE_SOURCE_DIR)/n64_title_background_clean.png
	@mkdir -p $(BUILD_DIR)
	python3 $(N64_TITLE_ASSET_BUILDER) \
		--source $(N64_TITLE_SOURCE_DIR) \
		--runtime $(N64_TITLE_RUNTIME_DIR)
	@touch $@

$(N64_TITLE_ANIMATION_STAMP): $(N64_TITLE_ANIMATION_BUILDER) \
		tools/assemble_title_screen.py \
		$(N64_TITLE_SOURCE_DIR)/nintendo_64_port.png \
		output/title_screen/raw/title_texture_upload.bin \
		output/title_screen/raw/title_frames.bin \
		output/title_screen/raw/title_palette_banks_bgr555.bin \
		output/title_screen/raw/COL0E_U0_entry00_type00005.bin \
		$(N64_TITLE_SOURCE_DIR)/n64_title_background_clean.png
	@mkdir -p $(BUILD_DIR)
	python3 -B $(N64_TITLE_ANIMATION_BUILDER) \
		--source $(N64_TITLE_ANIMATION_SOURCE_DIR) \
		--runtime $(N64_TITLE_ANIMATION_RUNTIME_DIR)
	@touch $@

$(STG0_ASSET): $(STG0_CONVERTER) tools/st00_background_inspector.py tools/x4_level_debugger.py \
	$(STG0_STAGE_ARCHIVE) $(STG0_PALETTE_ARCHIVE) $(STG0_LAYOUT_SOURCE) \
	$(STG0_BACKGROUND_SOURCE) $(STG0_DIAGNOSTIC_ATLAS) \
	$(if $(STG0_STATS_ARG),tools/tilemap_diagnostics/engine_map/engine_map_reconstruction_stats.json,)
	@mkdir -p $(STG0_OUTPUT_DIR)
	python3 -B $(STG0_CONVERTER) \
		--stage-name $(STG0_STAGE_NAME) \
		--stage-archive $(STG0_STAGE_ARCHIVE) \
		--palette-archive $(STG0_PALETTE_ARCHIVE) \
		--layout-source $(STG0_LAYOUT_SOURCE) \
		--background-source $(STG0_BACKGROUND_SOURCE) \
		--diagnostic-atlas $(STG0_DIAGNOSTIC_ATLAS) \
		$(STG0_STATS_ARG) \
		--output-dir $(STG0_OUTPUT_DIR)

$(STG0_FILESYSTEM_ASSET): $(STG0_ASSET)
	@mkdir -p $(dir $@)
	cp $< $@

$(STAGE_PALETTE_ANIMATION_FILESYSTEM): $(STAGE_PALETTE_ANIMATION_SOURCE)
	@mkdir -p $(dir $@)
	cp $< $@

$(OBJS): $(FRAME0_STAMP) $(FULL_CHARGE_STAMP)

$(FRAME0_STAMP): tools/build_normal_x_ci4_frame0.py $(FRAME0_ARCHIVE)
	@mkdir -p $(BUILD_DIR)/assets/normal_x_ci4 filesystem/normal_x_ci4
	python3 -B tools/build_normal_x_ci4_frame0.py \
		--archive $(FRAME0_ARCHIVE) \
		--output $(BUILD_DIR)/assets/normal_x_ci4 \
		--filesystem filesystem/normal_x_ci4
	@touch $@

$(FULL_CHARGE_STAMP): tools/build_normal_x_ci4_full_charge.py tools/build_normal_x_ci4_frame0.py $(FRAME0_ARCHIVE)
	@mkdir -p $(BUILD_DIR)/assets/normal_x_ci4_full_charge filesystem/normal_x_ci4_full_charge
	python3 -B tools/build_normal_x_ci4_full_charge.py \
		--archive $(FRAME0_ARCHIVE) \
		--output $(BUILD_DIR)/assets/normal_x_ci4_full_charge \
		--filesystem filesystem/normal_x_ci4_full_charge
	@touch $@

$(CORE_EFFECT_STAMP): $(CORE_EFFECT_BUILDER) tools/extract_pl00_non_x_resources.py \
		tools/ps1_clut.py \
		$(CORE_EFFECT_ARCHIVE) $(CORE_EFFECT_PALETTE_ARCHIVE) $(CORE_EFFECT_VRAM_REFERENCE)
	@mkdir -p $(CORE_EFFECT_ROOT)
	python3 -B $(CORE_EFFECT_BUILDER) \
		--pl00-archive $(CORE_EFFECT_ARCHIVE) \
		--palette-archive $(CORE_EFFECT_PALETTE_ARCHIVE) \
		--vram-reference $(CORE_EFFECT_VRAM_REFERENCE) \
		--output $(CORE_EFFECT_ROOT)
	@touch $@

.PHONY: all host-tests presentation-tests toolkit-tests clean FORCE validate-embedded-assets

toolkit-tests:
	python3 -B -m unittest discover -s tests -p 'test_*.py'
	@mkdir -p $(BUILD_DIR)/host-tests
	cc -std=c11 -Wall -Wextra -Werror \
		-DTITLE_ANIMATION_DEBUGGER=1 \
		-Itests/title_debug_host_stub -Isrc \
		tests/title_animation_debugger_test.c \
		src/title_animation_debugger.c \
		tests/title_debug_host_stub/libdragon_stub.c \
		-o $(BUILD_DIR)/host-tests/title_animation_debugger_test
	$(BUILD_DIR)/host-tests/title_animation_debugger_test
	python3 -B tests/test_animation_debugger_reference.py \
		$(BUILD_DIR)/host-tests/title_animation_debugger_test

host-tests:
	$(MAKE) toolkit-tests
	$(MAKE) presentation-tests
	@mkdir -p $(BUILD_DIR)/host-tests
	@mkdir -p $(BUILD_DIR)/host-tests
	cc -std=c11 -Wall -Wextra -Werror -I/opt/libdragon/mips64-elf/include -Isrc \
		tests/player_simulation_scheduler_test.c src/player_simulation_scheduler.c \
		-o $(BUILD_DIR)/host-tests/player_simulation_scheduler_test
	$(BUILD_DIR)/host-tests/player_simulation_scheduler_test
	cc -std=gnu11 -Wall -Wextra -Werror \
		-I/opt/libdragon/mips64-elf/include -Isrc \
		tests/normal_x_shooting_test.c src/normal_x_shooting.c \
		src/player_simulation_scheduler.c \
		-o $(BUILD_DIR)/host-tests/normal_x_shooting_test
	$(BUILD_DIR)/host-tests/normal_x_shooting_test
	cc -std=c11 -Wall -Wextra -Werror -DGAMEPLAY_CLOCK_TRACE=1 \
		-Itests/host_libdragon_stub -Isrc \
		tests/gameplay_clock_trace_test.c src/gameplay_clock_trace.c \
		tests/host_libdragon_stub/host_libdragon_stub.c \
		-o $(BUILD_DIR)/host-tests/gameplay_clock_trace_test
	$(BUILD_DIR)/host-tests/gameplay_clock_trace_test
	cc -std=c11 -Wall -Wextra -Werror -Isrc \
		tests/stage_objects_timing_test.c src/stage_objects.c src/combat.c \
		-o $(BUILD_DIR)/host-tests/stage_objects_timing_test
	$(BUILD_DIR)/host-tests/stage_objects_timing_test
	cc -std=c11 -Wall -Wextra -Werror -Itests/host_libdragon_stub -Isrc \
		tests/sprite_free_and_clear_test.c \
		-o $(BUILD_DIR)/host-tests/sprite_free_and_clear_test
	$(BUILD_DIR)/host-tests/sprite_free_and_clear_test
	python3 -B tools/check_title_command_table_checksum.py \
		--table filesystem/title/title_command_table.bin \
		--manifest output/title_screen/n64/animation/title_command_table_manifest.json \
		--source src/title_screen.c
	python3 -B tools/validate_title_command_table.py
	python3 -B tools/audit_title_native_render.py
	python3 -B tools/test_clut_addressing.py

	python3 -B tools/compare_core_explosion_palette.py --self-test
	python3 -B tools/test_texture_mapping.py
	python3 -B tools/validate_core_explosion_assets.py
	@mkdir -p $(BUILD_DIR)/host-tests
	cc -std=c11 -Wall -Wextra -Werror -Isrc \
		tests/stage_collision_test.c src/stage_collision.c \
		-o $(BUILD_DIR)/host-tests/stage_collision_test
	$(BUILD_DIR)/host-tests/stage_collision_test
	cc -std=c11 -Wall -Wextra -Werror -Isrc \
		tests/stage_camera_test.c src/stage_camera.c \
		-o $(BUILD_DIR)/host-tests/stage_camera_test
	$(BUILD_DIR)/host-tests/stage_camera_test
	cc -std=c11 -Wall -Wextra -Werror -Isrc \
		tests/stage_camera_release_test.c src/stage_camera.c \
		src/combat.c src/stage_objects.c \
		-o $(BUILD_DIR)/host-tests/stage_camera_release_test
	$(BUILD_DIR)/host-tests/stage_camera_release_test
	cc -std=c11 -Wall -Wextra -Werror -Isrc \
		tests/stage_layer_transform_test.c src/stage_layer_transform.c \
		-o $(BUILD_DIR)/host-tests/stage_layer_transform_test
	$(BUILD_DIR)/host-tests/stage_layer_transform_test
	cc -std=gnu11 -Wall -Wextra -Werror \
		-Itests/host_libdragon_stub -Isrc \
		tests/stage_searchlight_test.c src/stage_searchlight.c \
		src/stage_layer_transform.c tests/host_libdragon_stub/host_libdragon_stub.c \
		-o $(BUILD_DIR)/host-tests/stage_searchlight_test
	$(BUILD_DIR)/host-tests/stage_searchlight_test
	cc -std=c11 -Wall -Wextra -Werror \
		tests/stage_searchlight_geometry_test.c \
		-o $(BUILD_DIR)/host-tests/stage_searchlight_geometry_test
	$(BUILD_DIR)/host-tests/stage_searchlight_geometry_test
	cc -std=c11 -Wall -Wextra -Werror -Isrc \
		tests/stage_texture_region_planner_test.c \
		src/stage_texture_region_planner.c \
		-o $(BUILD_DIR)/host-tests/stage_texture_region_planner_test
	$(BUILD_DIR)/host-tests/stage_texture_region_planner_test
	cc -std=c11 -Wall -Wextra -Werror -Isrc \
		tests/stage_rectangle_merger_test.c src/stage_rectangle_merger.c \
		-o $(BUILD_DIR)/host-tests/stage_rectangle_merger_test
	$(BUILD_DIR)/host-tests/stage_rectangle_merger_test
	cc -std=c11 -Wall -Wextra -Werror -Isrc \
		tests/stage_renderer_benchmark_test.c src/stage_renderer_benchmark.c \
		-o $(BUILD_DIR)/host-tests/stage_renderer_benchmark_test
	$(BUILD_DIR)/host-tests/stage_renderer_benchmark_test
	python3 -B tools/test_stage_region_lookahead.py
	python3 -B tools/test_stage_region_single_pass.py
	python3 -B tools/test_stage_phase_bounded_traversal.py
	python3 -B tools/test_stage_static_texture_fastpath.py
	python3 -B tools/test_stage_searchlight_order.py
	python3 -B tools/test_stage_glass_blend_config.py
	cc -std=c11 -Wall -Wextra -Werror -Isrc \
		tests/stage_ci4_descriptor_test.c \
		src/stage_ci4_descriptor.c \
		-o $(BUILD_DIR)/host-tests/stage_ci4_descriptor_test
	$(BUILD_DIR)/host-tests/stage_ci4_descriptor_test
	cc -std=c11 -Wall -Wextra -Werror -Isrc \
		tests/stage_renderer_integrity_test.c \
		src/stage_renderer_integrity.c \
		-o $(BUILD_DIR)/host-tests/stage_renderer_integrity_test
	$(BUILD_DIR)/host-tests/stage_renderer_integrity_test
	cc -std=gnu11 -Wall -Wextra -Werror \
		-Isrc -idirafter /opt/libdragon/mips64-elf/include \
		tests/player_wall_state_test.c src/player_simulation.c \
		src/player_simulation_scheduler.c src/player_wall_logic.c \
		src/stage_collision.c src/stage_camera.c \
		-o $(BUILD_DIR)/host-tests/player_wall_state_test
	$(BUILD_DIR)/host-tests/player_wall_state_test
	cc -std=gnu11 -Wall -Wextra -Werror \
		-I/opt/libdragon/mips64-elf/include -Isrc \
		tests/player_dash_activation_test.c src/player_simulation.c \
		src/player_simulation_scheduler.c src/player_wall_logic.c \
		src/stage_collision.c src/stage_camera.c \
		-o $(BUILD_DIR)/host-tests/player_dash_activation_test
	$(BUILD_DIR)/host-tests/player_dash_activation_test
	cc -std=c11 -Wall -Wextra -Werror \
		-I/opt/libdragon/mips64-elf/include -Isrc \
		tests/directional_input_test.c src/directional_input.c \
		-o $(BUILD_DIR)/host-tests/directional_input_test
	$(BUILD_DIR)/host-tests/directional_input_test
	cc -std=gnu11 -Wall -Wextra -Werror \
		-I/opt/libdragon/mips64-elf/include -Isrc \
		tests/player_wall_stage_test.c src/player_simulation.c \
		src/player_simulation_scheduler.c src/player_wall_logic.c \
		src/stage_collision.c src/stage_camera.c \
		-o $(BUILD_DIR)/host-tests/player_wall_stage_test
	$(BUILD_DIR)/host-tests/player_wall_stage_test
	cc -std=gnu11 -Wall -Wextra -Werror \
		-I/opt/libdragon/mips64-elf/include -Isrc \
		tests/player_slope_stage_test.c src/player_simulation.c \
		src/player_wall_logic.c src/stage_collision.c src/stage_camera.c \
		-o $(BUILD_DIR)/host-tests/player_slope_stage_test
	$(BUILD_DIR)/host-tests/player_slope_stage_test
	cc -std=gnu11 -Wall -Wextra -Werror \
		-I/opt/libdragon/mips64-elf/include -Isrc \
		tests/player_slope_boundary_test.c src/player_simulation.c \
		src/player_wall_logic.c src/stage_collision.c src/stage_camera.c \
		-o $(BUILD_DIR)/host-tests/player_slope_boundary_test
	$(BUILD_DIR)/host-tests/player_slope_boundary_test
	cc -std=c11 -Wall -Wextra -Werror -Isrc \
		tests/combat_test.c src/combat.c src/stage_objects.c \
		-o $(BUILD_DIR)/host-tests/combat_test
	$(BUILD_DIR)/host-tests/combat_test
	cc -std=c11 -Wall -Wextra -Werror -Isrc \
		tests/stage_palette_write_state_test.c src/combat.c \
		src/stage_objects.c \
		-o $(BUILD_DIR)/host-tests/stage_palette_write_state_test
	$(BUILD_DIR)/host-tests/stage_palette_write_state_test
	cc -std=c11 -Wall -Wextra -Werror -Itests/host_libdragon_stub -Isrc \
		tests/stage_palette_source_test.c src/stage_palette_source.c \
		src/stage_loader.c tests/host_libdragon_stub/host_libdragon_stub.c \
		-o $(BUILD_DIR)/host-tests/stage_palette_source_test
	$(BUILD_DIR)/host-tests/stage_palette_source_test
	cc -std=c11 -Wall -Wextra -Werror -Itests/host_libdragon_stub -Isrc \
		tests/combat_effects_test.c src/combat_effects.c src/combat.c \
		src/stage_objects.c src/stage_loader.c src/stage_collision.c \
		tests/host_libdragon_stub/host_libdragon_stub.c \
		-o $(BUILD_DIR)/host-tests/combat_effects_test
	$(BUILD_DIR)/host-tests/combat_effects_test
	cc -std=c11 -Wall -Wextra -Werror -Itests/host_libdragon_stub -Isrc \
		tests/combat_freeze_regression_test.c src/combat.c \
		src/stage_objects.c src/stage_loader.c src/stage_collision.c \
		-o $(BUILD_DIR)/host-tests/combat_freeze_regression_test
	$(BUILD_DIR)/host-tests/combat_freeze_regression_test
	cc -std=c11 -Wall -Wextra -Werror -Isrc \
		tests/ps1_clut_test.c src/ps1_clut.c \
		-o $(BUILD_DIR)/host-tests/ps1_clut_test
	$(BUILD_DIR)/host-tests/ps1_clut_test
	cc -std=c11 -Wall -Wextra -Werror -Isrc \
		tests/stage_renderer_profile_test.c src/stage_renderer_profile.c \
		-o $(BUILD_DIR)/host-tests/stage_renderer_profile_test
	$(BUILD_DIR)/host-tests/stage_renderer_profile_test

presentation-tests:
	@mkdir -p $(BUILD_DIR)/host-tests
	cc -std=gnu11 -Wall -Wextra -Werror \
		-Isrc -idirafter /opt/libdragon/mips64-elf/include \
		tests/normal_x_presentation_test.c \
		src/normal_x_presentation.c src/normal_x_shooting.c \
		src/player_simulation_scheduler.c \
		-o $(BUILD_DIR)/host-tests/normal_x_presentation_test
	$(BUILD_DIR)/host-tests/normal_x_presentation_test
	cc -std=gnu11 -Wall -Wextra -Werror \
		-Itests/host_libdragon_stub -Isrc \
		tests/render_queue_flush_span_test.c src/render_queue.c \
		tests/host_libdragon_stub/host_libdragon_stub.c \
		-o $(BUILD_DIR)/host-tests/render_queue_flush_span_test
	$(BUILD_DIR)/host-tests/render_queue_flush_span_test
	@if test -n "$(REFERENCE_ELF)" && test -f "$(REFERENCE_ELF)"; then \
		python3 -B tests/compare_render_queue_reference.py \
			$(BUILD_DIR)/$(ROM_BASENAME).elf $(REFERENCE_ELF); \
	else \
		echo "render_queue ELF comparison: NOT RUN (set REFERENCE_ELF to a local reference ELF)"; \
	fi

clean:
	rm -rf $(BUILD_DIR) mmx4.z64

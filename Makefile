# OpenUG2 — build
#
#   make               desktop build (retail front end on a bare launch; see README)
#   make normal        explicit alias for the normal build
#   make menu          alias of the normal build (the front end is built in)
#   make gles          OpenGL ES 2.0 build (embedded/mobile ARM)
#   make debug         desktop build + Dear ImGui debug overlay
#   make run DATA=DIR  build + run against your NFSU2 data directory
#   make clean
#
# Requires SDL2 (brew install sdl2 · apt install libsdl2-dev) and zlib.

CC      ?= cc
CFLAGS  ?= -O2 -std=c99 -Wall -Wextra

# nfsu2.h is a static-function single-header parser shared by several modules;
# each module uses only part of it, so silence the per-TU unused copies.
CFLAGS  += -Wno-unused-function
# M_PI and scandir/alphasort are not declared by glibc under strict -std=c99.
override CFLAGS += -D_DEFAULT_SOURCE
SDL_CFLAGS := $(shell sdl2-config --cflags)
SDL_LIBS   := $(shell sdl2-config --libs)
DATA    ?= .

UNAME := $(shell uname)
WINDOWS := $(filter MINGW% MSYS%,$(UNAME))
EXEEXT := $(if $(WINDOWS),.exe)
GAME := nfsu2$(EXEEXT)
IOS_HOST ?= build/nfsu2-ios-host
ifeq ($(UNAME),Darwin)
  # Keep C and C++ on the SDK belonging to the selected Xcode toolchain.
  ifndef SDKROOT
    export SDKROOT := $(shell xcrun --sdk macosx --show-sdk-path)
  endif
  GL_LIBS := -framework OpenGL
else ifneq ($(WINDOWS),)
  override CFLAGS += -D_USE_MATH_DEFINES
  # Native MinGW/UCRT binaries; keep a console for diagnostics.
  SDL_LIBS := $(filter-out -mwindows,$(SDL_LIBS))
  GL_LIBS := $(shell pkg-config --libs glew) -lopengl32
else
  GL_LIBS := -lGL
endif

UGUI_CFLAGS := $(shell pkg-config --cflags libpng libcrypto)
UGUI_IMAGE_LIBS := $(shell pkg-config --libs libpng libcrypto)
override CFLAGS += $(UGUI_CFLAGS)
# engine modules: orchestrator + Renderer/Physics/AI/Audio/Resources/World
GAME_UI_SRC := $(filter-out src/ugui/ugui_rhi.c,$(wildcard src/ugui/*.c)) src/pause_menu.c src/pause_screen.c src/pause_entries.c src/gui_view.c src/gui_carousel.c src/gui_dialog.c src/gui_layout.c src/gui_timing.c src/options_menu.c src/settings.c src/controls_bind.c src/controls_menu.c src/controls_store.c src/controls_sdl.c src/frontend/frontend.c src/frontend/frontend_draw.c
SHOP_DOOR_SRC := src/shop_door.c src/door_anim.c
SRC  := src/nitro_flame.c src/gps_graph.c src/gps_retail.c src/road_sectors.c src/main.c src/split_view.c src/render.c src/render_params.c src/physics.c src/drivetrain.c src/braking.c src/resistance.c src/lateral.c src/drive_stage1.c src/contact.c src/body_response.c src/drive_contact.c src/tune_range.c src/tire_marks.c src/ai.c src/audio.c src/resource.c src/world.c src/world_instance.c src/world_resident.c src/loader_task.c src/world_mesh.c src/hud.c src/hud_asset.c src/hud_texture.c src/hud_baseline.c src/route_guide.c src/rhi_gl_state.c src/rhi_gl.c src/camera.c src/tex_override.c $(GAME_UI_SRC)
HDRS := src/scenery_cull.h src/gps_graph.h src/race_ai_source.h src/world_collision_rules.h src/world_collision.h src/race_log.h src/race.h src/traffic_heatmap.h src/asset_chunks.h src/car_config.h src/car_mod.h src/nfsu2.h src/render.h src/physics.h src/ai.h src/audio.h src/resource.h src/debug.h src/world.h src/world_instance.h src/world_resident.h src/world_mesh.h src/world_capture_policy.h src/world_group_reader.h src/world_scenery.h src/ground_motion.h src/hud.h src/hud_asset.h src/hud_texture.h src/hud_baseline.h src/hud_host.h src/rhi_gl_state.h src/rhi.h src/rhi_gl.h src/render_params.h src/camera.h src/tex_override.h
HDRS += src/career_opponents.h src/career_roads.h src/career_data.h src/career_closures.h src/career_heats.h src/inplace_sort.h src/car_region.h src/shop_markers.h src/shop_fx.h src/render_sprite.h src/shop_marker_draw.h src/event_markers.h src/event_marker_draw.h
SRC += src/crash_camera.c src/road_speed_graph.c src/road_speed.c src/road_junction.c
HDRS += src/crash_camera.h src/gps_retail.h src/road_sectors.h src/road_speed_graph.h src/road_speed.h src/road_junction.h
SRC += src/drag_lanes.c
HDRS += src/drag_lanes.h src/drag_lane_limits.h src/drag_path.h
HDRS += src/audio_pan.h src/shift_sound.h src/turbo_sound.h src/drag_impact.h
HDRS += src/rival_motor.h src/rival_demand.h src/rival_shift.h src/rival_turbo.h \
        src/rival_turbo_level.h src/rival_reference.h src/rival_mix.h src/rival_tyre.h src/rival_skid.h src/rival_wheel.h \
        src/rival_reduced.h src/rival_distant.h
HDRS += src/gps_satellite.h src/wheel_spinner.h
HDRS += src/race_offer.h src/race_offer_map.h
HDRS += src/ios_scene_size.h src/options_menu.h src/settings.h src/controls_bind.h src/controls_menu.h src/controls_store.h src/controls_sdl.h src/pause_menu_binding.h src/pause_menu.h src/pause_menu_layout.h src/pause_screen.h src/pause_entries.h src/gui_view.h src/gui_carousel.h src/gui_dialog.h src/gui_layout.h src/gui_timing.h src/frontend/frontend.h src/frontend/frontend_draw.h $(wildcard src/ugui/*.h)

HDRS += src/loader_task.h src/outspeech.h
SRC += src/outspeech.c
LAN_TIMING_HDR = src/lan_timing.h src/lan_drift.h src/lan_drift_replay.h src/lan_drift_host.h src/lan_standings.h src/lan_layout.h src/lan_course.h src/lan_crossing.h src/lan_progress.h
HDRS += src/car_body_bounds.h $(LAN_TIMING_HDR)
SRC += src/lan_session.c
LAN_SESSION_HDR = src/lan_session.h src/lan_identity.h
HDRS += $(LAN_SESSION_HDR)
# A private CMake install prefix keeps the platform headers and archives
# together. Only the explicit lan-tls preparation target can download it.
LAN_TLS_PREFIX ?= $(if $(wildcard build/lan-tls/prefix/lib/libmbedtls.a),build/lan-tls/prefix)
ifneq ($(strip $(LAN_TLS_PREFIX)),)
LAN_TLS_FLAGS = -DOPENUG2_LAN_TLS=1 -I"$(LAN_TLS_PREFIX)/include"
LAN_TLS_LIBS = "$(LAN_TLS_PREFIX)/lib/libmbedtls.a" "$(LAN_TLS_PREFIX)/lib/libmbedx509.a" "$(LAN_TLS_PREFIX)/lib/libtfpsacrypto.a"
endif

# A prefix change must invalidate cached binaries and objects, including when
# LAN support is switched off. Replacing an archive also requires relinking.
LAN_TLS_CONFIG := build/.lan-tls-config.stamp
LAN_TEST_SUFFIX := $(if $(strip $(LAN_TLS_PREFIX)),$(if $(filter 0,$(TEST_NETWORK)),-no-sockets,),-no-sockets)
.PHONY: lan-tls-config-force
lan-tls-config-force:
$(LAN_TLS_CONFIG): lan-tls-config-force
	@mkdir -p build
	@set -e; tmp=$$(mktemp "$@.XXXXXX"); \
	  trap 'rm -f "$$tmp"' 0; trap 'exit 1' 1 2 15; \
	  { printf '%s\n' "$(LAN_TLS_PREFIX)"; \
	    $(if $(strip $(LAN_TLS_PREFIX)),cksum $(LAN_TLS_LIBS),:); \
	  } > "$$tmp"; \
	  if test ! -f "$@" || ! cmp -s "$$tmp" "$@"; then mv -f "$$tmp" "$@"; fi
HDRS += src/lan.h src/lan_room.h src/lan_cli.h src/lan_race.h src/lan_event.h src/lan_outrun.h src/lan_outrun_game.h src/lan_outrun_world.h
SRC += src/replay.c src/replay_screen.c src/replay_host.c src/replay_camera.c src/replay_director.c
HDRS += src/replay.h src/replay_screen.h src/replay_host.h src/replay_fx.h src/replay_effects.h src/replay_camera.h src/replay_director.h

# Pure (GL-free, SDL-free) building blocks of the authored-art screens, shared by the game and the tests.
GUI_ART_SRC := src/fe_trace.c src/gui_timing.c src/pause_entries.c src/gui_carousel.c src/gui_dialog.c src/gui_layout.c src/pause_screen.c src/controls_bind.c src/controls_menu.c
GUI_ART_HDR := src/fe_trace.h $(wildcard src/gui_*.h) src/pause_entries.h src/pause_screen.h src/controls_bind.h src/controls_menu.h

HDRS += src/ug2_track_collision.h src/drivetrain.h src/braking.h src/resistance.h src/lateral.h src/drive_stage1.h src/contact.h src/body_response.h src/tire_marks.h src/tire_marks_drive.h
HDRS += src/drift_drive.h
HDRS += src/drive_trace.h src/drive_presentation.h src/drive_session.h src/road_reflection_plane.h src/nitro_flame.h
SRC += src/hud_race.c src/lap_records.c
HDRS += src/lap_records.h src/save_text.h
SRC += src/sfx_bank.c src/sfx_play.c src/sfx_game.c   # M8: retail .abk banks -> in-game impact/skid/road/shift effects
SRC += src/sfx_fe.c   # task AQ: retail FE banks -> menu navigation sounds (drained by the audio callback)
HDRS += src/sfx_fe_curve.h
SFX_FE_TEST_SRC := src/sfx_fe.c src/sfx_play.c src/sfx_bank.c
SRC += src/fe_trace.c src/boot_sequence.c src/game_catalog.c src/game_flow.c src/input_script.c src/touch_controls.c src/ui_flat.c src/fe_entries.c src/fe_screen.c src/fe_menu.c src/fe_track.c src/fe_trax.c src/fe_lan.c src/lan.c src/fe_credits.c src/fe_car.c src/postrace.c src/fe_profile.c
HDRS += src/fe_trace.h src/postrace_stats.h src/race_rules.h src/race_position.h src/race_results_projection.h src/race_results_host.h src/drift_route_runtime.h
SRC += src/nis_flyover.c
SRC += src/race_intro.c src/race_ending.c
HDRS += src/race_intro.h src/race_intro_motion.h src/race_ending.h src/nis_flyover.h src/race_intro_audio.h src/race_intro_hydraulics.h
SRC += src/nis_anim.c $(SHOP_DOOR_SRC)
SRC += src/fe_showroom.c src/car_aux_paint.c
SRC += src/nis_skel.c src/nis_char.c src/nis_render.c   # NIS scene characters
HDRS += src/nis_bank.h src/nis_skel.h src/nis_char.h src/nis_render.h
SRC += src/car_lighting.c
SRC += src/fe_dyno_math.c src/fe_dyno_nos.c src/fe_dyno_graph.c src/fe_dyno_scalar.c src/fe_dyno_gear.c
HDRS += src/fe_dyno_math.h src/fe_dyno_nos.h src/fe_dyno_nos_view.h src/fe_dyno_graph.h src/fe_dyno_scalar.h src/tune_curve_fit.h
HDRS += src/fe_cover_capture.h src/fe_cover_compose.h src/fe_cover_fallback.h
SRC += src/screen_tint.c src/display_runtime.c
HDRS += src/screen_tint.h src/sky_morph.h src/display_runtime.h
HDRS += src/car_lighting.h src/car_aux_paint.h src/car_hull.h
HDRS += src/decal_layout.h src/decal_shop.h src/car_decals.h
HDRS += src/tune_range.h
SRC += src/car_rating.c
HDRS += src/car_rating.h src/fe_rating_bars.h
HDRS += src/contact_memory.h src/nos_purge.h src/nos_purge_draw.h src/exhaust_flame_draw.h src/opponent_sound.h src/traffic_sound.h src/opponent_audio.h src/shop_view.h src/pe_image.h src/car_lamp_flares.h src/lamp_flare_math.h src/fe_showroom.h src/fe_showroom_env.h src/fe_showroom_car.h src/fe_showroom_stance.h src/nis_anim.h
HDRS += src/object_sound.h src/sfx_game.h src/mix_levels.h src/road_sound.h
WIND_CONTROL_HDRS := src/wind_control.h src/wind_bank.h src/wind_mix.h src/mix_math.h src/wind_weather.h src/wind_voice.h src/sfx_positioned.h \
                     src/mix_levels.h src/traffic_sound.h src/opponent_sound.h src/sfx_bank.h src/sfx_play.h
WIND_AUDIO_HDRS := src/wind_audio.h $(WIND_CONTROL_HDRS)
HDRS += $(WIND_AUDIO_HDRS)
SFX_NOTE_HDRS := src/sfx_note.h src/sfx_positioned.h src/sfx_play.h src/sfx_bank.h
HORN_VOICE_HDRS := src/horn_voice.h $(SFX_NOTE_HDRS)
SFX_SELECTOR_HDRS := src/sfx_selector.h src/sfx_bank.h src/opponent_sound.h
HYDRAULIC_BANK_HDRS := src/hydraulic_bank.h src/sfx_envelope.h src/traffic_sound.h $(SFX_SELECTOR_HDRS)
RAIN_BANK_HDRS := src/rain_bank.h src/sfx_envelope.h $(SFX_SELECTOR_HDRS)
RAIN_GRAPH_HDRS := src/rain_graph.h src/rain_voice.h src/mix_math.h $(RAIN_BANK_HDRS)
RAIN_AUDIO_HDRS := src/rain_audio.h $(RAIN_GRAPH_HDRS) $(SFX_NOTE_HDRS)
HYDRAULIC_GRAPH_HDRS := src/hydraulic_graph.h src/hydraulic_voice.h $(HYDRAULIC_BANK_HDRS)
HYDRAULIC_AUDIO_HDRS := src/hydraulic_audio.h src/hydraulic_triggers.h $(HYDRAULIC_GRAPH_HDRS) $(SFX_NOTE_HDRS)
HORN_AUDIO_HDRS := src/horn_audio.h src/horn_bank.h src/horn_envelope.h src/sfx_envelope.h src/horn_control.h src/traffic_listener.h src/mix_math.h src/traffic_sound.h $(SFX_SELECTOR_HDRS) $(HORN_VOICE_HDRS)
TRAFFIC_MIX_HDRS := src/traffic_mix.h src/traffic_position.h src/wind_mix.h src/mix_math.h src/mix_levels.h src/opponent_sound.h
RAIN_MIX_HDRS := src/rain_mix.h src/city_ambience_control.h src/city_ambience_mix.h $(TRAFFIC_MIX_HDRS)
SCENE_MIX_HDRS := src/scene_effect_mix.h src/city_ambience_control.h src/city_ambience_mix.h $(TRAFFIC_MIX_HDRS)
SCENE_FX_HDRS := src/scene_draw.h src/thunder_clock.h src/sfx_random.h $(SCENE_MIX_HDRS)
HDRS += $(SCENE_FX_HDRS)
RAIN_HOST_HDRS := src/rain_host.h src/camera.h $(RAIN_MIX_HDRS) $(RAIN_AUDIO_HDRS)
STITCH_EVENT_HDRS := src/stitch_events.h src/sfx_game.h src/sfx_random.h
PASS_CONTROL_HDRS := src/pass_control.h src/traffic_listener.h $(STITCH_EVENT_HDRS)
TRAFFIC_EFFECTS_HDRS := src/traffic_effects.h src/horn_control.h src/horn_spatial.h src/horn_mix.h src/horn_wind.h src/traffic_sound.h src/pass_mix.h $(PASS_CONTROL_HDRS) $(TRAFFIC_MIX_HDRS)
HDRS += $(HORN_AUDIO_HDRS) $(TRAFFIC_EFFECTS_HDRS)
PASS_DATA_HDRS := $(STITCH_EVENT_HDRS) src/pass_bank.h src/pass_mix.h $(SFX_SELECTOR_HDRS) $(TRAFFIC_MIX_HDRS)
PASS_AUDIO_HDRS := src/pass_audio.h src/traffic_sound.h $(PASS_DATA_HDRS) $(PASS_CONTROL_HDRS) $(SFX_NOTE_HDRS)
HDRS += $(PASS_AUDIO_HDRS)
HDRS += $(HYDRAULIC_AUDIO_HDRS) src/hydraulic_mix.h $(RAIN_HOST_HDRS)
GAME_AUDIO_HDRS := $(WIND_AUDIO_HDRS) $(HORN_AUDIO_HDRS) $(TRAFFIC_EFFECTS_HDRS) $(PASS_AUDIO_HDRS) \
                   $(HYDRAULIC_AUDIO_HDRS) src/hydraulic_mix.h $(RAIN_HOST_HDRS) $(SCENE_FX_HDRS)
TRACK_PROPERTY_HDRS := src/track_property_map.h src/asset_chunks.h
RAIN_WEATHER_HDRS := src/rain_weather.h src/rain_map.h src/retail_sin16.h $(TRACK_PROPERTY_HDRS)
HDRS += $(RAIN_WEATHER_HDRS)
CITY_HOST_HDRS := src/city_ambience_host.h src/city_ambience_control.h src/city_ambience_map.h src/city_ambience_mix.h $(TRACK_PROPERTY_HDRS)
HDRS += $(CITY_HOST_HDRS)
SRC += src/language.c
HDRS += src/language.h
SRC += src/fe_sms.c
SRC += src/fe_status.c src/fe_magazine.c src/fe_cover_art.c   # Task AS: career Status family + magazine covers
SRC += src/fe_cover_store.c src/fe_cover_tex.c
SRC += src/fe_crib_save_view.c src/fe_mc_locale.c
SRC += src/fe_lot.c src/fe_perf.c src/fe_paint.c src/fe_sponsor.c src/fe_vinyl.c
SRC += src/career_data.c src/career.c src/career_host.c src/preset_car.c   # M6 career
SRC += src/race_rules.c src/drift_route_runtime.c src/race_results_projection.c src/hydraulic_input.c   # M7 race rules (task F)
HDRS += src/hydraulic_input.h src/hydraulic_motion.h
SRC += src/drift_inputs.c
HDRS += src/drift_inputs.h
SRC += src/garage.c src/fe_garage.c   # Garage: Customize hub, kits, rims, saves (task J)
SRC += src/fe_worldmap.c
HDRS += src/fe_worldmap.h src/world_camera_index.h
HDRS += src/world_tips.h src/world_tip_assets.h src/world_tip_draw.h src/gps_marker.h
SRC += src/render_target.c src/post_chain.c   # scene target and post chain
HDRS += src/render_target.h src/post_chain.h src/perf_ladder.h
SRC += src/speed_blur.c   # retail speed motion blur
HDRS += src/speed_blur.h
SRC += src/rear_mirror.c
HDRS += src/rear_mirror.h
# Boot and explicit movie playback share the standalone player sources.
SRC += src/movie_screen.c src/movie_player.c src/vp6.c src/ea_adpcm.c src/ea_movie.c
HDRS += src/music_mode.h src/movie_screen.h src/movie_pcm.h src/movie_player.h src/vp6.h src/ea_adpcm.h src/ea_movie.h
# Task CL: retail MicroTalk speech. bigf/mtalk are the container and codec the sfx tools already
# use from tools/; the game needs them now that main.c plays a line through the mixer.
SRC += src/bigf.c src/mtalk.c src/speech.c src/music.c src/music_player.c src/music_trax.c src/music_chyron.c src/flight_rec.c
HDRS += src/bigf.h src/mtalk.h src/speech.h
HDRS += src/music.h src/music_index.h
HDRS += src/music_player.h src/music_trax.h src/city_ambience_catalog.h
HDRS += src/hud_race.h src/hud_outcome.h src/dir_scan.h src/data_path.h
HDRS += src/drift_panel.h src/style_host.h src/style_points.h src/style_popup.h src/style_shortcuts.h
HDRS += src/hud_neighbourhood.h
HDRS += src/game_catalog.h src/game_flow.h src/input_script.h src/touch_controls.h src/ui_flat.h src/fe_entries.h src/fe_screen.h src/fe_menu.h
HDRS += src/fe_lot.h src/fe_perf.h src/fe_paint.h src/fe_vinyl.h src/car_region.h
HDRS += src/local_player.h src/split_view.h src/tyre_fx.h src/tyre_fx_ai.h src/tyre_fx_draw.h
HDRS += src/player_motion.h src/map_bake.h src/graphics_policy.h src/route_guide.h src/drift_route.h
HDRS += src/horizon_glow.h src/echo.h src/rival_engine.h src/finish_roll.h
HDRS += src/race_notices.h src/race_clock.h src/engine_program.h src/engine_sweep.h src/engine_revs.h

.PHONY: fe-showroom-stance-test
fe-showroom-stance-test: tools/fe_showroom_stance_test.c src/fe_showroom_stance.h src/nfsu2.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/fe_showroom_stance_test.c -o build/fe_showroom_stance_test -lz -lm
	./build/fe_showroom_stance_test

fe-showroom-car-test: tools/fe_showroom_car_test.c src/fe_showroom_car.h src/fe_showroom_stance.h src/nfsu2.h src/career_data.c src/career_data.h src/nis_anim.c src/nis_anim.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/fe_showroom_car_test.c src/career_data.c src/nis_anim.c -o build/fe_showroom_car_test -lz -lm
	./build/fe_showroom_car_test

.PHONY: fe-shoproom-test
fe-shoproom-test: tools/fe_shoproom_test.c tools/fe_alloc_tracker.c tools/fe_alloc_tracker.h src/fe_showroom.c src/car_aux_paint.c src/render_target.c src/post_chain.c src/render.c src/render_params.c src/tex_override.c src/car_lighting.c src/nis_anim.c src/career_data.c src/rhi_gl.c src/rhi_gl_state.c $(HDRS) src/generated_shaders.h src/generated_world_debug_shaders.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/fe_shoproom_test.c tools/fe_alloc_tracker.c src/car_aux_paint.c src/render_target.c src/post_chain.c src/render.c src/render_params.c src/tex_override.c src/car_lighting.c src/nis_anim.c src/career_data.c src/rhi_gl.c src/rhi_gl_state.c -Wl,--wrap=malloc -Wl,--wrap=calloc -Wl,--wrap=realloc -Wl,--wrap=free -o build/fe_shoproom_test $(SDL_LIBS) $(GL_LIBS) $(UGUI_IMAGE_LIBS) -lz -lm -pthread
	SDL_VIDEODRIVER=offscreen ./build/fe_shoproom_test

.PHONY: fe-showroom-paint-test
fe-showroom-paint-test: tools/fe_showroom_paint_test.c src/fe_showroom.c src/car_aux_paint.c src/career_data.c src/rhi_gl.c src/rhi_gl_state.c $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -ffunction-sections -fdata-sections -Isrc tools/fe_showroom_paint_test.c src/car_aux_paint.c src/career_data.c src/rhi_gl.c src/rhi_gl_state.c -Wl,--gc-sections -o build/fe_showroom_paint_test $(SDL_LIBS) $(GL_LIBS) -lm
	./build/fe_showroom_paint_test

.PHONY: fe-showroom-camera-test
fe-showroom-camera-test: tools/fe_showroom_camera_test.c src/fe_showroom.c src/car_aux_paint.c src/nis_anim.c src/nis_anim.h src/fe_showroom.h src/fe_showroom_car.h src/shop_view.h src/pe_image.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -ffunction-sections -fdata-sections -Isrc tools/fe_showroom_camera_test.c src/fe_showroom.c src/car_aux_paint.c src/nis_anim.c -Wl,$(if $(filter Darwin,$(UNAME)),-dead_strip,--gc-sections) -o build/fe_showroom_camera_test -lm
	./build/fe_showroom_camera_test

fe-showroom-env-test: tools/fe_showroom_env_test.c src/fe_showroom_env.h src/nfsu2.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/fe_showroom_env_test.c -o build/fe_showroom_env_test -lz -lm
	./build/fe_showroom_env_test

HDRS += src/shop.h src/shop_ui.h src/shop_cam.h

shop-test: tools/shop_test.c src/shop.h src/shop_cam.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/shop_test.c -o build/shop_test -lm
	./build/shop_test
.PHONY: shop-test

shop-bar-test: tools/shop_bar_test.c src/shop_ui.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/shop_bar_test.c -o build/shop_bar_test
	./build/shop_bar_test
.PHONY: shop-bar-test

map-bake-test: tools/map_bake_test.c src/map_bake.h src/nfsu2.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/map_bake_test.c -o build/map_bake_test -lm -lz
	./build/map_bake_test

world-tips-test: tools/world_tips_test.c src/world_tips.h src/world_tip_assets.h src/shop_markers.h src/career.c src/career_data.c src/settings.c src/tire_marks.c src/nfsu2.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror -Isrc tools/world_tips_test.c src/career.c src/career_data.c src/settings.c src/tire_marks.c -o build/scratch/world_tips_test -lz -lm
	./build/scratch/world_tips_test "$(OPENUG2_DATA)"
.PHONY: world-tips-test

hud-minimap-test: tools/hud_minimap_test.c src/hud_minimap.h src/hud_asset.c src/hud_asset.h src/ugui/ugui_codec.c
	@mkdir -p build
	$(CC) -O2 -std=c99 -Wall -Wextra -Isrc tools/hud_minimap_test.c src/hud_asset.c src/ugui/ugui_codec.c -o build/hud_minimap_test -lm
	./build/hud_minimap_test

hud-host-map-test: tools/hud_host_map_test.c src/hud_host_map.h src/hud_minimap.h src/world.h
	@mkdir -p build
	$(CC) -O2 -std=c99 -Wall -Wextra -Wno-unused-function $(SDL_CFLAGS) -Isrc tools/hud_host_map_test.c -o build/hud_host_map_test -lm
	./build/hud_host_map_test

# Standalone VP6 / EA movie library test tool (M3-P1). Movies are read from $(VP6_MOVIES), never copied.
VP6_MOVIES ?= $(OPENUG2_DATA)/MOVIES
build/vp6_test: tools/vp6_test.c src/vp6.c src/vp6.h src/ea_movie.c src/ea_movie.h
	@mkdir -p build
	$(CC) -O2 -std=c99 -Wall -Wextra -D_DEFAULT_SOURCE -Isrc tools/vp6_test.c src/vp6.c src/ea_movie.c -o build/vp6_test -lm

vp6-test: build/vp6_test
	./build/vp6_test scan $(VP6_MOVIES)/*.vp6

# Standalone EA ADPCM R3 movie-audio decoder (task BB). Reads movies from $(VP6_MOVIES),
# never copies game data; the ffmpeg oracle .raw files live under the reports dir.
build/ea_adpcm_test: tools/ea_adpcm_test.c src/ea_adpcm.c src/ea_adpcm.h src/ea_movie.c src/ea_movie.h
	@mkdir -p build
	$(CC) -O2 -std=c99 -Wall -Wextra -D_DEFAULT_SOURCE -Isrc tools/ea_adpcm_test.c src/ea_adpcm.c src/ea_movie.c -o build/ea_adpcm_test -lm

ea-adpcm-test: build/ea_adpcm_test
	@for m in $(VP6_MOVIES)/*.vp6; do \
	    printf 'decode %s\n' "$$m"; \
	    ./build/ea_adpcm_test decode "$$m" /dev/null || exit 1; \
	done
	@echo 'ea-adpcm-test: all movies decoded with no error'

# Standalone movie player (task BE): src/movie_player.[ch] (pure C: video clock + audio
# queue) with an SDL2 host.  `make movie-play MOVIE=<file.vp6>` watches a movie with
# sound; the tool's --dump-frames/--wav modes run headless for numeric checks.  Movies are
# read from the path given, never copied.
MOVIE ?= $(VP6_MOVIES)/ealogo_en.vp6
build/movie_play: tools/movie_play.c src/movie_player.c src/movie_player.h \
                  src/vp6.c src/vp6.h src/ea_adpcm.c src/ea_adpcm.h src/ea_movie.c src/ea_movie.h
	@mkdir -p build
	$(CC) -O2 -std=c99 -Wall -Wextra -D_DEFAULT_SOURCE $(SDL_CFLAGS) $(UGUI_CFLAGS) -Isrc \
	    tools/movie_play.c src/movie_player.c src/vp6.c src/ea_adpcm.c src/ea_movie.c \
	    -o build/movie_play $(SDL_LIBS) $(UGUI_IMAGE_LIBS) -lm -lpthread

movie-play: build/movie_play
	./build/movie_play "$(MOVIE)"
.PHONY: movie-play

# Movie-player unit checks (task BE): mp_step(t) must show frame floor(t*fps), every frame
# slot must be reachable in order, and the soundtrack must drain before mp_done().
build/movie_player_test: tools/movie_player_test.c src/movie_player.c src/movie_player.h \
                         src/vp6.c src/vp6.h src/ea_adpcm.c src/ea_adpcm.h src/ea_movie.c src/ea_movie.h
	@mkdir -p build
	$(CC) -O2 -std=c99 -Wall -Wextra -D_DEFAULT_SOURCE -Isrc \
	    tools/movie_player_test.c src/movie_player.c src/vp6.c src/ea_adpcm.c src/ea_movie.c \
	    -o build/movie_player_test -lm -lpthread

movie-player-test: build/movie_player_test
	./build/movie_player_test sync $(VP6_MOVIES)/ealogo_en.vp6
	./build/movie_player_test sync $(VP6_MOVIES)/Scene05_en.vp6
	./build/movie_player_test frames $(VP6_MOVIES)/ealogo_en.vp6
	./build/movie_player_test frames $(VP6_MOVIES)/blank.vp6
	./build/movie_player_test audio $(VP6_MOVIES)/ealogo_en.vp6
.PHONY: movie-player-test

# Pose checks always run; the MARKER_GPS_AID solid check needs $OPENUG2_DATA (exit 77 = SKIP without it).
gps-marker-test: tools/gps_marker_test.c src/gps_marker.h src/nfsu2.h
	@mkdir -p build
	$(CC) -O2 -std=c99 -Wall -Wextra -Wno-unused-function $(SDL_CFLAGS) -Isrc tools/gps_marker_test.c -o build/gps_marker_test -lz -lm
	@./build/gps_marker_test; status=$$?; if [ $$status -ne 77 ]; then exit $$status; fi

.PHONY: gps-marker-gpu-test
gps-marker-gpu-test: tools/gps_marker_gpu_test.c src/gps_marker.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Werror $(SDL_CFLAGS) -Isrc tools/gps_marker_gpu_test.c src/render.c src/render_params.c src/rhi_gl.c src/rhi_gl_state.c src/tex_override.c -o build/gps_marker_gpu_gl_test $(SDL_LIBS) $(GL_LIBS) -lz -lm
	SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy ./build/gps_marker_gpu_gl_test
	$(CC) $(CFLAGS) -Werror -DN2_GLES $(SDL_CFLAGS) -Isrc tools/gps_marker_gpu_test.c src/render.c src/render_params.c src/rhi_gl.c src/rhi_gl_state.c src/tex_override.c -o build/gps_marker_gpu_gles_test $(SDL_LIBS) -lGLESv2 -lz -lm
	SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy ./build/gps_marker_gpu_gles_test

gps-route-test: tools/gps_route_test.c src/gps_marker.h src/nfsu2.h
	@mkdir -p build
	$(CC) -O2 -std=c99 -Wall -Wextra -Wno-unused-function $(SDL_CFLAGS) -Isrc tools/gps_route_test.c -o build/gps_route_test -lz -lm
	./build/gps_route_test

hud-blend-test: tools/hud_blend_test.c src/hud_asset.c src/hud_asset.h
	@mkdir -p build
	$(CC) -O2 -std=c99 -Wall -Wextra -Isrc tools/hud_blend_test.c src/hud_asset.c -o build/hud_blend_test -lm
	./build/hud_blend_test

# Keep the normal network coverage; restricted runs select the existing pure variants.
TEST_NETWORK ?= 1
tests: gps-route-test hud-blend-test shop-test shop-bar-test

lap-records-test: tools/lap_records_test.c src/lap_records.c src/lap_records.h src/save_atomic.h src/save_text.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/lap_records_test.c src/lap_records.c -o build/lap_records_test -lm
	./build/lap_records_test build
.PHONY: lap-records-test
hud-race-test: tools/hud_race_test.c src/drift_panel.h src/race_rules.h src/style_points.h src/hud_race.c src/hud_race.h src/hud.h src/hud_asset.c src/hud_asset.h src/ugui/ugui_codec.c
	@mkdir -p build
	$(CC) $(CFLAGS) -DSDL_MAIN_HANDLED $(filter-out -Dmain=SDL_main,$(SDL_CFLAGS)) -Isrc tools/hud_race_test.c src/hud_race.c src/hud_asset.c src/ugui/ugui_codec.c -o build/hud_race_test -lm
	./build/hud_race_test
.PHONY: hud-race-test

race-notices-test: tools/race_notices_test.c src/race_notices.h src/hud.h src/hud_race.c src/hud_race.h src/hud_asset.c src/hud_asset.h src/ugui/ugui_codec.c
	@mkdir -p build
	$(CC) $(CFLAGS) -DSDL_MAIN_HANDLED $(filter-out -Dmain=SDL_main,$(SDL_CFLAGS)) -Isrc tools/race_notices_test.c src/hud_race.c src/hud_asset.c src/ugui/ugui_codec.c -o build/race_notices_test -lm
	./build/race_notices_test
.PHONY: race-notices-test

style-points-test: tools/style_points_test.c src/style_points.h src/asset_chunks.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror -Isrc tools/style_points_test.c -o build/scratch/style_points_test -lm
	./build/scratch/style_points_test $(if $(filter .,$(DATA)),,"$(DATA)")

style-shortcuts-test: tools/style_shortcuts_test.c src/style_shortcuts.h src/drift_route.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror -Isrc tools/style_shortcuts_test.c -o build/scratch/style_shortcuts_test -lm
	./build/scratch/style_shortcuts_test

style-host-test: tools/style_host_test.c src/style_host.h src/style_shortcuts.h src/drift_route.h src/style_points.h src/style_popup.h src/hud.h src/hud_host.h src/drive_stage1.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror -DSDL_MAIN_HANDLED $(filter-out -Dmain=SDL_main,$(SDL_CFLAGS)) -Isrc tools/style_host_test.c -o build/scratch/style_host_test -lm
	./build/scratch/style_host_test

outrun-text-test: tools/outrun_text_test.c src/outrun_text.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror -Isrc tools/outrun_text_test.c -o build/scratch/outrun_text_test
	./build/scratch/outrun_text_test

style-popup-test: tools/style_popup_test.c src/style_popup.h src/ugui/ugui_strtab.c src/ugui/ugui_util.c
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror -Isrc tools/style_popup_test.c src/ugui/ugui_strtab.c src/ugui/ugui_util.c -o build/scratch/style_popup_test -lm
	./build/scratch/style_popup_test

style-contacts-test: tools/style_contacts_test.c src/ai.c src/physics.c src/world.c $(HDRS)
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror -ffunction-sections -fdata-sections $(SDL_CFLAGS) -Isrc tools/style_contacts_test.c src/ai.c src/physics.c src/world.c -Wl,--gc-sections -o build/scratch/style_contacts_test -lm
	./build/scratch/style_contacts_test

.PHONY: style-points-test style-shortcuts-test style-host-test style-popup-test style-contacts-test outrun-text-test

HUD_SCRIPT_SRC := src/ugui/ugui_fng.c src/ugui/ugui_anim.c src/ugui/ugui_util.c src/ugui/ugui_assets.c src/ugui/ugui_bundle.c src/ugui/ugui_strtab.c src/ugui/ugui_ffont.c src/ugui/ugui_tex.c

# M11 2-player HUD layouts (task BO). The loader under test is hud.c's own, so this
# links the same way hud-test does and needs a GL context; it skips (exit 77, never a
# pass) without $OPENUG2_DATA, which the game path cannot do without either.
hud-split-test: tools/hud_split_test.c src/hud.c $(HUD_SCRIPT_SRC) src/hud_race.c src/hud_race.h src/ugui/ugui_codec.c src/hud_asset.c src/hud_texture.c src/hud_baseline.c src/render.c src/render_params.c src/rhi_gl_state.c src/rhi_gl.c src/tex_override.c $(HDRS) src/generated_world_debug_shaders.h src/generated_shaders.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -DHUD_TEST_HOOKS -Isrc tools/hud_split_test.c src/hud.c $(HUD_SCRIPT_SRC) src/hud_race.c src/ugui/ugui_codec.c src/hud_asset.c src/hud_texture.c src/hud_baseline.c src/render.c src/render_params.c src/rhi_gl_state.c src/rhi_gl.c src/tex_override.c -o build/hud_split_test $(SDL_LIBS) $(GL_LIBS) -lz -lm
	OPENUG2_DATA="$${OPENUG2_DATA:-$(DATA)}" ./build/hud_split_test
.PHONY: hud-split-test

.DEFAULT_GOAL := $(GAME)   # keep `make` building the binary, not the generated header

provenance-check:
	python3 tools/provenance_check.py
	python3 tools/provenance_check_test.py
.PHONY: provenance-check

# Renderer-boundary gate (issue #14, P10): fail if any src/ file outside the GL
# backend names a GL header, a gl* entry point or a GL* type. The allowed GL
# owners are listed in tools/check_gl.sh: the backend, Dear ImGui's GL2 backend
# (debugui.cpp) and the ugui library's GL backend (ugui/ugui_gl.c) -- the two
# self-contained UI renderers that keep the GL context state themselves.
check-gl:
	@sh tools/check_gl.sh src
.PHONY: check-gl

# Auto-embed the F3 debug shaders so world_mesh.c has a CWD-independent fallback
# with no hand-maintained string copy. Relative input paths give stable array
# names src_world_debug_120_vert / _frag (+ *_len). Regenerated when either
# shader changes; a build-time artifact (gitignored, not committed).
# Both headers are written to $@.tmp and renamed only after every xxd succeeds, so
# a failed or interrupted run (e.g. xxd missing) cannot leave a partial header
# that make would later treat as up to date.
GEN := src/generated_world_debug_shaders.h src/generated_shaders.h
src/generated_world_debug_shaders.h: src/world_debug_120.vert src/world_debug_120.frag
	@( echo "/* AUTO-GENERATED from world_debug_120.vert/.frag by make -- do not edit */" && \
	  xxd -i src/world_debug_120.vert && xxd -i src/world_debug_120.frag ) > $@.tmp \
	  || { rm -f $@.tmp; exit 1; }
	@mv -f $@.tmp $@
# Renderer shader sources (src/shaders/), embedded the same way: arrays named
# src_shaders_<file>_<ext> (+ *_len), not NUL-terminated. Made static const so
# more than one file can include the header.
SHADERS := $(sort $(wildcard src/shaders/*.vert src/shaders/*.frag))
src/generated_shaders.h: $(SHADERS)
	@( echo "/* AUTO-GENERATED from src/shaders/ by make -- do not edit */" && \
	  for f in $(SHADERS); do xxd -i $$f || exit 1; done ) > $@.tmp \
	  || { rm -f $@.tmp; exit 1; }
	@sed 's/^unsigned/static const unsigned/' $@.tmp > $@.sed && mv -f $@.sed $@ \
	  || { rm -f $@.tmp $@.sed; exit 1; }
	@rm -f $@.tmp

ifneq ($(WINDOWS),)
# Preserve explicit `make nfsu2` calls while tracking the actual .exe output.
nfsu2: $(GAME)
.PHONY: nfsu2
endif

$(GAME): $(SRC) $(HDRS) $(GEN) $(LAN_TLS_CONFIG)
	$(CC) $(CFLAGS) $(LAN_TLS_FLAGS) $(SDL_CFLAGS) $(SRC) -o $(GAME) $(SDL_LIBS) $(GL_LIBS) $(UGUI_IMAGE_LIBS) $(LAN_TLS_LIBS) -lz -lm

# Explicit build variants. Both write the same `nfsu2` executable; the last
# target built is the one that is currently on disk.
normal: $(SRC) $(HDRS) $(GEN) $(LAN_TLS_CONFIG)
	$(CC) $(CFLAGS) $(LAN_TLS_FLAGS) $(SDL_CFLAGS) $(SRC) -o $(GAME) $(SDL_LIBS) $(GL_LIBS) $(UGUI_IMAGE_LIBS) $(LAN_TLS_LIBS) -lz -lm

menu: normal

# Dev build with the Dear ImGui debug overlay + freecam controls (`make debug`).
# The engine stays C; ImGui + the wrapper compile as C++ and link together.
CXX      ?= c++
IMGUI_DIR := third_party/imgui
IMGUI_OBJ := build/imgui.o build/imgui_draw.o build/imgui_tables.o build/imgui_widgets.o \
             build/imgui_impl_sdl2.o build/imgui_impl_opengl2.o build/debugui.o

build/%.o: $(IMGUI_DIR)/%.cpp
	@mkdir -p build
	$(CXX) -O2 $(SDL_CFLAGS) -I$(IMGUI_DIR) -c $< -o $@
build/%.o: $(IMGUI_DIR)/backends/%.cpp
	@mkdir -p build
	$(CXX) -O2 $(SDL_CFLAGS) -I$(IMGUI_DIR) -c $< -o $@
build/debugui.o: src/debugui.cpp src/rhi_gl_state.h src/race_log.h src/race.h src/debug.h src/race_ai_source.h src/car_config.h src/traffic_heatmap.h
	@mkdir -p build
	$(CXX) -O2 $(SDL_CFLAGS) -I$(IMGUI_DIR) -c src/debugui.cpp -o $@

DBG_OBJ := $(SRC:src/%.c=build/%.dbg.o)
build/%.dbg.o: src/%.c $(HDRS) $(GEN)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(LAN_TLS_FLAGS) $(SDL_CFLAGS) -DDEBUG_UI -c $< -o $@

build/lan.dbg.o build/lan_session.dbg.o: $(LAN_TLS_CONFIG)

debug: $(DBG_OBJ) $(IMGUI_OBJ)
	$(CXX) -O2 $(DBG_OBJ) $(IMGUI_OBJ) -o $(GAME) $(SDL_LIBS) $(GL_LIBS) $(UGUI_IMAGE_LIBS) $(LAN_TLS_LIBS) -lz -lm

# Gameplay camera vs docs/cleanroom-camera/test-vectors (docs/CAMERA.md). DATA may point
# at an install to also check the real GLOBALB through the loader (structure only);
# FULL may name a local full per-car table (tv01 columns) to compare values too.
camera-test: tools/camera_test.c src/camera.c src/camera.h src/nfsu2.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Isrc tools/camera_test.c src/camera.c -o build/scratch/camera_test -lm
	./build/scratch/camera_test docs/cleanroom-camera/test-vectors "$(DATA)" "$(FULL)"

.PHONY: camera-test

car-hull-test: tools/car_hull_test.c src/car_hull.h src/asset_chunks.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror -Isrc tools/car_hull_test.c -lm -o build/scratch/car_hull_test
	build/scratch/car_hull_test $(if $(wildcard $(OPENUG2_DATA)/CARS/PEUGOT/GEOMETRY.BIN),"$(OPENUG2_DATA)")

.PHONY: car-hull-test
tests: car-hull-test

crash-camera-test: tools/crash_camera_test.c src/crash_camera.c src/crash_camera.h src/camera.h src/gps_retail.c src/gps_retail.h src/road_sectors.c src/road_sectors.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror -Isrc tools/crash_camera_test.c src/crash_camera.c src/gps_retail.c src/road_sectors.c -lm -o build/scratch/crash_camera_test
	build/scratch/crash_camera_test $(if $(wildcard $(OPENUG2_DATA)/TRACKS/ROUTESL4RA/Routes4014F.bin),"$(OPENUG2_DATA)/TRACKS/ROUTESL4RA/Routes4014F.bin")

.PHONY: crash-camera-test
tests: crash-camera-test

ROAD_SPEED_SRC := src/road_speed.c src/road_speed_graph.c src/gps_retail.c src/road_sectors.c src/car_rating.c
ROAD_SPEED_HDR := $(ROAD_SPEED_SRC:.c=.h)
road-speed-graph-test: tools/road_speed_graph_test.c src/road_speed_graph.c src/road_speed_graph.h src/gps_retail.h src/road_sectors.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror -Isrc tools/road_speed_graph_test.c src/road_speed_graph.c -lm -o build/scratch/road_speed_graph_test
	build/scratch/road_speed_graph_test

road-speed-test: tools/road_speed_test.c $(ROAD_SPEED_SRC) $(ROAD_SPEED_HDR)
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror -Isrc tools/road_speed_test.c $(ROAD_SPEED_SRC) -lm -o build/scratch/road_speed_test
	build/scratch/road_speed_test $(if $(wildcard $(OPENUG2_DATA)/TRACKS/ROUTESL4RA/Routes4014F.bin),"$(OPENUG2_DATA)")

road-junction-test: tools/road_junction_test.c src/road_junction.c src/road_junction.h $(ROAD_SPEED_SRC) $(ROAD_SPEED_HDR)
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror -Isrc tools/road_junction_test.c src/road_junction.c $(ROAD_SPEED_SRC) -lm -o build/scratch/road_junction_test
	build/scratch/road_junction_test $(if $(wildcard $(OPENUG2_DATA)/TRACKS/ROUTESL4RA/Routes4014F.bin),"$(OPENUG2_DATA)")

.PHONY: road-speed-graph-test road-speed-test road-junction-test
tests: road-speed-graph-test road-speed-test road-junction-test

# Stage 1 drivetrain / acceleration vs docs/cleanroom-driving-physics/test-vectors
# (docs/cleanroom-driving-physics/IMPL_DESIGN.md). Pure maths tests: no SDL/GL.
drivetrain-test: tools/drivetrain_test.c src/drivetrain.c src/braking.c src/drivetrain.h src/braking.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/drivetrain_test.c src/drivetrain.c src/braking.c -o build/drivetrain_test -lm
	./build/drivetrain_test "$(VECTORS)"

.PHONY: drivetrain-test

# Tire marks vs docs/cleanroom-driving-physics/tire-marks/test-vectors
# (docs/cleanroom-driving-physics/tire-marks/IMPL_DESIGN.md). Pure maths: no SDL/GL.
TIRE_MARKS_VECTORS ?= docs/cleanroom-driving-physics/tire-marks/test-vectors
tire-marks-test: tools/tire_marks_test.c tools/test_json.h src/tire_marks.c src/tire_marks.h src/nfsu2.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc -Itools tools/tire_marks_test.c src/tire_marks.c -o build/tire_marks_test -lm
	./build/tire_marks_test "$(TIRE_MARKS_VECTORS)"

.PHONY: tire-marks-test

# GL regression of the mark pass (SPEC TM-15): hidden SDL/GL window, no game data.
tire-marks-render-test: tools/tire_marks_render_test.c tools/test_json.h src/tire_marks.c src/tire_marks.h src/render.c src/render_params.c src/rhi_gl_state.c src/rhi_gl.c src/tex_override.c src/render.h src/nfsu2.h src/generated_shaders.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc -Itools tools/tire_marks_render_test.c src/tire_marks.c src/render.c src/render_params.c src/rhi_gl_state.c src/rhi_gl.c src/tex_override.c -o build/tire_marks_render_test $(SDL_LIBS) $(GL_LIBS) -lz -lm
	./build/tire_marks_render_test "$(TIRE_MARKS_VECTORS)"

.PHONY: tire-marks-render-test

world-instance-test: tools/world_instance_test.c src/world_instance.c $(SHOP_DOOR_SRC) src/physics.c src/physics.h src/world_instance.h src/scenery_cull.h src/world_capture_policy.h src/nfsu2.h src/world_group_reader.h src/world_scenery.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) '-DWINST_UNION_BYTES=(5*sizeof(N2Mesh))' -DWORLD_INSTANCE_TESTING -Isrc tools/world_instance_test.c src/world_instance.c $(SHOP_DOOR_SRC) src/physics.c -o build/world_instance_test -lm
	./build/world_instance_test

vinyl-census: tools/vinyl_census.c src/nfsu2.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/vinyl_census.c -o build/vinyl_census -lm

vinyl-catalog-check: tools/vinyl_catalog_check.c src/nfsu2.h src/fe_vinyl.h src/career.c src/career.h src/career_data.c src/career_data.h src/garage.h
	@mkdir -p build
	$(CC) -O2 -std=c99 -Wall -Wextra -Wno-unused-function -D_DEFAULT_SOURCE -Isrc -Isrc/ugui tools/vinyl_catalog_check.c src/career.c src/career_data.c src/settings.c -o build/vinyl_catalog_check -lz -lm $(SDL_LIBS)
	@if [ -z "$$OPENUG2_DATA" ]; then echo "SKIP: OPENUG2_DATA not set"; exit 77; fi; ./build/vinyl_catalog_check "$$OPENUG2_DATA"

texkey-probe: tools/texkey_probe.c src/nfsu2.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/texkey_probe.c -o build/texkey_probe -lz -lm

car-material-test: tools/car_material_test.c src/nfsu2.h src/car_config.h src/car_mod.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/car_material_test.c -o build/car_material_test -lm
	./build/car_material_test

build/scratch/car_glass_check: tools/car_glass_check.c src/nfsu2.h src/car_lighting.c src/car_lighting.h src/render_params.h src/fe_showroom_car.h src/fe_showroom_stance.h src/car_config.h src/career_data.c src/career_data.h src/nis_anim.c src/nis_anim.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror -Isrc tools/car_glass_check.c src/car_lighting.c src/career_data.c src/nis_anim.c -o $@ -lz -lm

.PHONY: car-glass-test
car-glass-test: build/scratch/car_glass_check
	@if [ -n "$(OPENUG2_DATA)" ]; then build/scratch/car_glass_check "$(OPENUG2_DATA)"; else echo "SKIP: car-glass-test needs OPENUG2_DATA"; fi

tests: car-glass-test

# Read-only reader for a retail NFSU2 PC profile save. Builds the dump tool only: a retail save is
# user data and is never part of the repo, so run it by hand, e.g.
#   ./build/retail_save_dump ~/saves/Player.sav --cars "$$OPENUG2_DATA"
# Layout and the evidence per field: docs/parity/RETAIL-SAVE.md.
retail-save-dump: tools/retail_save_dump.c src/retail_save.c src/retail_save.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/retail_save_dump.c src/retail_save.c -o build/retail_save_dump
.PHONY: retail-save-dump

# Regression for the dumper's exit status: a rejected file must not look like a successful read, or a
# script that pipes the dump somewhere starts believing the save was parsed. The bad inputs are
# synthesized — all zeros, a 20CM container whose stored total (0) contradicts its size, and 512
# random bytes with no NUL among them, which is the case the container scan cannot stop on early.
# None needs a save, so this could join a gate. Both the single-file and multi-file forms are checked,
# because the bug lived in the loop that accumulated results across arguments.
retail-save-dump-check: retail-save-dump
	@rm -rf build/retail-save-dump-check
	@mkdir -p build/retail-save-dump-check
	@cd build/retail-save-dump-check && \
	  head -c 4096 /dev/zero > zeros.sav && \
	  printf '20CM' > notcont.sav && head -c 4092 /dev/zero >> notcont.sav && \
	  head -c 8192 /dev/urandom | tr -d '\0' | head -c 512 > junk.sav && \
	  rc=0; \
	  for f in zeros.sav notcont.sav junk.sav; do \
	    if ../../build/retail_save_dump $$f >/dev/null 2>&1; then \
	      echo "retail-save-dump-check: $$f rejected yet exit status was 0" >&2; rc=1; \
	    fi; \
	  done; \
	  if ../../build/retail_save_dump zeros.sav junk.sav >/dev/null 2>&1; then \
	    echo "retail-save-dump-check: two bad files, exit 0" >&2; rc=1; \
	  fi; \
	  test $$rc -eq 0 && echo "retail-save-dump-check: PASS — rejected files exit non-zero"
	@rm -rf build/retail-save-dump-check
.PHONY: retail-save-dump-check

# Imports a retail save as an OpenUG2 profile. Build-only for the same reason as above; run by hand:
#   ./build/retail_save_import ~/saves/Player.sav "$$HOME/.local/share/OpenUG2/NFS Underground 2"
# The retail file is opened read-only, an existing profile is never overwritten, and the result is
# re-read through the game's own loader before the tool exits 0.
retail-save-import: tools/retail_save_import.c src/retail_save.c src/retail_save.h \
                    src/retail_import.c src/retail_import.h src/fe_profile.c src/fe_profile.h \
                    src/settings.c src/settings.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/retail_save_import.c src/retail_save.c src/retail_import.c \
	  src/fe_profile.c src/settings.c -o build/retail_save_import $(SETTINGS_LIBS) -lm
.PHONY: retail-save-import

# Proof that the result survives the front end's own profile layer: imports a save, drives
# fep_load/fep_save/st_profile_load over it and checks the three proven scalars against the retail
# reader. Needs a save, which is user data and not in the repo:
#   make retail-import-check SAV=/path/to/Player.sav
retail-import-check: build/retail_import_check
	@test -n "$(SAV)" || { echo "retail-import-check: pass SAV=/path/to/Player.sav" >&2; exit 2; }
	@test -r "$(SAV)" || { echo "retail-import-check: cannot read $(SAV)" >&2; exit 2; }
	@mkdir -p build/scratch/retail-import-check
	RUN=$$(mktemp -d build/scratch/retail-import-check/run.XXXXXX) && \
	  ./build/retail_import_check "$(SAV)" "$$RUN/scratch"; RC=$$?; \
	  rm -rf "$$RUN"; exit $$RC
build/retail_import_check: tools/retail_import_check.c src/retail_save.c src/retail_import.c src/fe_profile.c src/settings.c
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/retail_import_check.c src/retail_save.c src/retail_import.c \
	  src/fe_profile.c src/settings.c -o $@ $(SETTINGS_LIBS) -lm
.PHONY: retail-import-check

# HUD maths only: no GL calls are executed, but hud.c still references the GL
# symbols, so the link needs the same libraries as the engine.
hud-test: tools/hud_test.c src/hud.c $(HUD_SCRIPT_SRC) src/hud_race.c src/hud_race.h src/hud_outcome.h src/ugui/ugui_codec.c src/hud.h src/hud_host.h src/hud_asset.h src/hud_baseline.h src/hud_texture.h src/audio.h src/render.c src/render_params.c src/render.h src/rhi_gl_state.c src/rhi_gl.c src/tex_override.c src/nfsu2.h src/generated_shaders.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/hud_test.c src/hud.c $(HUD_SCRIPT_SRC) src/hud_race.c src/ugui/ugui_codec.c src/hud_asset.c src/hud_texture.c src/hud_baseline.c src/render.c src/render_params.c src/rhi_gl_state.c src/rhi_gl.c src/tex_override.c \
		-o build/hud_test $(SDL_LIBS) $(GL_LIBS) -lz -lm
	./build/hud_test


# Asset-free native check of the baseline HUD's caller state.
hud-state-test: tools/hud_state_test.c src/render.c src/render_params.c src/hud_baseline.c src/hud_asset.c src/hud_texture.c src/rhi_gl.c src/rhi_gl_state.c src/tex_override.c $(HDRS) $(GEN)
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/hud_state_test.c src/render.c src/render_params.c src/hud_baseline.c src/hud_asset.c src/hud_texture.c src/rhi_gl.c src/rhi_gl_state.c src/tex_override.c -o build/hud_state_test $(SDL_LIBS) $(GL_LIBS) -lz -lm
	./build/hud_state_test
.PHONY: hud-state-test

# Asset-free check that the authored hud_draw hands the caller's vertex-attribute descriptions and element-buffer binding back
# (uses the hud_test_white_widget hook, compiled in only here).
hud-caller-state-test: tools/hud_caller_state_test.c src/hud.c $(HUD_SCRIPT_SRC) src/hud_race.c src/ugui/ugui_codec.c src/hud_asset.c src/hud_texture.c src/hud_baseline.c src/render.c src/render_params.c src/rhi_gl_state.c src/rhi_gl.c src/tex_override.c $(HDRS) $(GEN)
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -DHUD_TEST_HOOKS -Isrc tools/hud_caller_state_test.c src/hud.c $(HUD_SCRIPT_SRC) src/hud_race.c src/ugui/ugui_codec.c src/hud_asset.c src/hud_texture.c src/hud_baseline.c src/render.c src/render_params.c src/rhi_gl_state.c src/rhi_gl.c src/tex_override.c -o build/hud_caller_state_test $(SDL_LIBS) $(GL_LIBS) -lz -lm
	./build/hud_caller_state_test
.PHONY: hud-caller-state-test

world-render-test: tools/world_render_test.c src/nfsu2.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/world_render_test.c -o build/world_render_test -lm
	./build/world_render_test

world-resident-test: tools/world_resident_test.c src/world_resident.c src/loader_task.c src/world.c src/resource.c src/world_instance.c $(SHOP_DOOR_SRC) src/render.c src/render_params.c src/rhi_gl_state.c src/rhi_gl.c src/tex_override.c src/physics.c $(HDRS) src/generated_shaders.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -DWORLD_RESIDENT_TESTING -Isrc tools/world_resident_test.c src/world_resident.c src/loader_task.c src/world.c src/resource.c src/world_instance.c $(SHOP_DOOR_SRC) src/render.c src/render_params.c src/rhi_gl_state.c src/rhi_gl.c src/tex_override.c src/physics.c -o build/world_resident_test $(SDL_LIBS) $(GL_LIBS) -lz -lm
	./build/world_resident_test

physics-clock-test: tools/physics_clock_test.c src/physics.c src/physics.h src/nfsu2.h src/ai.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/physics_clock_test.c src/physics.c -o build/physics_clock_test -lm
	./build/physics_clock_test

.PHONY: physics-clock-test

district-collision-test: tools/district_collision_test.c src/physics.c src/physics.h src/nfsu2.h src/inplace_sort.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/district_collision_test.c src/physics.c -o build/district_collision_test -lm
	./build/district_collision_test

ground-motion-test: tools/ground_motion_test.c src/ground_motion.h src/world.c src/resource.c src/world_instance.c $(SHOP_DOOR_SRC) src/render.c src/render_params.c src/rhi_gl_state.c src/rhi_gl.c src/tex_override.c src/physics.c $(HDRS) src/generated_shaders.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/ground_motion_test.c src/world.c src/resource.c src/world_instance.c $(SHOP_DOOR_SRC) src/render.c src/render_params.c src/rhi_gl_state.c src/rhi_gl.c src/tex_override.c src/physics.c -o build/ground_motion_test $(SDL_LIBS) $(GL_LIBS) -lz -lm
	./build/ground_motion_test

ug2-track-collision-test: tools/ug2_track_collision_test.c src/ug2_track_collision.h src/asset_chunks.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/ug2_track_collision_test.c -o build/ug2_track_collision_test -lm
	./build/ug2_track_collision_test

.PHONY: ug2-track-collision-test

# S5-11: world polygon attribute -> numeric surface ID vectors (surface_mapping.json).
surface-mapping-test: tools/surface_mapping_test.c tools/test_json.h src/contact.c src/contact.h src/resistance.c src/braking.c src/ug2_track_collision.h src/asset_chunks.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/surface_mapping_test.c src/contact.c src/resistance.c src/braking.c -o build/surface_mapping_test -lm
	./build/surface_mapping_test

.PHONY: surface-mapping-test

# S5-11 lookup acceleration: indexed select vs a brute-force reference over
# synthetic sets (equivalence) plus a 100k-polygon timing comparison.
surface-index-test: tools/surface_index_test.c src/ug2_track_collision.h src/asset_chunks.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/surface_index_test.c -o build/surface_index_test -lm
	./build/surface_index_test

.PHONY: surface-index-test

WORLD_LOAD_TEST_SRC := tools/world_load_test.c src/world.c src/resource.c src/world_instance.c $(SHOP_DOOR_SRC) \
                       src/render.c src/render_params.c src/rhi_gl_state.c src/rhi_gl.c src/tex_override.c src/physics.c

.PHONY: world-load-test
world-load-test: $(WORLD_LOAD_TEST_SRC) $(HDRS) src/generated_shaders.h
	@mkdir -p build
	$(CC) $(CFLAGS) -DSDL_MAIN_HANDLED $(filter-out -Dmain=SDL_main,$(SDL_CFLAGS)) -Isrc $(WORLD_LOAD_TEST_SRC) -o build/world_load_test $(SDL_LIBS) $(GL_LIBS) -lz -lm
	./build/world_load_test
tests: world-load-test

world-collision-test: tools/world_collision_test.c src/world.c src/resource.c src/world_instance.c $(SHOP_DOOR_SRC) src/render.c src/render_params.c src/rhi_gl_state.c src/rhi_gl.c src/tex_override.c src/physics.c $(HDRS) src/generated_shaders.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/world_collision_test.c src/world.c src/resource.c src/world_instance.c $(SHOP_DOOR_SRC) src/render.c src/render_params.c src/rhi_gl_state.c src/rhi_gl.c src/tex_override.c src/physics.c -o build/world_collision_test $(SDL_LIBS) $(GL_LIBS) -lz -lm
	./build/world_collision_test

traffic-heatmap-test: tools/traffic_heatmap_test.c src/traffic_heatmap.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/traffic_heatmap_test.c -o build/traffic_heatmap_test -lm
	./build/traffic_heatmap_test

ifeq ($(UNAME),Linux)
AI_ALLOC_GUARD_FLAGS := -DAI_ALLOC_GUARD -Wl,--wrap=malloc,--wrap=calloc,--wrap=realloc,--wrap=free,--wrap=qsort
endif
ai-drive-test: tools/ai_drive_test.c src/ai.c src/world.c src/resource.c src/world_instance.c src/render.c src/render_params.c src/rhi_gl_state.c src/rhi_gl.c src/tex_override.c src/physics.c $(SHOP_DOOR_SRC) $(HDRS) src/generated_shaders.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) $(AI_ALLOC_GUARD_FLAGS) $(SDL_CFLAGS) -Isrc tools/ai_drive_test.c src/ai.c src/world.c src/resource.c src/world_instance.c src/render.c src/render_params.c src/rhi_gl_state.c src/rhi_gl.c src/tex_override.c src/physics.c $(SHOP_DOOR_SRC) -o build/ai_drive_test $(SDL_LIBS) $(GL_LIBS) -lz -lm
	./build/ai_drive_test
tests: ai-drive-test

fence-impact-test: tools/fence_impact_test.c src/ai.c src/world.c src/resource.c src/world_instance.c $(SHOP_DOOR_SRC) src/render.c src/render_params.c src/rhi_gl_state.c src/rhi_gl.c src/tex_override.c src/physics.c $(HDRS) src/generated_shaders.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/fence_impact_test.c src/ai.c src/world.c src/resource.c src/world_instance.c $(SHOP_DOOR_SRC) src/render.c src/render_params.c src/rhi_gl_state.c src/rhi_gl.c src/tex_override.c src/physics.c -o build/fence_impact_test $(SDL_LIBS) $(GL_LIBS) -lz -lm
	./build/fence_impact_test

.PHONY: fence-impact-test

race-log-test: tools/race_log_test.c src/race_log.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/race_log_test.c -o build/race_log_test
	./build/race_log_test

race-ai-test: tools/race_ai_test.c src/ai.c src/world.c src/resource.c src/world_instance.c $(SHOP_DOOR_SRC) src/render.c src/render_params.c src/rhi_gl_state.c src/rhi_gl.c src/tex_override.c src/physics.c $(HDRS) src/generated_shaders.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/race_ai_test.c src/ai.c src/world.c src/resource.c src/world_instance.c $(SHOP_DOOR_SRC) src/render.c src/render_params.c src/rhi_gl_state.c src/rhi_gl.c src/tex_override.c src/physics.c -o build/race_ai_test $(SDL_LIBS) $(GL_LIBS) -lz -lm
	TMPDIR=build/scratch ./build/race_ai_test
tests: race-ai-test

# Local asset check: optional --drive [event-id] runs normal physics/contact.
race-events-check: tools/race_events_check.c tools/contact_audit.h src/ai.c src/world.c src/resource.c src/world_instance.c $(SHOP_DOOR_SRC) src/render.c src/render_params.c src/rhi_gl_state.c src/rhi_gl.c src/tex_override.c src/physics.c $(HDRS) src/generated_shaders.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -DWORLD_INSTANCE_TESTING -Isrc tools/race_events_check.c src/ai.c src/world.c src/resource.c src/world_instance.c $(SHOP_DOOR_SRC) src/render.c src/render_params.c src/rhi_gl_state.c src/rhi_gl.c src/tex_override.c src/physics.c -o build/race_events_check $(SDL_LIBS) $(GL_LIBS) -lz -lm

career-closures-test: tools/career_closures_test.c src/ai.c src/career_closures.h src/gps_retail.c src/road_sectors.c src/career_data.c src/career.c src/settings.c src/world.c src/resource.c src/world_instance.c $(SHOP_DOOR_SRC) src/render.c src/render_params.c src/rhi_gl_state.c src/rhi_gl.c src/tex_override.c src/physics.c $(HDRS) src/generated_shaders.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/career_closures_test.c src/gps_retail.c src/road_sectors.c $(CAREER_CORE) src/world.c src/resource.c src/world_instance.c $(SHOP_DOOR_SRC) src/render.c src/render_params.c src/rhi_gl_state.c src/rhi_gl.c src/tex_override.c src/physics.c -o build/career_closures_test $(SDL_LIBS) $(GL_LIBS) -lz -lm
	@build/career_closures_test "$(OPENUG2_DATA)"; status=$$?; if [ $$status -ne 77 ]; then exit $$status; fi
.PHONY: career-closures-test
tests: career-closures-test

shop-markers-test: tools/shop_markers_test.c src/event_markers.h src/shop_markers.h src/shop_fx.h src/render_sprite.h src/nfsu2.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/shop_markers_test.c -o build/shop_markers_test -lz -lm
	./build/shop_markers_test "$(OPENUG2_DATA)"
.PHONY: shop-markers-test
tests: shop-markers-test

nos-purge-test: tools/nos_purge_test.c src/nos_purge.h src/shop_markers.h src/shop_fx.h src/render_sprite.h src/nfsu2.h src/split_view.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/nos_purge_test.c -o build/nos_purge_test -lz -lm
	./build/nos_purge_test "$(OPENUG2_DATA)"
.PHONY: nos-purge-test
tests: nos-purge-test

world-group-test: tools/world_group_test.c src/world_group_reader.h
	@mkdir -p build
	$(CC) $(CFLAGS) tools/world_group_test.c -o build/world_group_test
	./build/world_group_test

world-group-audit: tools/world_group_audit.c src/world_group_reader.h src/world_scenery.h src/world_instance.c src/world_instance.h src/nfsu2.h $(SHOP_DOOR_SRC)
	@mkdir -p build
	$(CC) $(CFLAGS) tools/world_group_audit.c $(SHOP_DOOR_SRC) -o build/world_group_audit -lm

route-membership-audit: tools/m160_route_audit.c src/world_group_reader.h src/world_scenery.h src/world_instance.c src/world_instance.h src/nfsu2.h $(SHOP_DOOR_SRC)
	@mkdir -p build
	$(CC) $(CFLAGS) tools/m160_route_audit.c $(SHOP_DOOR_SRC) -o build/m160_route_audit -lm

# GL-free route ground-coverage audit (roadmap item 5). Needs retail data to run:
#   ./build/route_coverage_audit DATA/TRACKS [--source paths|lanes|freeroam]
route-coverage-audit: tools/route_coverage_audit.c src/world_group_reader.h src/world_scenery.h src/world_instance.c src/world_instance.h src/nfsu2.h $(SHOP_DOOR_SRC)
	@mkdir -p build
	$(CC) $(CFLAGS) tools/route_coverage_audit.c $(SHOP_DOOR_SRC) -o build/route_coverage_audit -lm

.PHONY: wheel-spinner-test
wheel-spinner-test: tools/wheel_spinner_test.c src/wheel_spinner.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/wheel_spinner_test.c -o build/wheel_spinner_test -lm
	./build/wheel_spinner_test

wheel-render-test: tools/wheel_render_test.c src/render.c src/render_params.c src/rhi_gl_state.c src/rhi_gl.c src/tex_override.c src/render.h src/nfsu2.h src/generated_shaders.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/wheel_render_test.c src/render.c src/render_params.c src/rhi_gl_state.c src/rhi_gl.c src/tex_override.c -o build/wheel_render_test $(SDL_LIBS) $(GL_LIBS) -lz -lm
	./build/wheel_render_test

wheel-reload-test: tools/wheel_reload_test.c tools/make_wheel_test.c $(SRC) $(HDRS) $(GEN)
	@mkdir -p build
ifeq ($(UNAME),Linux)
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -ffunction-sections -fdata-sections -Isrc tools/make_wheel_test.c src/render.c \
		-Wl,--gc-sections,--wrap=malloc,--wrap=calloc,--wrap=free -o build/make_wheel_test -lm
	./build/make_wheel_test
endif
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/wheel_reload_test.c $(filter-out src/main.c,$(SRC)) -o build/wheel_reload_test $(SDL_LIBS) $(GL_LIBS) $(UGUI_IMAGE_LIBS) -lz -lm
	./build/wheel_reload_test

.PHONY: wheel-reload-test

body-kit-test: wheel-reload-test
modification-test: wheel-reload-test
.PHONY: modification-test
.PHONY: body-kit-test

# UG2 parameter block layout: std140 rules + every ug2.* uniform present.
.PHONY: param-layout-test
param-layout-test: tools/param_layout_test.c src/render_params.c src/render_params.h src/rhi.h src/rhi_gl.c src/rhi_gl_state.c src/generated_shaders.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/param_layout_test.c src/render_params.c src/rhi_gl.c src/rhi_gl_state.c -o build/param_layout_test $(SDL_LIBS) $(GL_LIBS)
	./build/param_layout_test

.PHONY: ug2-layout-test
ug2-layout-test: tools/ug2_layout_test.c src/render_params.h src/rhi.h src/shaders/vk/ug2.vert src/shaders/vk/ug2.frag
	@mkdir -p build/ug2-layout
	$(CC) $(CFLAGS) -std=c11 -Isrc tools/ug2_layout_test.c -o build/ug2-layout/check$(EXEEXT)
	$(VK_GLSLANG) -V --target-env vulkan1.0 -l -q --reflect-all-block-variables -o build/ug2-layout/ug2.vert.spv src/shaders/vk/ug2.vert > build/ug2-layout/vert.log || { cat build/ug2-layout/vert.log; exit 1; }
	$(VK_GLSLANG) -V --target-env vulkan1.0 -l -q --reflect-all-block-variables -o build/ug2-layout/ug2.frag.spv src/shaders/vk/ug2.frag > build/ug2-layout/frag.log || { cat build/ug2-layout/frag.log; exit 1; }
	./build/ug2-layout/check$(EXEEXT) build/ug2-layout/vert.log build/ug2-layout/frag.log

.PHONY: rhi-pipeline-test
rhi-pipeline-test: tools/rhi_pipeline_test.c src/rhi.h src/rhi_gl.c src/rhi_gl_state.c src/rhi_gl_state.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/rhi_pipeline_test.c src/rhi_gl.c src/rhi_gl_state.c -o build/rhi_pipeline_test $(SDL_LIBS) $(GL_LIBS)
	./build/rhi_pipeline_test

light-state-test: tools/light_state_test.c tools/legacy_draw.h src/render.c src/render_params.c src/rhi_gl_state.c src/rhi_gl.c src/tex_override.c src/render.h src/nfsu2.h src/generated_shaders.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/light_state_test.c src/render.c src/render_params.c src/rhi_gl_state.c src/rhi_gl.c src/tex_override.c -o build/light_state_test $(SDL_LIBS) $(GL_LIBS) -lz -lm
	./build/light_state_test

world-texture-test: tools/world_texture_test.c src/world.c src/resource.c src/world_instance.c $(SHOP_DOOR_SRC) src/world_resident.c src/loader_task.c src/render.c src/render_params.c src/rhi_gl_state.c src/rhi_gl.c src/tex_override.c src/physics.c $(HDRS) src/world.h src/generated_shaders.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -DWORLD_TEXTURE_TESTING -Isrc tools/world_texture_test.c src/world.c src/resource.c src/world_instance.c $(SHOP_DOOR_SRC) src/world_resident.c src/loader_task.c src/render.c src/render_params.c src/rhi_gl_state.c src/rhi_gl.c src/tex_override.c src/physics.c -o build/world_texture_test $(SDL_LIBS) $(GL_LIBS) -lz -lm
	./build/world_texture_test

world-cli-test: nfsu2
	@set +e; \
	./nfsu2 --spawn >/dev/null 2>&1; spawn_missing=$$?; \
	./nfsu2 --heading >/dev/null 2>&1; heading_missing=$$?; \
	./nfsu2 --spawn malformed >/dev/null 2>&1; spawn_bad=$$?; \
	./nfsu2 --heading malformed >/dev/null 2>&1; heading_bad=$$?; \
	./nfsu2 --scenery-preview >/dev/null 2>&1; scenery_missing=$$?; \
	./nfsu2 --scenery-preview banana >/dev/null 2>&1; scenery_bad=$$?; \
	./nfsu2 --scenery-preview free --instance-audit >/dev/null 2>&1; scenery_legacy=$$?; \
	./nfsu2 --world2 --spawn start --track STREAML4RA --scenery-preview free >/dev/null 2>&1; scenery_live=$$?; \
	./nfsu2 /nonexistent/openug-test-data --world2 --spawn start --track STREAML4RA --scenery-preview free --shot /dev/null --static-spawn-audit STREAML4RA >/dev/null 2>&1; scenery_spawn=$$?; \
	./nfsu2 /nonexistent/openug-test-data --world2 --spawn start --track STREAML4RA --scenery-preview free --shot /dev/null --surface-stack STREAML4RA 0 0 >/dev/null 2>&1; scenery_stack=$$?; \
	./nfsu2 build/no-such-data-root --track STREAML4RA --world2 --spawn start \
	  --objdump /dev/null >/dev/null 2>&1; world2_load_fail=$$?; \
	./nfsu2 --resident-audit 1400 0 0 --spawn start --track STREAML4RA \
	  >/dev/null 2>&1; resident_legacy=$$?; \
	./nfsu2 --world2 --resident-audit 1400 0 0 --spawn start --track ALL \
	  >/dev/null 2>&1; resident_all=$$?; \
	./nfsu2 --world2 --resident-audit 1400 0 0 --spawn start --track STREAML4RA \
	  --event 4001 >/dev/null 2>&1; resident_race=$$?; \
	./nfsu2 build/no-such-data-root --world2 --resident-audit 1400 0 0 \
	  --spawn start --track STREAML4RA >/dev/null 2>&1; resident_valid=$$?; \
	./nfsu2 --resident-route-audit /tmp/openug-rra --spawn start \
	  --track STREAML4RA >/dev/null 2>&1; resident_route_legacy=$$?; \
	./nfsu2 --world2 --resident-route-audit /tmp/openug-rra --spawn start \
	  --track STREAML4RA --event 4001 >/dev/null 2>&1; resident_route_race=$$?; \
	./nfsu2 build/no-such-data-root --world2 \
	  --resident-route-audit /tmp/openug-rra --spawn start \
	  --track STREAML4RA >/dev/null 2>&1; resident_route_valid=$$?; \
	if test $$spawn_missing -eq 2 && test $$heading_missing -eq 2 && \
	   test $$spawn_bad -eq 2 && test $$heading_bad -eq 2 && \
	   test $$scenery_missing -eq 2 && test $$scenery_bad -eq 2 && \
	   test $$scenery_legacy -eq 1 && test $$scenery_live -eq 2 && \
	   test $$scenery_spawn -eq 2 && test $$scenery_stack -eq 2 && \
	   test $$world2_load_fail -eq 1 && test $$resident_legacy -eq 1 && \
	   test $$resident_all -eq 2 && test $$resident_race -eq 2 && \
	   test $$resident_valid -eq 1 && test $$resident_route_legacy -eq 1 && \
	   test $$resident_route_race -eq 2 && test $$resident_route_valid -eq 1; then \
	  echo "world_cli_test: PASS"; \
	else \
	  echo "world_cli_test: FAIL missing-spawn=$$spawn_missing missing-heading=$$heading_missing bad-spawn=$$spawn_bad bad-heading=$$heading_bad world2-load=$$world2_load_fail scenery-missing=$$scenery_missing scenery-bad=$$scenery_bad scenery-legacy=$$scenery_legacy scenery-live=$$scenery_live scenery-spawn=$$scenery_spawn scenery-stack=$$scenery_stack resident-legacy=$$resident_legacy resident-all=$$resident_all resident-race=$$resident_race resident-valid=$$resident_valid resident-route-legacy=$$resident_route_legacy resident-route-race=$$resident_route_race resident-route-valid=$$resident_route_valid"; \
	  exit 1; \
	fi

# Real GL/readback check; output is retained for visual inspection on failure.
ifeq ($(origin DATA),file)
render-resolution-test: DATA = $(or $(OPENUG2_DATA),.)
endif
render-resolution-test: nfsu2
	@mkdir -p build/scratch
	@set -e; capture_dir=$$(mktemp -d "$${TMPDIR:-$(CURDIR)/build/scratch}/openug2-resolution.XXXXXX"); \
	echo "render_resolution_test: captures in $$capture_dir"; \
	for size in 1920x1080 3840x2160 1919x1079 960x600; do \
	  set --; test "$$size" = 1920x1080 || set -- --resolution "$$size"; \
	  ./nfsu2 "$(DATA)" --car MIATA --track STREAML4RA --heading 0 \
	    --shot-empty --shot-yaw 90 --shot-pitch -25 --frames 1 "$$@" \
	    --shot "$$capture_dir/$$size.png" >"$$capture_dir/$$size.log" 2>&1 \
	    || { cat "$$capture_dir/$$size.log"; exit 1; }; \
	  set -- $$(od -An -tu1 -j16 -N8 "$$capture_dir/$$size.png"); \
	  test $$# -eq 8; \
	  width=$$(( $$1*16777216 + $$2*65536 + $$3*256 + $$4 )); \
	  height=$$(( $$5*16777216 + $$6*65536 + $$7*256 + $$8 )); \
	  test "$$width" = "$${size%x*}" && test "$$height" = "$${size#*x}" \
	    || { echo "render_resolution_test: FAIL $$size got $${width}x$${height}"; exit 1; }; \
	done; echo 'render_resolution_test: PASS'

resolution-cli-test: nfsu2
	@set +e; \
	./nfsu2 --resolution >/dev/null 2>&1; \
	test $$? -eq 2 || { echo 'resolution_cli_test: FAIL missing size'; exit 1; }; \
	for size in '' 0x1080 1920x0 63x1080 1920x63 7681x1080 1920x4321 \
	  -1920x1080 1920 1920X1080 1920x1080junk 1920x1080x1 \
	  999999999999999999999x1080; do \
	  ./nfsu2 --resolution "$$size" >/dev/null 2>&1; \
	  test $$? -eq 2 || { echo "resolution_cli_test: FAIL invalid $$size"; exit 1; }; \
	done; \
	for size in 64x64 960x600 1920x1080 3840x2160 7680x4320 1919x1079; do \
	  ./nfsu2 build/no-such-data-root --resolution "$$size" --instance-audit >/dev/null 2>&1; \
	  test $$? -eq 1 || { echo "resolution_cli_test: FAIL valid $$size"; exit 1; }; \
	done; echo 'resolution_cli_test: PASS'

ai-drive-cli-test: nfsu2
	@set +e; \
	for args in '--ai-drive-audit' '--ai-drive-audit /tmp/ai' \
	  '--ai-drive-audit /tmp/ai --event 4201 --frames 0' \
	  '--ai-drive-audit /tmp/ai --event 4201 --shot /tmp/ai.png' \
	  '--ai-drive-audit /tmp/ai --event 4201 --spawn 0,0' \
	  '--ai-drive-audit /tmp/ai --event 4201 --race-audit /tmp/ra' \
	  '--ai-drive-audit /tmp/ai --event 4201 --resident-drive-audit /tmp/rda' \
	  '--ai-drive-audit /tmp/ai --event 4201 --track ALL' \
	  '--ai-drive-audit /tmp/ai --event 4201 --track STREAML4RB'; do \
	  ./nfsu2 build/no-such-data-root $$args >/dev/null 2>&1; \
	  test $$? -eq 2 || { echo "ai_drive_cli_test: FAIL $$args"; exit 1; }; \
	done; echo 'ai_drive_cli_test: PASS'

# OpenGL ES 2.0 (embedded/mobile). Cross-compile e.g.:
#   CC=aarch64-linux-gnu-gcc make gles
gles: $(SRC) $(HDRS) $(GEN) $(LAN_TLS_CONFIG)
	$(CC) $(CFLAGS) $(LAN_TLS_FLAGS) -DN2_GLES $(SDL_CFLAGS) $(SRC) -o $(GAME) $(SDL_LIBS) -lGLESv2 $(UGUI_IMAGE_LIBS) $(LAN_TLS_LIBS) -lz -lm

# iOS engine build checked on a Linux host (the app itself is built by ios/project.yml).
# -Iios/include comes first so the SHA-256 shim wins over the system openssl/sha.h.
IOS_HOST ?= build/nfsu2-ios-host
ios-host: $(SRC) $(HDRS) $(GEN) ios/platform_ios.c
	@mkdir -p build
	$(CC) -Iios/include $(CFLAGS) $(LAN_TLS_FLAGS) -DN2_GLES -DN2_IOS $(SDL_CFLAGS) $(SRC) ios/platform_ios.c -o $(IOS_HOST) $(SDL_LIBS) -lGLESv2 $(shell pkg-config --libs libpng) $(LAN_TLS_LIBS) -lz -lm

# Opt-in compiler stack-frame regression check; does not run the game.
.PHONY: check-ios-stack
check-ios-stack: $(GEN)
	python3 tools/ios_stack_check.py $(CC) -Iios/include $(CFLAGS) $(LAN_TLS_FLAGS) -DN2_GLES -DN2_IOS $(SDL_CFLAGS)

run: $(GAME)
	./$(GAME) "$(DATA)"

clean:
	rm -f nfsu2 nfsu2.exe nfsu2-vk nfsu2-vk.exe *.png $(GEN) src/generated_shaders_vk.h
	rm -rf build

.PHONY: route-coverage-audit map-bake-test race-ai-test race-events-check run normal menu gles clean debug world-instance-test world-cli-test car-material-test world-render-test world-resident-test district-collision-test wheel-render-test light-state-test world-texture-test world-group-test world-group-audit ai-drive-test ai-drive-cli-test resolution-cli-test render-resolution-test

.PHONY: headlight-render-test
headlight-render-test: tools/headlight_render_test.c tools/legacy_draw.h src/render.c src/render_params.c src/rhi_gl_state.c src/rhi_gl.c src/tex_override.c src/render.h src/nfsu2.h src/generated_shaders.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/headlight_render_test.c src/render.c src/render_params.c src/rhi_gl_state.c src/rhi_gl.c src/tex_override.c -o build/headlight_render_test $(SDL_LIBS) $(GL_LIBS) -lz -lm
	./build/headlight_render_test


# The test includes rhi_gl.c for controlled framebuffer-allocation failure.
rhi-pass-test: tools/rhi_pass_test.c src/rhi_gl.c src/rhi_gl_state.c $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/rhi_pass_test.c src/rhi_gl_state.c -o build/rhi_pass_test $(SDL_LIBS) $(GL_LIBS) -lz -lm
	./build/rhi_pass_test
.PHONY: rhi-pass-test

.PHONY: traffic-heatmap-test

weather-render-test: tools/weather_render_test.c tools/legacy_draw.h src/render.c src/render_params.c src/rhi_gl_state.c src/rhi_gl.c src/tex_override.c src/render.h src/nfsu2.h src/generated_shaders.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/weather_render_test.c src/render.c src/render_params.c src/rhi_gl_state.c src/rhi_gl.c src/tex_override.c -o build/weather_render_test $(SDL_LIBS) $(GL_LIBS) -lz -lm
	./build/weather_render_test
.PHONY: weather-render-test

# Standalone native ImGui map authoring; original archives stay read-only.
EDITOR_SRC := src/render.c src/render_params.c src/rhi_gl_state.c src/rhi_gl.c src/tex_override.c src/physics.c src/ai.c src/resource.c src/world.c src/world_instance.c $(SHOP_DOOR_SRC)
EDITOR_OBJ := $(EDITOR_SRC:src/%.c=build/editor/%.o)
build/editor/%.o: src/%.c $(HDRS) $(GEN)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -c $< -o $@
build/map_editor.o: tools/map_editor.cpp tools/legacy_draw.h tools/map_editor_document.h tools/map_editor_gizmo.h tools/map_editor_collision.h $(HDRS)
	@mkdir -p build
	$(CXX) -O2 -std=c++14 -Wall -Wextra -Wno-unused-function $(SDL_CFLAGS) -Isrc -I$(IMGUI_DIR) -c $< -o $@
build/map_editor: $(EDITOR_OBJ) build/map_editor.o $(filter-out build/debugui.o,$(IMGUI_OBJ))
	$(CXX) -O2 $^ -o $@ $(SDL_LIBS) $(GL_LIBS) -lz -lm
map-editor: build/map_editor
map-editor-test: map-editor-collision-test tools/map_editor_test.cpp tools/map_editor_document.h tools/map_editor_gizmo.h
	@mkdir -p build
	$(CXX) -O2 -std=c++14 -Wall -Wextra tools/map_editor_test.cpp -o build/map_editor_test
	./build/map_editor_test
map-editor-collision-test: tools/map_editor_collision_test.cpp tools/map_editor_collision.h tools/map_editor_gizmo.h tools/map_editor_document.h
	@mkdir -p build
	$(CXX) -O2 -std=c++14 -Wall -Wextra tools/map_editor_collision_test.cpp -o build/map_editor_collision_test
	./build/map_editor_collision_test
.PHONY: map-editor map-editor-test map-editor-collision-test

# Approved synthetic interoperability vectors, independent of GL and retail data.
HUD_SPEC ?= docs/cleanroom-hud
hud-spec-test: hud-asset-probe
	python3 tools/hud_spec_test.py "$(HUD_SPEC)"

hud-asset-probe: build/hud_asset_probe

build/hud_asset_probe: src/tex_override.c tools/hud_asset_probe.c src/hud.c $(HUD_SCRIPT_SRC) src/hud_race.c src/ugui/ugui_codec.c src/hud_asset.c src/hud_texture.c src/hud_baseline.c src/render.c src/render_params.c src/rhi_gl_state.c src/rhi_gl.c src/hud.h src/hud_asset.h src/hud_texture.h src/hud_baseline.h src/render.h src/nfsu2.h src/generated_shaders.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/hud_asset_probe.c src/hud.c $(HUD_SCRIPT_SRC) src/hud_race.c src/ugui/ugui_codec.c src/hud_asset.c src/hud_texture.c src/hud_baseline.c src/render.c src/render_params.c src/rhi_gl_state.c src/rhi_gl.c src/tex_override.c -o build/hud_asset_probe $(SDL_LIBS) $(GL_LIBS) -lz -lm

# RHI readback contract: coordinates, row layout, bounds and arithmetic overflow.
rhi-readback-test: tools/rhi_readback_test.c src/rhi_gl.c src/rhi_gl_state.c src/rhi.h src/rhi_gl.h src/rhi_gl_state.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/rhi_readback_test.c src/rhi_gl.c src/rhi_gl_state.c -o build/rhi_readback_test $(SDL_LIBS) $(GL_LIBS) -lm
	./build/rhi_readback_test
.PHONY: rhi-readback-test

# Settings backend vs docs/cleanroom-settings/test-vectors (synthetic vectors, no retail data).
# Profile/INI scratch files go to build/scratch/settings_test_tmp.
SETTINGS_SPEC ?= docs/cleanroom-settings
ifeq ($(OS),Windows_NT)
SETTINGS_LIBS := -ladvapi32
endif
settings-test: tools/settings_test.c src/settings.c src/settings.h src/graphics_policy.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Isrc tools/settings_test.c src/settings.c -o build/settings_test $(SETTINGS_LIBS) -lm
	./build/settings_test "$(SETTINGS_SPEC)/test-vectors" build/scratch/settings_test_tmp
.PHONY: settings-test

# Malformed input, allocation failures and synthetic file/link boundaries.
settings-boundary-test: tools/settings_boundary_test.c src/settings.c src/settings.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/settings_boundary_test.c -o build/settings_boundary_test $(SETTINGS_LIBS) -lm
	./build/settings_boundary_test
.PHONY: settings-boundary-test

# Controls screen logic (bindings, capture/steal rules, defaults, state machine, persistence) vs
# docs/cleanroom-settings/test-vectors/controls (synthetic vectors, no retail data, no window).
CONTROLS_SPEC ?= docs/cleanroom-settings
CONTROLS_SRC := src/controls_store.c src/options_menu.c $(GUI_ART_SRC)
CONTROLS_HDR := src/controls_bind.h src/controls_menu.h src/controls_store.h src/controls_sdl.h src/options_menu.h $(GUI_ART_HDR)
build/controls_test: tools/controls_test.c tools/test_json.h $(CONTROLS_SRC) $(CONTROLS_HDR) src/settings.c src/settings.h src/ugui/ugui_util.c
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc -Isrc/ugui tools/controls_test.c $(CONTROLS_SRC) src/settings.c src/ugui/ugui_util.c -o $@ $(SETTINGS_LIBS) $(SDL_LIBS) -lm
# SDL side (devices, samples, driving lookups, persistence) against an SDL virtual joystick; headless.
build/controls_sdl_test: tools/controls_sdl_test.c $(CONTROLS_SRC) $(CONTROLS_HDR) src/controls_sdl.c src/settings.c
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/controls_sdl_test.c src/controls_sdl.c $(CONTROLS_SRC) src/settings.c -o $@ $(SETTINGS_LIBS) $(SDL_LIBS) -lm
controls-test: build/controls_test build/controls_sdl_test
	@mkdir -p build/scratch
	./build/controls_test "$(CONTROLS_SPEC)/test-vectors/controls"
	SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS=1 ./build/controls_sdl_test
.PHONY: controls-test


# Every frontend screen in a hidden 16:9 window: menu area drawn, side bars
# and caller state untouched.
frontend-draw-test: tools/frontend_draw_test.c src/frontend/frontend.c src/frontend/frontend_draw.c src/rhi_gl.c src/rhi_gl_state.c $(HDRS) $(GEN)
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/frontend_draw_test.c src/frontend/frontend.c src/frontend/frontend_draw.c src/rhi_gl.c src/rhi_gl_state.c -o build/frontend_draw_test $(SDL_LIBS) $(GL_LIBS) -lm
	./build/frontend_draw_test
.PHONY: frontend-draw-test

# RHI main-target clear, upload results, texture limit, state snapshots, viewport and GPU timers.
rhi-frame-test: tools/rhi_frame_test.c src/rhi_gl.c src/rhi_gl_state.c src/rhi.h src/rhi_gl.h src/rhi_gl_state.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/rhi_frame_test.c src/rhi_gl.c src/rhi_gl_state.c -o build/rhi_frame_test $(SDL_LIBS) $(GL_LIBS) -lm
	./build/rhi_frame_test
.PHONY: rhi-frame-test

# The test includes rhi_gl.c to inject allocator failure into the real backend.
rhi-sampler-test: tools/rhi_sampler_test.c src/render.c src/render_params.c src/rhi_gl.c src/rhi_gl_state.c src/tex_override.c $(HDRS) $(GEN)
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/rhi_sampler_test.c src/render.c src/render_params.c src/rhi_gl_state.c src/tex_override.c -o build/rhi_sampler_test $(SDL_LIBS) $(GL_LIBS) -lz -lm
	./build/rhi_sampler_test

.PHONY: rhi-sampler-test

# Shader lifetime: synthetic GLSL only, no retail assets.
.PHONY: rhi-shader-test
rhi-shader-test: tools/rhi_shader_test.c src/rhi.h src/rhi_gl.h src/rhi_gl_state.h src/rhi_gl.c src/rhi_gl_state.c
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/rhi_shader_test.c src/rhi_gl.c src/rhi_gl_state.c -o build/rhi_shader_test $(SDL_LIBS) $(GL_LIBS)
	./build/rhi_shader_test

# Independent clean-room GUI: runtime resources are supplied by the user.
UGUI_SRC := $(filter-out src/ugui/ugui_gl.c src/ugui/ugui_rhi.c,$(wildcard src/ugui/*.c))
UGUI_HDR := $(wildcard src/ugui/*.h) tools/ugui_demo_app.h
UGUI_APP := tools/ugui_demo_app.c tools/ugui_demo_orig.c
UGUI_FLAGS := -std=c99 -D_POSIX_C_SOURCE=200809L -D_DARWIN_C_SOURCE -Isrc/ugui $(shell pkg-config --cflags libpng libcrypto)
UGUI_IMAGE_LIBS := $(shell pkg-config --libs libpng libcrypto)
build/ugui_test: tools/ugui_test.c $(wildcard tools/ugui_test*.inc) $(UGUI_APP) $(UGUI_SRC) $(UGUI_HDR)
	@mkdir -p build
	$(CC) $(CFLAGS) $(UGUI_FLAGS) tools/ugui_test.c $(UGUI_APP) $(UGUI_SRC) -o $@ $(UGUI_IMAGE_LIBS) -lm
ugui-test: build/ugui_test
	env -u UGUI_DATA -u NFSU2_DATA python3 tools/ugui_vector_check.py build/ugui_test tools/ugui_vectors
build/ugui_demo: tools/ugui_demo.c $(UGUI_APP) $(UGUI_SRC) src/ugui/ugui_gl.c src/rhi_gl_state.c src/rhi_gl_state.h $(UGUI_HDR)
	@mkdir -p build
	$(CC) $(CFLAGS) $(UGUI_FLAGS) $(SDL_CFLAGS) tools/ugui_demo.c $(UGUI_APP) $(UGUI_SRC) src/ugui/ugui_gl.c src/rhi_gl_state.c -o $@ $(SDL_LIBS) $(GL_LIBS) $(UGUI_IMAGE_LIBS) -lm
ugui-demo: build/ugui_demo
.PHONY: ugui-test ugui-demo

.PHONY: ugui-boundary-test ugui-gl-state-test
ugui-boundary-test: tools/ugui_boundary_test.c src/ugui/ugui_anim.c src/ugui/ugui_util.c src/ugui/ugui_core.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc/ugui tools/ugui_boundary_test.c src/ugui/ugui_anim.c src/ugui/ugui_util.c -o build/ugui_boundary_test -lm
	./build/ugui_boundary_test
ugui-gl-state-test: tools/ugui_gl_state_test.c $(UGUI_SRC) src/ugui/ugui_gl.c src/rhi_gl_state.c $(UGUI_HDR)
	@mkdir -p build
	$(CC) $(CFLAGS) $(UGUI_FLAGS) $(SDL_CFLAGS) -Isrc tools/ugui_gl_state_test.c $(UGUI_SRC) src/ugui/ugui_gl.c src/rhi_gl_state.c -o build/ugui_gl_state_test $(SDL_LIBS) $(GL_LIBS) $(UGUI_IMAGE_LIBS) -lm
	./build/ugui_gl_state_test

PAUSE_TEST_INC := $(wildcard tools/pause_menu_*_test.inc)
build/pause_menu_test build/scratch/pause_menu_test: tools/pause_menu_test.c $(PAUSE_TEST_INC) tools/synth_pkgs.h tools/synth_fng.h src/pause_menu.c src/gui_view.c src/options_menu.c src/settings.c $(GUI_ART_SRC) $(HDRS) $(UGUI_SRC)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/pause_menu_test.c src/gui_view.c $(GUI_ART_SRC) src/options_menu.c src/settings.c src/controls_store.c src/controls_sdl.c $(UGUI_SRC) src/ugui/ugui_gl.c src/rhi_gl_state.c -o $@ $(SDL_LIBS) $(GL_LIBS) $(UGUI_IMAGE_LIBS) $(SETTINGS_LIBS) -lm
pause-menu-test: build/pause_menu_test
	env -u UGUI_DATA -u NFSU2_DATA python3 tools/pause_menu_vector_check.py build/pause_menu_test tools/pause_menu_vectors
	env -u UGUI_DATA -u NFSU2_DATA python3 tools/pause_menu_supplement_check.py build/pause_menu_test tools/pause_menu_vectors
	env -u UGUI_DATA -u NFSU2_DATA python3 tools/pause_menu_behavior_check.py build/pause_menu_test tools/pause_menu_vectors
	./build/pause_menu_test confirm
.PHONY: pause-menu-test

# Retail-dialog checks (TASK-AL): binds GenericDialog_ThreeButton / HelpDialog / GenericDialog with
# the user-supplied resources through the pause adapter, drives keyboard and touch, and screenshots
# each family. This one REQUIRES the data root (it never silently skips).
DIALOG_RETAIL_SRC = src/pause_menu.c src/career_data.c src/gui_view.c $(GUI_ART_SRC) src/options_menu.c src/settings.c src/controls_store.c src/controls_sdl.c $(UGUI_SRC) src/ugui/ugui_gl.c src/rhi_gl.c src/rhi_gl_state.c
build/dialog_retail_test: tools/dialog_retail_test.c $(DIALOG_RETAIL_SRC) $(HDRS)
	@mkdir -p build/dialog-shots
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/dialog_retail_test.c $(DIALOG_RETAIL_SRC) -o $@ $(SDL_LIBS) $(GL_LIBS) $(UGUI_IMAGE_LIBS) $(SETTINGS_LIBS) -lm
build/scratch/dialog_retail_test: tools/dialog_retail_test.c $(DIALOG_RETAIL_SRC) $(HDRS)
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/dialog_retail_test.c $(DIALOG_RETAIL_SRC) -o $@ $(SDL_LIBS) $(GL_LIBS) $(UGUI_IMAGE_LIBS) $(SETTINGS_LIBS) -lm
dialog-retail-test: build/dialog_retail_test
	@test -n "$(OPENUG2_DATA)" || { echo "dialog-retail-test: OPENUG2_DATA (or NFSU2_DATA) is required" >&2; exit 1; }
	SDL_VIDEODRIVER=offscreen ./build/dialog_retail_test "$(OPENUG2_DATA)" build/dialog-shots
.PHONY: dialog-retail-test

build/pause_menu_gl_test: tools/pause_menu_gl_test.c $(HDRS) $(UGUI_SRC)
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc $< $(UGUI_SRC) src/ugui/ugui_gl.c src/rhi_gl_state.c -o $@ $(SDL_LIBS) $(GL_LIBS) $(UGUI_IMAGE_LIBS) -lm
pause-menu-gl-test: build/pause_menu_gl_test
	SDL_VIDEODRIVER=$(if $(filter Darwin,$(UNAME)),cocoa,offscreen) ./build/pause_menu_gl_test
.PHONY: pause-menu-gl-test

# Synthetic gameplay integration checks; no installation or GL required.
DRIVE_TEST_SRC := src/drive_stage1.c src/drive_contact.c src/tune_range.c src/body_response.c src/contact.c src/drivetrain.c src/braking.c src/resistance.c src/lateral.c src/physics.c
RIVAL_DRIVE_TEST_SRC := $(DRIVE_TEST_SRC) src/car_rating.c

drive-stage1-test: tools/drive_stage1_test.c $(RIVAL_DRIVE_TEST_SRC) src/lateral.h src/drive_stage1.h src/contact.h src/body_response.h $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/drive_stage1_test.c $(RIVAL_DRIVE_TEST_SRC) -o build/drive_stage1_test -lm
	./build/drive_stage1_test

.PHONY: drive-stage1-test
tests: drive-stage1-test

# A stationary car with no input must not creep, and the driving numbers must not move.
drive-idle-test: tools/drive_idle_test.c src/lateral.c src/drive_stage1.c src/contact.c src/body_response.c src/drive_contact.c src/tune_range.c src/drive_stage1.h src/drivetrain.c src/braking.c src/resistance.c src/physics.c $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/drive_idle_test.c src/lateral.c src/drive_stage1.c src/contact.c src/body_response.c src/drive_contact.c src/tune_range.c src/drivetrain.c src/braking.c src/resistance.c src/physics.c -o build/drive_idle_test -lm
	./build/drive_idle_test

.PHONY: drive-idle-test
# Pure building blocks of the authored-art screens (pause entries, carousel, dialogs, row layout,
# transition timing) vs test-vectors-gui tvg07..tvg11. GL-free and SDL-free.
OPTIONS_SPEC ?= docs/cleanroom-settings
build/gui_art_test: tools/gui_art_test.c tools/test_json.h $(GUI_ART_SRC) $(GUI_ART_HDR)
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/gui_art_test.c $(GUI_ART_SRC) -o $@ -lm
gui-art-test: build/gui_art_test
	./build/gui_art_test "$(OPTIONS_SPEC)/test-vectors-gui"
.PHONY: gui-art-test

# Graphics option-screen state machine vs test-vectors-gui tvg01..tvg06 (synthetic vectors, no retail
# data). GL-free and SDL-free.
build/options_menu_test: tools/options_menu_test.c tools/test_json.h src/ios_scene_size.h src/options_menu.c src/options_menu.h src/settings.c src/settings.h $(GUI_ART_SRC) $(GUI_ART_HDR)
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/options_menu_test.c src/options_menu.c src/settings.c $(GUI_ART_SRC) -o $@ $(SETTINGS_LIBS) -lm
options-menu-test: build/options_menu_test build/pause_menu_test gui-art-test
	env -u UGUI_DATA -u NFSU2_DATA ./build/options_menu_test "$(OPTIONS_SPEC)/test-vectors-gui"
	env -u UGUI_DATA -u NFSU2_DATA ./build/pause_menu_test options
.PHONY: options-menu-test

# Authored presentation (gui_view.c, ug_scene_app_write) against synthetic in-memory packages. GL-free.
build/gui_view_test: tools/gui_view_test.c tools/synth_pkgs.h tools/synth_fng.h src/gui_view.c src/options_menu.c src/settings.c $(GUI_ART_SRC) $(GUI_ART_HDR) $(UGUI_SRC) $(UGUI_HDR)
	@mkdir -p build
	$(CC) $(CFLAGS) $(UGUI_FLAGS) $(SDL_CFLAGS) -Isrc tools/gui_view_test.c src/gui_view.c src/options_menu.c src/settings.c $(GUI_ART_SRC) $(UGUI_SRC) -o $@ $(UGUI_IMAGE_LIBS) $(SETTINGS_LIBS) -lm
gui-view-test: build/gui_view_test
	env -u UGUI_DATA -u NFSU2_DATA ./build/gui_view_test
.PHONY: gui-view-test

# Coordinate frames, group composition and the anchor read rule vs tvg12 (SPEC_GUI_ART_AMEND1). GL-free.
build/gui_frames_test: tools/gui_frames_test.c tools/synth_pkgs.h tools/synth_fng.h tools/test_json.h src/gui_view.c src/options_menu.c src/settings.c $(GUI_ART_SRC) $(GUI_ART_HDR) $(UGUI_SRC) $(UGUI_HDR)
	@mkdir -p build
	$(CC) $(CFLAGS) $(UGUI_FLAGS) $(SDL_CFLAGS) -Isrc tools/gui_frames_test.c src/gui_view.c src/options_menu.c src/settings.c $(GUI_ART_SRC) $(UGUI_SRC) -o $@ $(UGUI_IMAGE_LIBS) $(SETTINGS_LIBS) -lm
gui-frames-test: build/gui_frames_test
	env -u UGUI_DATA -u NFSU2_DATA ./build/gui_frames_test "$(OPTIONS_SPEC)/test-vectors-gui"
.PHONY: gui-frames-test

# Everything of the authored-art pause menu and option screens (synthetic data only).
gui-test: gui-art-test gui-view-test gui-frames-test options-menu-test pause-menu-test
.PHONY: gui-test

# Approved Stage-2 synthetic vectors and full-vector boundary checks (no assets/GL).
STAGE2_VECTORS ?= docs/cleanroom-driving-physics/stage2/test-vectors
resistance-test: tools/resistance_test.c tools/test_json.h src/resistance.c src/resistance.h src/drivetrain.c src/drivetrain.h src/braking.c src/braking.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/resistance_test.c src/resistance.c src/drivetrain.c src/braking.c -o build/resistance_test -lm
	./build/resistance_test "$(STAGE2_VECTORS)"
.PHONY: resistance-test

# Approved Stage3 synthetic components; no original data, SDL or GL.
STAGE3_VECTORS ?= docs/cleanroom-driving-physics/stage3/test-vectors
braking-test: tools/braking_test.c tools/test_json.h src/braking.c src/braking.h src/drivetrain.c src/drivetrain.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/braking_test.c src/braking.c src/drivetrain.c -o build/braking_test -lm
	./build/braking_test "$(STAGE3_VECTORS)"
.PHONY: braking-test

# Approved Stage4 synthetic vectors; no assets or graphics.
lateral-test: tools/lateral_test.c tools/test_json.h src/lateral.c src/lateral.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/lateral_test.c src/lateral.c -o build/lateral_test -lm
	./build/lateral_test docs/cleanroom-driving-physics/stage4/test-vectors
.PHONY: lateral-test
drive-stage4-test: tools/drive_stage4_test.c tools/drive_stage1_test.c $(RIVAL_DRIVE_TEST_SRC) $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/drive_stage4_test.c $(RIVAL_DRIVE_TEST_SRC) -o build/drive_stage4_test -lm
	./build/drive_stage4_test
.PHONY: drive-stage4-test

contact-test: tools/contact_test.c tools/test_json.h src/contact.c src/contact.h src/resistance.c src/braking.c
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/contact_test.c src/contact.c src/resistance.c src/braking.c -o build/contact_test -lm
	./build/contact_test
.PHONY: contact-test

drive-stage5-test: tools/drive_stage5_test.c tools/drive_stage4_test.c tools/drive_stage1_test.c $(RIVAL_DRIVE_TEST_SRC) $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/drive_stage5_test.c $(RIVAL_DRIVE_TEST_SRC) -o build/drive_stage5_test -lm
	./build/drive_stage5_test
.PHONY: drive-stage5-test
tests: drive-stage5-test

contact-memory-test: tools/contact_memory_test.c tools/drive_stage5_test.c tools/drive_stage1_test.c $(RIVAL_DRIVE_TEST_SRC) $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/contact_memory_test.c $(RIVAL_DRIVE_TEST_SRC) -o build/contact_memory_test -lm
	./build/contact_memory_test
.PHONY: contact-memory-test
tests: contact-memory-test

drive-trace-test: tools/drive_trace_test.c src/drive_trace.h $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/drive_trace_test.c -o build/drive_trace_test -lm
	./build/drive_trace_test
.PHONY: drive-trace-test

BODY_VECTORS ?= docs/cleanroom-driving-physics/body-response/test-vectors
body-response-test: tools/body_response_test.c tools/test_json.h src/body_response.c src/contact.c src/resistance.c src/braking.c src/body_response.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/body_response_test.c src/body_response.c src/contact.c src/resistance.c src/braking.c -o build/body_response_test -lm
	./build/body_response_test "$(BODY_VECTORS)"
body-feedback-test: tools/body_feedback_test.c tools/drive_stage5_test.c tools/drive_stage1_test.c $(RIVAL_DRIVE_TEST_SRC) $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/body_feedback_test.c $(RIVAL_DRIVE_TEST_SRC) -o build/body_feedback_test -lm
	./build/body_feedback_test
tests: body-response-test
.PHONY: body-response-test body-feedback-test

body-opposing-gate-test: tools/body_opposing_gate_test.c src/body_response.c src/resistance.c src/body_response.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Isrc tools/body_opposing_gate_test.c src/body_response.c src/resistance.c -o build/scratch/body_opposing_gate_test -lm
	build/scratch/body_opposing_gate_test
.PHONY: body-opposing-gate-test
tests: body-opposing-gate-test

hydraulic-input-test: tools/hydraulic_input_test.c src/hydraulic_input.c src/hydraulic_input.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Isrc tools/hydraulic_input_test.c src/hydraulic_input.c -o build/scratch/hydraulic_input_test -lm
	build/scratch/hydraulic_input_test
.PHONY: hydraulic-input-test
tests: hydraulic-input-test

hydraulic-driver-test: tools/hydraulic_driver_test.c src/hydraulic_driver.h src/hydraulic_input.c src/hydraulic_input.h src/race_rules.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Isrc tools/hydraulic_driver_test.c src/hydraulic_input.c -o build/scratch/hydraulic_driver_test -lm
	build/scratch/hydraulic_driver_test
.PHONY: hydraulic-driver-test
tests: hydraulic-driver-test

hydraulic-pad-test: tools/hydraulic_pad_test.c src/hydraulic_pad.h src/hydraulic_driver.h src/hydraulic_input.h src/race_rules.h src/controls_bind.h src/settings.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Isrc tools/hydraulic_pad_test.c -o build/scratch/hydraulic_pad_test -lm
	build/scratch/hydraulic_pad_test
.PHONY: hydraulic-pad-test
tests: hydraulic-pad-test

hydraulic-controls-test: tools/hydraulic_controls_test.c src/hydraulic_controls.h src/hydraulic_pad.h src/hydraulic_driver.h src/hydraulic_input.h $(CONTROLS_SRC) $(CONTROLS_HDR) src/controls_sdl.c src/settings.c
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/hydraulic_controls_test.c src/controls_sdl.c $(CONTROLS_SRC) src/settings.c -o build/scratch/hydraulic_controls_test $(SETTINGS_LIBS) $(SDL_LIBS) -lm
	SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS=1 build/scratch/hydraulic_controls_test
.PHONY: hydraulic-controls-test
tests: hydraulic-controls-test

hydraulic-motion-test: tools/hydraulic_motion_test.c src/hydraulic_motion.h src/body_response.h src/body_response.c src/resistance.c src/contact.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Isrc tools/hydraulic_motion_test.c src/body_response.c src/resistance.c -o build/scratch/hydraulic_motion_test -lm
	build/scratch/hydraulic_motion_test
.PHONY: hydraulic-motion-test
tests: hydraulic-motion-test

hydraulic-drive-test: tools/hydraulic_drive_test.c tools/drive_stage5_test.c tools/drive_stage1_test.c src/hydraulic_triggers.h src/hydraulic_input.c $(RIVAL_DRIVE_TEST_SRC) $(HDRS)
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Isrc tools/hydraulic_drive_test.c src/hydraulic_input.c $(RIVAL_DRIVE_TEST_SRC) -o build/scratch/hydraulic_drive_test -lm
	build/scratch/hydraulic_drive_test
.PHONY: hydraulic-drive-test
tests: hydraulic-drive-test

# Supplied-3D-body acceleration contract and full host replay (approved vectors).
body-coupling-test: tools/body_coupling_test.c tools/test_json.h src/drivetrain.c src/braking.c src/body_response.c src/resistance.c $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/body_coupling_test.c src/drivetrain.c src/braking.c src/body_response.c src/resistance.c -o build/body_coupling_test -lm
	./build/body_coupling_test docs/cleanroom-driving-physics/body-coupling/test-vectors
body-coupling-host-test: tools/body_coupling_host_test.c tools/body_feedback_test.c tools/drive_stage5_test.c tools/drive_stage1_test.c $(RIVAL_DRIVE_TEST_SRC) $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/body_coupling_host_test.c $(RIVAL_DRIVE_TEST_SRC) -o build/body_coupling_host_test -lm
	./build/body_coupling_host_test
.PHONY: body-coupling-test body-coupling-host-test

# Output-only dynamic pose/hub/spin interpolation at the shared render clock.
drive-presentation-test: tools/drive_presentation_test.c src/drive_presentation.h $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/drive_presentation_test.c src/body_response.c src/contact.c src/resistance.c src/braking.c -o build/drive_presentation_test -lm
	./build/drive_presentation_test
.PHONY: drive-presentation-test

tire-marks-drive-test: tools/tire_marks_drive_test.c tools/drive_stage5_test.c tools/drive_stage1_test.c src/tire_marks.c src/tire_marks_drive.h $(RIVAL_DRIVE_TEST_SRC) $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/tire_marks_drive_test.c src/tire_marks.c $(RIVAL_DRIVE_TEST_SRC) -o build/tire_marks_drive_test -lm
	./build/tire_marks_drive_test
.PHONY: tire-marks-drive-test

render-sampling-test: tools/render_sampling_test.c tools/test_json.h tools/drive_stage5_test.c tools/drive_stage1_test.c src/drive_presentation.h $(RIVAL_DRIVE_TEST_SRC) $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/render_sampling_test.c $(RIVAL_DRIVE_TEST_SRC) -o build/render_sampling_test -lm
	./build/render_sampling_test
.PHONY: render-sampling-test

ordinary-mode-test: tools/ordinary_mode_test.c tools/test_json.h tools/drive_stage5_test.c tools/drive_stage1_test.c $(RIVAL_DRIVE_TEST_SRC) $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/ordinary_mode_test.c $(RIVAL_DRIVE_TEST_SRC) -o build/ordinary_mode_test -lm
	./build/ordinary_mode_test
.PHONY: ordinary-mode-test

# Asset-free GLOBALB skill/catch-up configuration and adaptation inputs.
race-ai-source-test: tools/race_ai_source_test.c src/race_ai_source.h src/asset_chunks.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/race_ai_source_test.c -o build/race_ai_source_test -lm
	./build/race_ai_source_test
.PHONY: race-ai-source-test

# ----------------------------------------------------------------------------
# Vulkan backend (issue #14, P11a). Offscreen v0 only. By default it builds against the system SDL2 and
# Vulkan (sdl2-config, -lvulkan, glslangValidator on PATH). To build against a self-contained tree instead
# (headers in $(VK_SYSROOT)/usr/include, libraries in $(VK_SYSROOT)/usr/lib/$(VK_MULTIARCH), tools in
# $(VK_SYSROOT)/usr/bin), set VK_SYSROOT=/path. VK_MULTIARCH is the Debian multiarch directory: the
# compiler's own (e.g. aarch64-linux-gnu on ARM64), else x86_64-linux-gnu; override it if needed.
# VK_ICD is the Vulkan driver the smoke test runs on
# (default: lavapipe, if its ICD file is found; the Khronos validation layer is used when installed).
VK_SYSROOT ?=
ifneq ($(VK_SYSROOT),)
VK_MULTIARCH ?= $(or $(shell $(CC) -print-multiarch 2>/dev/null),x86_64-linux-gnu)
VK_LIBDIR  := $(VK_SYSROOT)/usr/lib/$(VK_MULTIARCH)
VK_INC     := -I$(VK_SYSROOT)/usr/include/SDL2 -I$(VK_SYSROOT)/usr/include -I$(VK_SYSROOT)/usr/include/$(VK_MULTIARCH)
VK_LIBS    := -L$(VK_LIBDIR) -lSDL2 -lvulkan -Wl,-rpath,$(VK_LIBDIR)
else
VK_INC     := $(SDL_CFLAGS)
VK_LIBS    := $(SDL_LIBS) $(if $(WINDOWS),-lvulkan-1,-lvulkan)
endif
VK_CFLAGS  := -std=c99 -Wall -Wextra -Wno-missing-field-initializers -D_DEFAULT_SOURCE -DN2_VULKAN $(if $(WINDOWS),-D_USE_MATH_DEFINES) $(VK_INC) -Isrc
VK_ICD     ?= $(firstword $(wildcard /usr/share/vulkan/icd.d/lvp_icd*.json /etc/vulkan/icd.d/lvp_icd*.json))
VK_RUN_ENV := $(if $(WINDOWS),,SDL_VIDEODRIVER=offscreen) $(if $(VK_ICD),VK_DRIVER_FILES=$(VK_ICD)) \
              $(if $(VK_SYSROOT),VK_ADD_LAYER_PATH=$(VK_SYSROOT)/usr/share/vulkan/explicit_layer.d LD_LIBRARY_PATH=$(VK_LIBDIR))
# Vulkan shaders: Vulkan-GLSL in src/shaders/vk/, compiled to SPIR-V and embedded
# as uint32 arrays (vk_<name>_<ext>) by glslangValidator -- same build-time embed
# idea as generated_shaders.h. Regenerated when any vk shader changes.
VK_GLSLANG ?= $(if $(VK_SYSROOT),$(VK_SYSROOT)/usr/bin/glslangValidator,glslangValidator)
VK_SHADERS := $(sort $(wildcard src/shaders/vk/*.vert src/shaders/vk/*.frag))
src/generated_shaders_vk.h: $(VK_SHADERS)
	@echo "/* AUTO-GENERATED from src/shaders/vk/ by glslangValidator -- do not edit */" > $@
	@for f in $(VK_SHADERS); do \
	  sym=vk_$$(basename $$f | tr '.' '_'); \
	  $(VK_GLSLANG) -V --target-env vulkan1.1 --vn $$sym -o $@.tmp "$$f" >/dev/null || { rm -f $@ $@.tmp; exit 1; }; \
	  cat $@.tmp >> $@; \
	done
	@rm -f $@.tmp

build/rhi_vk_smoke$(EXEEXT): tools/rhi_vk_smoke.c src/rhi_vk.c src/rhi.h src/generated_shaders_vk.h
	@mkdir -p build
	$(CC) $(VK_CFLAGS) tools/rhi_vk_smoke.c src/rhi_vk.c -o $@ $(VK_LIBS)

rhi-vk-smoke: build/rhi_vk_smoke$(EXEEXT)
	$(VK_RUN_ENV) ./build/rhi_vk_smoke$(EXEEXT)
.PHONY: rhi-vk-smoke

# Present path (P12): requires a desktop Vulkan driver.
# Override VK_PRESENT_ENV for another display, e.g. DISPLAY=:N SDL_VIDEODRIVER=x11.
VK_PRESENT_ENV ?=
build/rhi_vk_present_test$(EXEEXT): tools/rhi_vk_present_test.c src/rhi_vk.c src/rhi.h src/generated_shaders_vk.h
	@mkdir -p build
	$(CC) $(VK_CFLAGS) tools/rhi_vk_present_test.c src/rhi_vk.c -o $@ $(VK_LIBS)

rhi-vk-present-test: build/rhi_vk_present_test$(EXEEXT)
	$(VK_PRESENT_ENV) ./build/rhi_vk_present_test$(EXEEXT)
.PHONY: rhi-vk-present-test

# Full game linked against the Vulkan backend (issue #14, P11 screenshot
# comparison). Same game sources as `nfsu2`, but the GL backend + GL-only UI
# renderers are dropped and src/rhi_vk.c + src/ugui/ugui_rhi.c take their place.
# Built with the Vulkan
# flags above (VK_CFLAGS/VK_LIBS), NOT -lGL; run it with $(VK_RUN_ENV) (offscreen SDL, lavapipe).
VK_GAME_SRC  := $(filter-out src/rhi_gl.c src/rhi_gl_state.c src/ugui/ugui_gl.c,$(SRC)) \
                src/rhi_vk.c src/ugui/ugui_rhi.c
# VK_CFLAGS already carries -DN2_VULKAN, the SDL2 includes and -Isrc; add the game's -O2 and the
# nfsu2.h unused-static silence. The game also links libpng, libcrypto and zlib (system, or $(VK_SYSROOT)).
VK_GAME_CFLAGS := $(VK_CFLAGS) $(if $(VK_SYSROOT),,$(UGUI_CFLAGS)) -O2 -Wno-unused-function $(LAN_TLS_FLAGS)
VK_GAME_LIBS   := $(VK_LIBS) $(if $(VK_SYSROOT),-lpng16 -lcrypto,$(UGUI_IMAGE_LIBS)) $(LAN_TLS_LIBS) -lz -lm

VK_GAME_OBJ := $(VK_GAME_SRC:src/%.c=build/vk/%.o) build/vk/debugui_rhi.o
VK_IMGUI_OBJ := $(filter-out build/imgui_impl_opengl2.o build/debugui.o,$(IMGUI_OBJ)) build/vk/debugui.o
build/vk/%.o: src/%.c $(HDRS) $(GEN) src/generated_shaders_vk.h
	@mkdir -p $(dir $@)
	$(CC) $(VK_GAME_CFLAGS) -DDEBUG_UI -c $< -o $@
build/vk/lan.o build/vk/lan_session.o: $(LAN_TLS_CONFIG)
build/vk/debugui.o: src/debugui.cpp src/debugui_rhi.h
	@mkdir -p $(dir $@)
	$(CXX) -O2 $(VK_INC) -Isrc -I$(IMGUI_DIR) -DN2_VULKAN -c $< -o $@
nfsu2-vk: $(VK_GAME_OBJ) $(VK_IMGUI_OBJ)
	$(CXX) $(VK_GAME_OBJ) $(VK_IMGUI_OBJ) -o nfsu2-vk$(EXEEXT) $(VK_GAME_LIBS)
.PHONY: nfsu2-vk

# Native file mapping and Windows sorted-directory compatibility, no assets/GPU.
.PHONY: render-target-test render-scene-test render-target-gl-test perf-ladder-test

perf-ladder-test:
	@mkdir -p build
	$(CC) -std=c99 -Wall -Wextra -Werror -Isrc tools/perf_ladder_test.c -o build/perf_ladder_test
	./build/perf_ladder_test

render-target-test:
	@mkdir -p build
	$(CC) -std=c99 -Wall -Wextra -Werror -Isrc src/render_target.c tools/render_target_test.c -lm -o build/render_target_test
	./build/render_target_test

render-scene-test:
	@mkdir -p build
	$(CC) -O0 -std=c99 -D_DEFAULT_SOURCE -Wall -Wextra -Werror -Wno-unused-parameter $(SDL_CFLAGS) -Isrc tools/render_scene_test.c src/rhi_gl.c src/rhi_gl_state.c $(SDL_LIBS) -lGL -lm -o build/render_scene_gl_test
	SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy ./build/render_scene_gl_test
	$(CC) -O0 -std=c99 -D_DEFAULT_SOURCE -Wall -Wextra -Werror -Wno-unused-parameter -DN2_GLES $(SDL_CFLAGS) -Isrc tools/render_scene_test.c src/rhi_gl.c src/rhi_gl_state.c $(SDL_LIBS) -lGLESv2 -lm -o build/render_scene_gles_test
	SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy ./build/render_scene_gles_test

render-target-gl-test:
	@mkdir -p build
	$(CC) -std=c99 -O2 -Wall -Wextra -Werror -Isrc $(SDL_CFLAGS) tools/render_target_gl_test.c src/render_target.c src/post_chain.c src/rhi_gl.c src/rhi_gl_state.c -o build/render_target_gl_test $(SDL_LIBS) -lGL -lm
	SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy ./build/render_target_gl_test
	$(CC) -std=c99 -O2 -Wall -Wextra -Werror -DN2_GLES -DRHI_GL_DEPTH_TEST -Isrc $(SDL_CFLAGS) tools/render_target_gl_test.c src/render_target.c src/post_chain.c src/rhi_gl.c src/rhi_gl_state.c -o build/render_target_gles_test $(SDL_LIBS) -lGLESv2 -lm
	SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy ./build/render_target_gles_test

SPEED_BLUR_TEST_SRC := tools/speed_blur_test.c src/speed_blur.c src/render_target.c src/post_chain.c src/screen_tint.c src/rhi_gl.c src/rhi_gl_state.c
.PHONY: speed-blur-test
speed-blur-test:
	@mkdir -p build
	$(CC) -std=c99 -O2 -Wall -Wextra -Werror -Isrc $(SDL_CFLAGS) $(SPEED_BLUR_TEST_SRC) -o build/speed_blur_gl_test $(SDL_LIBS) -lGL -lm
	SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy ./build/speed_blur_gl_test
	$(CC) -std=c99 -O2 -Wall -Wextra -Werror -DN2_GLES -Isrc $(SDL_CFLAGS) $(SPEED_BLUR_TEST_SRC) -o build/speed_blur_gles_test $(SDL_LIBS) -lGLESv2 -lm
	SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy ./build/speed_blur_gles_test
tests: speed-blur-test

STREAK_TEST_SRC := tools/light_streaks_test.c src/render_target.c src/post_chain.c src/screen_tint.c src/rhi_gl.c src/rhi_gl_state.c
.PHONY: light-streaks-test
light-streaks-test:
	@mkdir -p build
	$(CC) -std=c99 -O2 -Wall -Wextra -Werror -Isrc $(SDL_CFLAGS) $(STREAK_TEST_SRC) -o build/light_streaks_gl_test $(SDL_LIBS) -lGL -lm
	SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy ./build/light_streaks_gl_test
	$(CC) -std=c99 -O2 -Wall -Wextra -Werror -DN2_GLES -Isrc $(SDL_CFLAGS) $(STREAK_TEST_SRC) -o build/light_streaks_gles_test $(SDL_LIBS) -lGLESv2 -lm
	SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy ./build/light_streaks_gles_test
tests: light-streaks-test
.PHONY: vk-speed-blur-test
vk-speed-blur-test: tools/speed_blur_test.c src/speed_blur.c src/render_target.c src/post_chain.c src/screen_tint.c src/rhi_vk.c src/generated_shaders_vk.h
	@mkdir -p build
	$(CC) $(VK_CFLAGS) tools/speed_blur_test.c src/speed_blur.c src/render_target.c src/post_chain.c src/screen_tint.c src/rhi_vk.c -o build/speed_blur_vk_test$(EXEEXT) $(VK_LIBS) -lm
	$(VK_RUN_ENV) ./build/speed_blur_vk_test$(EXEEXT)

resource-map-test: tools/resource_map_test.c src/resource.c src/resource.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/resource_map_test.c src/resource.c -o build/resource_map_test$(EXEEXT) -lm
	./build/resource_map_test$(EXEEXT)

.PHONY: resource-map-test

resource-circuits-test: tools/resource_circuits_test.c src/resource.c src/resource.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/resource_circuits_test.c src/resource.c -o build/resource_circuits_test$(EXEEXT) -lm
	./build/resource_circuits_test$(EXEEXT)
.PHONY: resource-circuits-test

dir-scan-test: tools/dir_scan_test.c src/dir_scan.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/dir_scan_test.c -o build/dir_scan_test$(EXEEXT)
	./build/dir_scan_test$(EXEEXT)
.PHONY: dir-scan-test

# Data-root option parsing, no assets or graphics needed. Keep DebugUI enabled.
data-path-cli-test: debug
	sh tools/data_path_cli_test.sh ./$(GAME)
.PHONY: data-path-cli-test

# Route-state layer for the selected-route arrow (src/route_guide.c): synthetic,
# data-free. The shipped-route check is route-guide-check (needs DATA).
route-guide-test: tools/route_guide_test.c src/route_guide.c src/route_guide.h src/camera.c src/camera.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/route_guide_test.c src/route_guide.c src/camera.c -o build/route_guide_test -lm
	./build/route_guide_test

.PHONY: route-guide-test

# Local asset check: route_guide_eval over every shipped event route (needs DATA).
route-guide-check: tools/route_guide_check.c src/route_guide.c src/route_guide.h src/ai.c src/world.c src/resource.c src/world_instance.c $(SHOP_DOOR_SRC) src/render.c src/render_params.c src/rhi_gl_state.c src/rhi_gl.c src/tex_override.c src/physics.c $(HDRS) src/generated_shaders.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/route_guide_check.c src/route_guide.c src/ai.c src/world.c src/resource.c src/world_instance.c $(SHOP_DOOR_SRC) src/render.c src/render_params.c src/rhi_gl_state.c src/rhi_gl.c src/tex_override.c src/physics.c -o build/route_guide_check $(SDL_LIBS) $(GL_LIBS) -lz -lm

.PHONY: route-guide-check

# Provenance census for a race direction-arrow asset (needs DATA; prints only).
route-arrow-census: build/route_arrow_census
build/route_arrow_census: tools/route_arrow_census.c $(UGUI_SRC) $(UGUI_HDR)
	@mkdir -p build
	$(CC) $(CFLAGS) $(UGUI_FLAGS) tools/route_arrow_census.c $(UGUI_SRC) -o $@ $(UGUI_IMAGE_LIBS) -lm
	./build/route_arrow_census "$(DATA)"

.PHONY: route-arrow-census

# Local asset check: minimap route vs authored route nodes and TRACKMAP (needs DATA).
route-minimap-check: tools/route_minimap_check.c src/hud_asset.c src/hud_texture.c src/ugui/ugui_codec.c src/ai.c src/world.c src/resource.c src/world_instance.c $(SHOP_DOOR_SRC) src/render.c src/render_params.c src/rhi_gl_state.c src/rhi_gl.c src/tex_override.c src/physics.c $(HDRS) src/generated_shaders.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/route_minimap_check.c src/hud_asset.c src/hud_texture.c src/ugui/ugui_codec.c src/ai.c src/world.c src/resource.c src/world_instance.c $(SHOP_DOOR_SRC) src/render.c src/render_params.c src/rhi_gl_state.c src/rhi_gl.c src/tex_override.c src/physics.c -o build/route_minimap_check $(SDL_LIBS) $(GL_LIBS) -lz -lm

.PHONY: route-minimap-check

# Retail front end / game flow / touch / scripted input (M1 Phase 3).
.PHONY: split-stream-audit split-view-test fe-screen-test game-flow-test input-script-test touch-controls-test game-catalog-check
fe-screen-test: tools/fe_screen_test.c src/fe_entries.c src/fe_screen.c src/gui_carousel.c src/ugui/ugui_util.c $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/fe_screen_test.c src/fe_entries.c src/fe_screen.c src/gui_carousel.c src/ugui/ugui_util.c -o build/fe_screen_test -lm
	./build/fe_screen_test
# Task AY: front-end cover zoom / backdrop quad (header-only src/fe_backdrop.h)
fe-backdrop-test: tools/fe_backdrop_test.c src/fe_backdrop.h $(UGUI_SRC) $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/fe_backdrop_test.c $(UGUI_SRC) -o build/fe_backdrop_test $(UGUI_IMAGE_LIBS) -lm
	./build/fe_backdrop_test
# M1 task B screens (docs/parity/M1-SCREENS-INTEGRATION.md)
SCREENS_TEST_SRC = src/fe_dyno_math.c src/fe_dyno_nos.c src/fe_dyno_graph.c src/fe_dyno_scalar.c src/fe_dyno_gear.c src/career.c src/fe_sms.c src/garage.c src/fe_garage.c src/fe_menu.c src/fe_lot.c src/fe_perf.c src/fe_paint.c src/fe_sponsor.c src/fe_vinyl.c src/race_rules.c src/fe_track.c src/fe_trax.c src/fe_lan.c src/lan.c src/fe_credits.c src/fe_car.c src/postrace.c src/fe_profile.c src/fe_entries.c src/fe_screen.c src/gui_view.c $(GUI_ART_SRC) src/options_menu.c src/settings.c src/controls_store.c src/controls_sdl.c $(UGUI_SRC) src/ugui/ugui_gl.c src/rhi_gl.c src/rhi_gl_state.c
SCREENS_TEST_SRC += src/car_rating.c src/fe_worldmap.c src/career_data.c src/pause_menu.c
SCREENS_TEST_SRC += src/touch_controls.c src/ui_flat.c
SCREENS_TEST_SRC += src/fe_status.c src/fe_magazine.c src/fe_cover_art.c   # career Status and cover presentation
SCREENS_TEST_SRC += src/fe_cover_store.c src/fe_cover_tex.c
SCREENS_TEST_SRC += src/fe_crib_save_view.c src/fe_mc_locale.c
.PHONY: fe-trax-test
fe-trax-test: tools/fe_trax_test.c $(SCREENS_TEST_SRC) $(HDRS)
	@mkdir -p build/scratch/fe_trax_root
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/fe_trax_test.c $(SCREENS_TEST_SRC) -o build/fe_trax_test $(SDL_LIBS) $(GL_LIBS) $(UGUI_IMAGE_LIBS) $(SETTINGS_LIBS) -lm
	./build/fe_trax_test build/scratch/fe_trax_root
tests: fe-trax-test

fe-track-test: tools/fe_track_test.c src/fe_track.c src/fe_car.c $(HDRS)
	@mkdir -p build
	$(CC) -std=c99 -Wall -Wextra -Werror -ffunction-sections -fdata-sections $(SDL_CFLAGS) -Isrc tools/fe_track_test.c src/fe_track.c src/fe_car.c src/race_rules.c -lm -Wl,--gc-sections -o build/fe_track_test
	./build/fe_track_test
.PHONY: fe-lot-test
# src/resource.c is the retail block's reader of the installed-car directory (res_list_cars), which is
# the reachable set of fe_lot.c's run-time CAR_NAME_<model> key; the rest of the test needs no data root.
fe-lot-test: tools/fe_lot_test.c src/resource.c $(SCREENS_TEST_SRC) $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/fe_lot_test.c src/resource.c $(SCREENS_TEST_SRC) -o build/fe_lot_test $(SDL_LIBS) $(GL_LIBS) $(UGUI_IMAGE_LIBS) $(SETTINGS_LIBS) -lm
	./build/fe_lot_test
# Task AA: the SMS mailbox. The target copies the fe-lot-test shape (the shared GUI_ART_SRC + ugui blob)
# plus src/options_menu.c and src/settings.c, which gui_view's option list reaches, and the libpng /
# libcrypto the ugui art reader reaches. No GL is needed - fe_sms_test never draws a package.
# Retail text is read from LANGUAGES/English.bin at run time, so $OPENUG2_DATA only affects the retail
# check, never the build.
SMS_TEST_SRC = src/fe_sms.c src/career_data.c $(GUI_ART_SRC) src/gui_view.c src/options_menu.c src/settings.c $(UGUI_SRC)
fe-sms-test: tools/fe_sms_test.c $(SMS_TEST_SRC) $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/fe_sms_test.c $(SMS_TEST_SRC) -o build/fe_sms_test $(SDL_LIBS) $(SETTINGS_LIBS) $(UGUI_IMAGE_LIBS) -lz -lm
	./build/fe_sms_test
.PHONY: fe-sms-test fe-sms-delete-test
fe-sms-delete-test: tools/fe_sms_delete_test.c $(SCREENS_TEST_SRC) $(HDRS)
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/fe_sms_delete_test.c $(SCREENS_TEST_SRC) -o build/fe_sms_delete_test $(SDL_LIBS) $(GL_LIBS) $(UGUI_IMAGE_LIBS) $(SETTINGS_LIBS) -lz -lm
	./build/fe_sms_delete_test
tests: fe-sms-delete-test
# Task AS: the career Status family (UI_Status_Master/Region/Career/DVD). fe_status_host_check binds
# and syncs each page against the retail packages through the FE asset loader, no GL. Like fe-sms-test
# it copies GUI_ART_SRC + gui_view + options_menu + settings + the ugui blob and libpng/libcrypto; the
# career core (career.c/career_data.c) supplies the getters the value nodes read. Needs $OPENUG2_DATA.
STATUS_CHECK_SRC = src/fe_status.c src/career.c src/career_data.c $(GUI_ART_SRC) src/gui_view.c src/options_menu.c src/settings.c src/controls_store.c src/controls_sdl.c src/garage.c $(UGUI_SRC)
fe-status-check: tools/fe_status_host_check.c $(STATUS_CHECK_SRC) $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/fe_status_host_check.c $(STATUS_CHECK_SRC) -o build/fe_status_host_check $(SDL_LIBS) $(SETTINGS_LIBS) $(UGUI_IMAGE_LIBS) -lz -lm
	@if [ -z "$$OPENUG2_DATA" ]; then echo "SKIP: OPENUG2_DATA not set"; exit 77; fi; ./build/fe_status_host_check "$$OPENUG2_DATA"
fe-magazine-check: tools/fe_magazine_host_check.c $(STATUS_CHECK_SRC) src/fe_magazine.c src/fe_cover_art.c src/fe_cover_store.c src/fe_cover_tex.c $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/fe_magazine_host_check.c src/fe_magazine.c src/fe_cover_art.c src/fe_cover_store.c src/fe_cover_tex.c $(STATUS_CHECK_SRC) -o build/fe_magazine_host_check $(SDL_LIBS) $(SETTINGS_LIBS) $(UGUI_IMAGE_LIBS) -lz -lm
	@if [ -z "$$OPENUG2_DATA" ]; then echo "SKIP: OPENUG2_DATA not set"; exit 77; fi; ./build/fe_magazine_host_check "$$OPENUG2_DATA"
# Task AS: seeds a career save with a cover already earned, so a cold-start screenshot script can
# reach the Status family / Magazine browser without playing four stage-2 world races first.
seed-career-save: tools/seed_career_save.c src/career.c src/career_data.c src/settings.c $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/seed_career_save.c src/career.c src/career_data.c src/settings.c -o build/seed_career_save $(SETTINGS_LIBS) -lz -lm
.PHONY: fe-perf-test
fe-perf-test: tools/fe_perf_test.c $(SCREENS_TEST_SRC) $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/fe_perf_test.c $(SCREENS_TEST_SRC) -o build/fe_perf_test $(SDL_LIBS) $(GL_LIBS) $(UGUI_IMAGE_LIBS) $(SETTINGS_LIBS) -lm
	./build/fe_perf_test
postrace-test: tools/postrace_test.c $(SCREENS_TEST_SRC) $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/postrace_test.c $(SCREENS_TEST_SRC) -o build/postrace_test $(SDL_LIBS) $(GL_LIBS) $(UGUI_IMAGE_LIBS) $(SETTINGS_LIBS) -lm
	./build/postrace_test
fe-binding-test: tools/fe_binding_test.c src/fe_binding.h
	@mkdir -p build
	$(CC) -std=c99 -Wall -Wextra -Werror -Isrc tools/fe_binding_test.c -o build/fe_binding_test
	./build/fe_binding_test
# Retail-data checks (need DATA / OPENUG2_DATA; not part of the data-free unit gate)
fe-binding-check: tools/fe_binding_check.c src/fe_binding.h
	@mkdir -p build
	$(CC) -std=c99 -D_DEFAULT_SOURCE -Wall -Wextra -Isrc tools/fe_binding_check.c src/ugui/ugui_bundle.c src/ugui/ugui_codec.c src/ugui/ugui_fng.c src/ugui/ugui_util.c src/ugui/ugui_anim.c -lm -o build/fe_binding_check
	./build/fe_binding_check
fe-screens-check: tools/fe_screens_check.c $(SCREENS_TEST_SRC) $(HDRS)
	@mkdir -p build/scratch/fe-screens
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/fe_screens_check.c $(SCREENS_TEST_SRC) src/music.c src/music_player.c src/music_trax.c -o build/fe_screens_check $(SDL_LIBS) $(GL_LIBS) $(UGUI_IMAGE_LIBS) $(SETTINGS_LIBS) -lm
	SDL_VIDEODRIVER=offscreen ./build/fe_screens_check "$(OPENUG2_DATA)" build/scratch/fe-screens
game-flow-test: tools/game_flow_test.c src/game_flow.c src/pause_entries.c $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/game_flow_test.c src/game_flow.c src/pause_entries.c -o build/game_flow_test
	./build/game_flow_test
split-stream-audit: tools/split_stream_audit.c src/world_instance.c src/world_instance.h src/split_view.h src/world.c src/world.h src/resource.c src/physics.c $(SHOP_DOOR_SRC)
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -ffunction-sections -fdata-sections -Isrc tools/split_stream_audit.c src/world.c src/resource.c src/physics.c $(SHOP_DOOR_SRC) -Wl,--gc-sections -o build/split_stream_audit $(SDL_LIBS) -lm

split-view-test: tools/split_view_test.c src/split_view.c src/split_view.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/split_view_test.c src/split_view.c -o build/split_view_test -lm
	./build/split_view_test
input-script-test: tools/input_script_test.c src/input_script.c src/input_script.h src/touch_controls.c src/touch_controls.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -ffunction-sections -fdata-sections -Isrc tools/input_script_test.c src/input_script.c src/touch_controls.c -Wl,$(if $(filter Darwin,$(UNAME)),-dead_strip,--gc-sections) -o build/input_script_test $(SDL_LIBS) -lm
	SDL_VIDEODRIVER=dummy ./build/input_script_test build/scratch/input_script_test.script
touch-controls-test: tools/touch_controls_test.c src/touch_controls.c $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/touch_controls_test.c src/touch_controls.c -o build/touch_controls_test $(SDL_LIBS) -lm
	SDL_VIDEODRIVER=dummy ./build/touch_controls_test
# Build only: needs the retail data, run `build/game_catalog_check $(DATA)` by hand.
game-catalog-check: tools/game_catalog_check.c src/game_catalog.c src/car_rating.c src/ugui/ugui_util.c src/resource.c src/world.c src/world_instance.c src/render.c src/render_params.c src/rhi_gl_state.c src/rhi_gl.c src/tex_override.c src/physics.c $(SHOP_DOOR_SRC) src/ai.c $(HDRS) src/generated_shaders.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -DWORLD_INSTANCE_TESTING -Isrc tools/game_catalog_check.c src/game_catalog.c src/car_rating.c src/ugui/ugui_util.c src/ai.c src/world.c src/resource.c src/world_instance.c src/render.c src/render_params.c src/rhi_gl_state.c src/rhi_gl.c src/tex_override.c src/physics.c $(SHOP_DOOR_SRC) -o build/game_catalog_check $(SDL_LIBS) $(GL_LIBS) -lz -lm

# M2 (task E): Quick Race polish, front-end Options and Profile. See docs/parity/M2-OPTIONS-INTEGRATION.md.
fe-polish-test:
	@mkdir -p build
	$(CC) -std=c99 -Wall -Wextra -Werror -ffunction-sections -fdata-sections $(SDL_CFLAGS) -Isrc tools/fe_polish_test.c src/fe_track.c -Wl,--gc-sections -o build/fe_polish_test -lm
	./build/fe_polish_test

fe-polish-check:
	@mkdir -p build
	$(CC) -O0 -std=c99 -D_DEFAULT_SOURCE -Wall -Wextra -Wno-unused-function -ffunction-sections -fdata-sections $(UGUI_FLAGS) $(SDL_CFLAGS) -Isrc tools/fe_polish_check.c src/fe_track.c src/fe_car.c src/fe_lot.c src/career.c src/gui_view.c src/options_menu.c src/settings.c $(GUI_ART_SRC) src/controls_store.c src/controls_sdl.c $(UGUI_SRC) -Wl,--gc-sections -o build/fe_polish_check $(SDL_LIBS) $(UGUI_IMAGE_LIBS) $(SETTINGS_LIBS) -lm
	./build/fe_polish_check

fe-profile-test:
	@mkdir -p build/profile-fixtures
	$(CC) $(CFLAGS) -Isrc tools/fe_profile_test.c src/fe_profile.c src/settings.c -o build/fe_profile_test $(SETTINGS_LIBS) -lm
	./build/fe_profile_test "$$(mktemp -d build/profile-fixtures/run.XXXXXX)"

fe-options-test:
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/fe_options_test.c src/options_menu.c src/settings.c src/gui_timing.c src/gui_carousel.c src/gui_dialog.c src/gui_layout.c src/controls_menu.c src/controls_bind.c src/ugui/ugui_util.c -o build/fe_options_test $(SETTINGS_LIBS) -lm
	./build/fe_options_test

# Needs retail data and a writable output directory for retail-derived PNGs.
fe-m2-check:
	@test -n "$(OPENUG2_DATA)" || { echo "fe-m2-check: set OPENUG2_DATA" >&2; exit 2; }
	@test -n "$(M2_REPORT_DIR)" && test -d "$(M2_REPORT_DIR)" || { echo "fe-m2-check: set M2_REPORT_DIR to an existing output directory" >&2; exit 2; }
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/fe_m2_check.c $(SCREENS_TEST_SRC) -o build/fe_m2_check $(SDL_LIBS) $(GL_LIBS) $(UGUI_IMAGE_LIBS) $(SETTINGS_LIBS) -lm
	SDL_VIDEODRIVER=offscreen ./build/fe_m2_check "$(OPENUG2_DATA)" "$(M2_REPORT_DIR)"
.PHONY: fe-polish-test fe-polish-check fe-profile-test fe-options-test fe-m2-check

# M8 (task D): standalone retail .abk reader. Not linked into the game yet. See docs/parity/M8-SFX-BANKS.md.
sfx-bank-test: tools/sfx_bank_test.c src/sfx_bank.c src/sfx_bank.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/sfx_bank_test.c src/sfx_bank.c -o build/sfx_bank_test
	./build/sfx_bank_test

# Census over every *.abk under DATAROOT/SOUND:  make sfx-bank-census && ./build/sfx_bank_census "$(DATA)" [--wav DIR]
sfx-bank-census: tools/sfx_bank_census.c src/sfx_bank.c src/sfx_bank.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/sfx_bank_census.c src/sfx_bank.c -o build/sfx_bank_census
.PHONY: sfx-bank-test sfx-bank-census

# M8 SFX player (task G) and its in-game wiring. sfx-game-check needs OPENUG2_DATA (exit 77 = SKIP).
sfx-play-test: tools/sfx_play_test.c src/sfx_play.c src/sfx_bank.c src/sfx_play.h src/sfx_bank.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/sfx_play_test.c src/sfx_play.c src/sfx_bank.c -o build/sfx_play_test -lm
	./build/sfx_play_test
sfx-play-demo: tools/sfx_play_demo.c src/sfx_play.c src/sfx_bank.c src/sfx_play.h src/sfx_bank.h src/sfx_groups.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/sfx_play_demo.c src/sfx_play.c src/sfx_bank.c -o build/sfx_play_demo -lm
sfx-game-check: tools/sfx_game_check.c src/sfx_game.c src/sfx_game.h src/sfx_play.c src/sfx_bank.c src/mix_levels.h src/traffic_sound.h src/opponent_sound.h src/pe_image.h
	@mkdir -p build
	$(CC) -O1 -g -std=c99 -Wall -Wextra -Werror -D_DEFAULT_SOURCE -fsanitize=address,undefined -Isrc tools/sfx_game_check.c src/sfx_game.c src/sfx_play.c src/sfx_bank.c -o build/sfx_game_check -lm
	@if [ -z "$$OPENUG2_DATA" ]; then echo "SKIP: OPENUG2_DATA not set"; exit 77; fi; ./build/sfx_game_check "$$OPENUG2_DATA"

sfx-fe-capture audio-ae-test audio-ae-capture stereo-audio-test outspeech-audio-test: src/sfx_fe_curve.h
sfx-game-check sfx-fe-capture tyre-sound-test audio-ae-test audio-ae-capture collision-sound-test \
builtin-collision-test engine-map-test drift-mix-test blown-audio-test replay-audio-test driving-sound-test \
driving-sound-capture rival-playback-test shift-sound-test stereo-audio-test stereo-audio-capture \
turbo-sound-test turbo-audio-test outspeech-audio-test outspeech-device-test: $(GAME_AUDIO_HDRS)
# Front-end menu sounds. sfx-fe-test checks navigation, the graph pitch curve, layered playback and
# volume scaling (exit 77 SKIP without OPENUG2_DATA); the capture pulls scripted menu events
# through the real audio callback on the dummy driver and writes raw pcm evidence outside the repo.
sfx-fe-test: tools/sfx_fe_test.c src/sfx_fe.h src/sfx_fe_curve.h $(SFX_FE_TEST_SRC)
	@mkdir -p build
	@printf '%s\n' 'int main(void) { return 0; }' | $(CC) -x c - -fsanitize=address,undefined -o build/sfx_fe_asan_probe
	$(CC) -O1 -g -std=c99 -Wall -Wextra -Werror -D_DEFAULT_SOURCE -fsanitize=address,undefined -Isrc tools/sfx_fe_test.c $(SFX_FE_TEST_SRC) -o build/sfx_fe_test -lm
	@sh tools/sfx_fe_run.sh ./build/sfx_fe_asan_probe ./build/sfx_fe_test

sfx-fe-test-noasan: tools/sfx_fe_test.c src/sfx_fe.h src/sfx_fe_curve.h $(SFX_FE_TEST_SRC)
	@mkdir -p build
	$(CC) -O1 -g -std=c99 -Wall -Wextra -Werror -D_DEFAULT_SOURCE -fsanitize=undefined -Isrc tools/sfx_fe_test.c $(SFX_FE_TEST_SRC) -o build/sfx_fe_test_noasan -lm
	@if [ -z "$$OPENUG2_DATA" ]; then echo "sfx-fe-test: SKIP (OPENUG2_DATA not set)"; exit 77; fi; ./build/sfx_fe_test_noasan "$$OPENUG2_DATA"

.PHONY: sfx-fe-thread-test
sfx-fe-thread-test: tools/sfx_fe_thread_test.c src/sfx_fe.c src/sfx_fe.h src/sfx_fe_curve.h src/sfx_play.c src/sfx_bank.c
	@mkdir -p build
	$(CC) -O1 -g -std=c99 -Wall -Wextra -Werror -D_DEFAULT_SOURCE -Isrc tools/sfx_fe_thread_test.c src/sfx_play.c src/sfx_bank.c -o build/sfx_fe_thread_test -lm -pthread
	./build/sfx_fe_thread_test

sfx-fe-capture: tools/sfx_fe_capture.c src/audio.c src/audio.h src/sfx_fe.h src/sfx_fe.c src/sfx_game.c src/sfx_game.h src/sfx_play.c src/sfx_bank.c src/speech.c src/bigf.c src/mtalk.c
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/sfx_fe_capture.c src/sfx_play.c src/sfx_bank.c src/speech.c src/bigf.c src/mtalk.c -o build/sfx_fe_capture $(SDL_LIBS) -lm
.PHONY: sfx-fe-test sfx-fe-test-noasan sfx-fe-capture
# Tyre sound rules on the player's own banks; exit 77 = SKIP without OPENUG2_DATA.
engine-sweep-test: tools/engine_sweep_test.c src/engine_sweep.h
	@mkdir -p build
	$(CC) -O1 -g -std=c99 -Wall -Wextra -Werror -D_DEFAULT_SOURCE -fsanitize=undefined -fno-sanitize-recover=all -Isrc $< -o build/engine_sweep_test -lm
	./build/engine_sweep_test
.PHONY: engine-sweep-test
engine-revs-test: tools/engine_revs_test.c src/engine_revs.h
	@mkdir -p build
	$(CC) -O1 -g -std=c99 -Wall -Wextra -Werror -D_DEFAULT_SOURCE -fsanitize=undefined -fno-sanitize-recover=all -Isrc $< -o build/engine_revs_test -lm
	./build/engine_revs_test
.PHONY: engine-revs-test
engine-program-test: tools/engine_program_test.c src/engine_program.h
	@mkdir -p build
	$(CC) -O1 -g -std=c99 -Wall -Wextra -Werror -D_DEFAULT_SOURCE -fsanitize=undefined -fno-sanitize-recover=all -Isrc $< -o build/engine_program_test -lm
	./build/engine_program_test $${OPENUG2_DATA:+"$$OPENUG2_DATA"}
.PHONY: engine-program-test

tyre-sound-test: tools/tyre_sound_test.c src/tyre_sound.h src/traffic_sound.h src/sfx_game.c src/sfx_game.h src/sfx_play.c src/sfx_bank.c
	@mkdir -p build
	$(CC) -O1 -g -std=c99 -Wall -Wextra -Werror -D_DEFAULT_SOURCE -fsanitize=undefined -fno-sanitize-recover=all -Isrc tools/tyre_sound_test.c src/sfx_game.c src/sfx_play.c src/sfx_bank.c -o build/tyre_sound_test -lm
	@if [ -z "$$OPENUG2_DATA" ]; then echo "SKIP: OPENUG2_DATA not set"; exit 77; fi; ./build/tyre_sound_test "$$OPENUG2_DATA"
.PHONY: sfx-play-test sfx-play-demo sfx-game-check tyre-sound-test

# M6 career (data reader, rules/save, host glue). Data-dependent checks need OPENUG2_DATA (exit 77 = SKIP).
CAREER_CORE := src/career_data.c src/career.c src/settings.c
career-data-test: tools/career_data_test.c src/career_data.c src/career_data.h
	@mkdir -p build
	$(CC) -O2 -std=c99 -Wall -Wextra -D_DEFAULT_SOURCE -Isrc tools/career_data_test.c src/career_data.c -o build/career_data_test -lm
	./build/career_data_test

hud-neighbourhood-test: tools/hud_neighbourhood_test.c src/hud_neighbourhood.h src/career_data.c src/ugui/ugui_util.c
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/hud_neighbourhood_test.c src/career_data.c src/ugui/ugui_util.c -o build/hud_neighbourhood_test -lm
	./build/hud_neighbourhood_test
career-test: tools/career_test.c src/career.c src/career.h src/career_data.c src/settings.c
	@mkdir -p build/scratch
	$(CC) -O2 -std=c99 -Wall -Wextra -D_DEFAULT_SOURCE -Isrc tools/career_test.c $(CAREER_CORE) -o build/career_test -lm
	./build/career_test

.PHONY: decal-layout-test
decal-layout-test: tools/decal_layout_test.c src/decal_layout.h $(CAREER_CORE)
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror -Isrc tools/decal_layout_test.c $(CAREER_CORE) -o build/scratch/decal_layout_test -lm -lz
	./build/scratch/decal_layout_test $(DATA) > build/scratch/DECAL-INVENTORY.tsv

.PHONY: decal-shop-test
decal-shop-test: tools/decal_shop_test.c src/decal_shop.h src/decal_layout.h $(CAREER_CORE)
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror -Isrc tools/decal_shop_test.c $(CAREER_CORE) -o build/scratch/decal_shop_test -lm -lz
	./build/scratch/decal_shop_test $(DATA)
career-sms-delete-test: tools/career_sms_delete_test.c $(CAREER_CORE) src/career.h src/world_tips.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror -Isrc tools/career_sms_delete_test.c $(CAREER_CORE) -o build/career_sms_delete_test -lm
	./build/career_sms_delete_test
.PHONY: career-sms-delete-test
tests: career-sms-delete-test
career-data-check: tools/career_data_check.c src/career_data.c src/career_data.h
	@mkdir -p build
	$(CC) -O2 -std=c99 -Wall -Wextra -D_DEFAULT_SOURCE -Isrc tools/career_data_check.c src/career_data.c -o build/career_data_check -lm
	@if [ -z "$$OPENUG2_DATA" ]; then echo "SKIP: OPENUG2_DATA not set"; exit 77; fi; ./build/career_data_check "$$OPENUG2_DATA"
career-host-check: tools/career_host_check.c src/career_host.c src/career_host.h src/preset_car.c $(CAREER_CORE) $(DRIVE_TEST_SRC)
	@mkdir -p build/scratch/career_host_tmp
	@if [ -z "$$OPENUG2_DATA" ]; then echo "SKIP: OPENUG2_DATA not set"; exit 77; fi
	@# Some 39-bit AArch64 kernels cannot map ASan's fixed allocator range.
	@set -e; \
	sanitizers=address,undefined; \
	printf '%s\n' 'int main(void) { return 0; }' | \
	    $(CC) -x c - -fsanitize=$$sanitizers -o build/scratch/career_host_tmp/asan_probe; \
	if probe_output=$$(build/scratch/career_host_tmp/asan_probe 2>&1); then :; \
	else \
	    case "$$probe_output" in \
	        *'AddressSanitizer: CHECK failed: sanitizer_allocator_primary64.h:'*'(0x500000000000, 0xfffffffffffffff4)'*) \
	            echo "SKIP: AddressSanitizer cannot reserve its allocator range on this host; running career checks with UBSan"; \
	            sanitizers=undefined ;; \
	        *) printf '%s\n' "$$probe_output" >&2; exit 1 ;; \
	    esac; \
	fi; \
	$(CC) -O1 -g -std=c99 -Wall -Wextra -Wno-unused-function -D_DEFAULT_SOURCE -fsanitize=$$sanitizers -fno-sanitize-recover=undefined $(SDL_CFLAGS) -Isrc tools/career_host_check.c src/career_host.c src/preset_car.c $(CAREER_CORE) $(DRIVE_TEST_SRC) -o build/career_host_check -lm; \
	./build/career_host_check "$$OPENUG2_DATA" build/scratch/career_host_tmp
career-walk: tools/career_walk.c $(CAREER_CORE)
	@mkdir -p build/scratch/career_walk_tmp
	$(CC) -O2 -std=c99 -Wall -Wextra -D_DEFAULT_SOURCE -Isrc tools/career_walk.c $(CAREER_CORE) -o build/career_walk -lm
	@if [ -z "$$OPENUG2_DATA" ]; then echo "SKIP: OPENUG2_DATA not set"; exit 77; fi; ./build/career_walk "$$OPENUG2_DATA" build/scratch/career_walk_tmp $(WALK_ARGS)
.PHONY: career-data-test career-test career-data-check career-host-check career-walk

# Retail preset cars (GLOBALB 0x00030220): decoder, dump and check. Exit 77 = SKIP (no data).
preset-car-dump: tools/preset_car_dump.c src/preset_car.c src/preset_car.h
	@mkdir -p build
	$(CC) -O2 -std=c99 -Wall -Wextra -D_DEFAULT_SOURCE -Isrc tools/preset_car_dump.c src/preset_car.c -o build/preset_car_dump
	@if [ -z "$$OPENUG2_DATA" ]; then echo "SKIP: OPENUG2_DATA not set"; exit 77; fi; ./build/preset_car_dump "$$OPENUG2_DATA"
preset-car-check: tools/preset_car_check.c src/preset_car.c src/preset_car.h src/career_data.c
	@mkdir -p build
	$(CC) -O1 -g -std=gnu99 -Wall -Wextra -D_DEFAULT_SOURCE -fsanitize=address,undefined -Isrc tools/preset_car_check.c src/preset_car.c src/career_data.c -o build/preset_car_check -lm
	@if [ -z "$$OPENUG2_DATA" ]; then echo "SKIP: OPENUG2_DATA not set"; exit 77; fi; ./build/preset_car_check "$$OPENUG2_DATA"
.PHONY: preset-car-dump preset-car-check

# M7 race rules (task F): synthetic unit tests and data checks. Recipes from docs/parity/M7-RACE-RULES-INTEGRATION.md.
M7_TFLAGS := -O0 -std=c99 -D_DEFAULT_SOURCE -Wall -Wextra -Werror -Wno-unused-function
.PHONY: drag-lanes-test drag-lane-limits-test drag-path-test drag-transfer-test
tests: drag-lanes-test drag-lane-limits-test drag-path-test drag-transfer-test
drag-transfer-test:
	@mkdir -p build/scratch
	$(CC) $(M7_TFLAGS) -ffunction-sections -fdata-sections $(SDL_CFLAGS) -Isrc tools/drag_transfer_test.c src/drag_lanes.c src/physics.c -Wl,--gc-sections -lm -o build/scratch/drag_transfer_test
	build/scratch/drag_transfer_test
drag-path-test:
	@mkdir -p build/scratch
	$(CC) $(M7_TFLAGS) -Isrc tools/drag_path_test.c -lm -o build/scratch/drag_path_test
	build/scratch/drag_path_test
drag-lanes-test:
	@mkdir -p build/scratch
	$(CC) $(M7_TFLAGS) -ffunction-sections -fdata-sections $(SDL_CFLAGS) -Isrc tools/drag_lanes_test.c src/drag_lanes.c src/ai.c src/resource.c -Wl,--gc-sections -lz -lm -o build/scratch/drag_lanes_test
	build/scratch/drag_lanes_test $(if $(wildcard $(OPENUG2_DATA)/TRACKS),"$(OPENUG2_DATA)/TRACKS")
drag-lane-limits-test:
	@mkdir -p build/scratch
	$(CC) $(M7_TFLAGS) -Isrc tools/drag_lane_limits_test.c -lm -o build/scratch/drag_lane_limits_test
	build/scratch/drag_lane_limits_test
drag-physics-test:
	@mkdir -p build
	$(CC) $(M7_TFLAGS) -ffunction-sections -fdata-sections -Isrc tools/drag_physics_test.c src/physics.c src/race_rules.c -Wl,--gc-sections -lm -o build/drag_physics_test
	./build/drag_physics_test
drag-speed-check:
	@mkdir -p build
	$(CC) $(M7_TFLAGS) -ffunction-sections -fdata-sections -Isrc tools/drag_speed_check.c src/physics.c src/race_rules.c src/drivetrain.c src/drive_stage1.c src/braking.c src/resistance.c src/lateral.c src/contact.c src/body_response.c src/drive_contact.c src/tune_range.c -Wl,--gc-sections -lm -o build/drag_speed_check
	./build/drag_speed_check
race-drag-rules-test:
	@mkdir -p build
	$(CC) $(M7_TFLAGS) -ffunction-sections -fdata-sections -Isrc tools/race_drag_rules_test.c src/race_rules.c src/physics.c -Wl,--gc-sections -lm -o build/race_drag_rules_test
	./build/race_drag_rules_test
race-drift-rules-test:
	@mkdir -p build
	$(CC) $(M7_TFLAGS) -Isrc tools/race_drift_rules_test.c src/race_rules.c -lm -o build/race_drift_rules_test
	./build/race_drift_rules_test
race-series-rules-test:
	@mkdir -p build
	$(CC) $(M7_TFLAGS) -Isrc tools/race_series_rules_test.c src/race_rules.c -lm -o build/race_series_rules_test
	./build/race_series_rules_test
career-heats-test: tools/career_heats_test.c src/career_heats.h src/career_url_result.h src/career_data.c src/race_rules.c $(HDRS)
	@mkdir -p build
	$(CC) $(M7_TFLAGS) $(SDL_CFLAGS) -ffunction-sections -fdata-sections -Isrc tools/career_heats_test.c src/career_data.c src/race_rules.c -Wl,--gc-sections -lm -o build/career_heats_test
	./build/career_heats_test
.PHONY: career-heats-test
tests: career-heats-test
career-traffic-test: tools/career_traffic_test.c src/career_heats.h src/career_data.c src/race_rules.c $(HDRS)
	@mkdir -p build
	$(CC) $(M7_TFLAGS) $(SDL_CFLAGS) -ffunction-sections -fdata-sections -Isrc tools/career_traffic_test.c src/career_data.c src/race_rules.c -Wl,--gc-sections -lm -o build/career_traffic_test
	./build/career_traffic_test
.PHONY: career-traffic-test
tests: career-traffic-test
race-series-ai-test:
	@mkdir -p build
	$(CC) -O0 -std=c99 -D_DEFAULT_SOURCE -Wall -Wextra -Wno-unused-function -ffunction-sections -fdata-sections $(SDL_CFLAGS) -Isrc tools/race_series_ai_test.c src/ai.c src/physics.c src/race_rules.c -Wl,--gc-sections -lm -o build/race_series_ai_test
	./build/race_series_ai_test
race-options-test:
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/race_options_test.c src/race_rules.c -o build/race_options_test -lm
	./build/race_options_test
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -ffunction-sections -fdata-sections -Isrc tools/race_options_ai_test.c src/ai.c src/physics.c src/race_rules.c -Wl,--gc-sections -o build/race_options_ai_test -lm
	./build/race_options_ai_test
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -ffunction-sections -fdata-sections -Isrc tools/race_direction_test.c src/world.c src/physics.c src/race_rules.c -Wl,--gc-sections $(SDL_LIBS) $(GL_LIBS) -o build/race_direction_test -lm
	./build/race_direction_test
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -ffunction-sections -fdata-sections -Isrc tools/race_options_field_test.c src/ai.c src/world.c src/physics.c src/race_rules.c -Wl,--gc-sections $(SDL_LIBS) $(GL_LIBS) -o build/race_options_field_test -lm
	./build/race_options_field_test
race-rewards-test:
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/race_rewards_test.c src/race_rules.c -o build/race_rewards_test -lm
	./build/race_rewards_test
.PHONY: drag-physics-test drag-speed-check race-drag-rules-test race-drift-rules-test race-series-rules-test race-series-ai-test race-options-test race-rewards-test

# Garage (task J): synthetic store/model, FE flow, and retail-data check.
.PHONY: garage-test fe-garage-test garage-check
garage-test:
	@mkdir -p build
	$(CC) -g -std=c99 -D_DEFAULT_SOURCE -Wall -Wextra -Werror -Wno-unused-function $(GARAGE_TEST_FLAGS) -Isrc tools/garage_test.c src/garage.c src/settings.c $(SETTINGS_LIBS) -lm -o build/garage_test
	./build/garage_test

fe-garage-test:
	@mkdir -p build
	$(CC) -g -O0 -std=c99 -D_DEFAULT_SOURCE -Wall -Wextra -Werror -Wno-unused-function -ffunction-sections -fdata-sections $(GARAGE_TEST_FLAGS) $(SDL_CFLAGS) -Isrc tools/fe_garage_test.c src/fe_garage.c src/career.c src/career_data.c src/garage.c src/fe_profile.c src/settings.c src/gui_view.c src/fe_trace.c src/gui_carousel.c src/ugui/ugui_scene.c src/ugui/ugui_util.c -Wl,--gc-sections $(SETTINGS_LIBS) -lm -o build/fe_garage_test
	./build/fe_garage_test

.PHONY: car-decals-test fe-decal-shop-test
car-decals-test:
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror -Isrc tools/car_decals_test.c src/career_data.c -o build/scratch/car_decals_test -lz -lm
	DATA="$(OPENUG2_DATA)" ./build/scratch/car_decals_test

fe-decal-shop-test:
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror -ffunction-sections -fdata-sections -Isrc tools/fe_decal_shop_test.c src/career.c src/career_data.c src/garage.c src/settings.c src/gui_view.c src/gui_carousel.c src/ugui/ugui_scene.c src/ugui/ugui_util.c -Wl,--gc-sections -lz -lm -o build/scratch/fe_decal_shop_test
	OPENUG2_DATA="$(OPENUG2_DATA)" ./build/scratch/fe_decal_shop_test

garage-check:
	@mkdir -p build
	$(CC) -O0 -std=c99 -D_DEFAULT_SOURCE -Wall -Wextra -Wno-unused-function -ffunction-sections -fdata-sections $(SDL_CFLAGS) -Isrc tools/garage_check.c src/game_catalog.c src/car_rating.c src/world.c src/resource.c src/ugui/ugui_util.c -Wl,--gc-sections $(SDL_LIBS) -lGL -lz -lm -o build/garage_check
	./build/garage_check "$(OPENUG2_DATA)"

.PHONY: fe-worldmap-test
fe-worldmap-test: tools/fe_worldmap_test.c src/fe_worldmap.c src/fe_worldmap.h
	@mkdir -p build
	$(CC) -std=c99 -D_DEFAULT_SOURCE -Wall -Wextra -Werror -ffunction-sections -fdata-sections $(SDL_CFLAGS) -Isrc tools/fe_worldmap_test.c src/fe_worldmap.c -Wl,--gc-sections -lm -o build/fe_worldmap_test
	./build/fe_worldmap_test

.PHONY: rear-mirror-test
rear-mirror-test: tools/rear_mirror_test.c src/rear_mirror.h
	@mkdir -p build
	$(CC) -std=c99 -Wall -Wextra -Werror -Isrc tools/rear_mirror_test.c -lm -o build/rear_mirror_test
	./build/rear_mirror_test

.PHONY: rear-mirror-gl-test
rear-mirror-gl-test: tools/rear_mirror_test.c src/rear_mirror.c src/rear_mirror.h
	@mkdir -p build
	$(CC) -std=c99 -O2 -Wall -Wextra -Werror -DREAR_MIRROR_GL_TEST -Isrc $(SDL_CFLAGS) tools/rear_mirror_test.c src/rear_mirror.c src/render_target.c src/post_chain.c src/rhi_gl.c src/rhi_gl_state.c -o build/rear_mirror_gl_test $(SDL_LIBS) -lGL -lm
	SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy ./build/rear_mirror_gl_test
	$(CC) -std=c99 -O2 -Wall -Wextra -Werror -DREAR_MIRROR_GL_TEST -DN2_GLES -Isrc $(SDL_CFLAGS) tools/rear_mirror_test.c src/rear_mirror.c src/render_target.c src/post_chain.c src/rhi_gl.c src/rhi_gl_state.c -o build/rear_mirror_gles_test $(SDL_LIBS) -lGLESv2 -lm
	SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy ./build/rear_mirror_gles_test

# Isolated career shop fixture for scripted host captures (data required at invocation).
# CAREER_CORE holds platform-conditional helpers (settings.c's Windows-only delete callback)
# that the single-TU game build already silences with -Wno-unused-function; without the same
# flag here the shared sources leak warnings into every scripted-capture build.
career-shop-fixture: tools/career_shop_fixture.c $(CAREER_CORE) src/career.h
	@mkdir -p build
	$(CC) -O2 -std=c99 -Wall -Wextra -Wno-unused-function -D_DEFAULT_SOURCE -Isrc tools/career_shop_fixture.c $(CAREER_CORE) -o build/career_shop_fixture -lm
.PHONY: career-shop-fixture
career-shop-dialog-test: tools/career_shop_dialog_test.c src/gui_dialog.c src/gui_dialog.h
	@mkdir -p build
	$(CC) -O2 -std=c99 -Wall -Wextra -Werror -Isrc tools/career_shop_dialog_test.c src/gui_dialog.c -o build/career_shop_dialog_test
	./build/career_shop_dialog_test
.PHONY: career-shop-dialog-test

# Deterministic synthetic audio checks and dummy callback evidence capture.
audio-ae-test: tools/audio_ae_test.c src/audio.c src/audio.h src/sfx_game.c src/sfx_play.c src/sfx_bank.c src/sfx_fe.c src/speech.c src/bigf.c src/mtalk.c
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/audio_ae_test.c src/sfx_play.c src/sfx_bank.c src/sfx_fe.c src/speech.c src/bigf.c src/mtalk.c -o build/audio_ae_test $(SDL_LIBS) -lm
	./build/audio_ae_test

tests: audio-ae-test

audio-ae-capture: tools/audio_ae_capture.c src/audio.c src/audio.h src/sfx_game.c src/sfx_play.c src/sfx_bank.c src/sfx_fe.c src/speech.c src/bigf.c src/mtalk.c
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/audio_ae_capture.c src/sfx_play.c src/sfx_bank.c src/sfx_fe.c src/speech.c src/bigf.c src/mtalk.c -o build/audio_ae_capture $(SDL_LIBS) -lm
.PHONY: audio-ae-test audio-ae-capture

collision-sound-test: tools/collision_sound_test.c src/sfx_game.c src/sfx_game.h src/sfx_play.c src/sfx_bank.c src/mix_levels.h src/traffic_sound.h src/opponent_sound.h src/pe_image.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Isrc tools/collision_sound_test.c src/sfx_play.c src/sfx_bank.c -o build/scratch/collision_sound_test -lm
	build/scratch/collision_sound_test "$${OPENUG2_DATA:-$$HOME/nfsu2}"
.PHONY: collision-sound-test
tests: collision-sound-test

builtin-collision-test: tools/builtin_collision_test.c src/sfx_game.c src/sfx_game.h src/sfx_play.c src/sfx_bank.c src/mix_levels.h src/traffic_sound.h src/opponent_sound.h src/pe_image.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror -Isrc tools/builtin_collision_test.c src/sfx_play.c src/sfx_bank.c -o build/scratch/builtin_collision_test -lm
	build/scratch/builtin_collision_test "$(DATA)"
.PHONY: builtin-collision-test
tests: builtin-collision-test

object-sound-test: tools/object_sound_test.c src/object_sound.h src/asset_chunks.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror -Isrc tools/object_sound_test.c -o build/scratch/object_sound_test
	build/scratch/object_sound_test
	@if [ -f "$(DATA)/TRACKS/L4RA.BUN" ]; then build/scratch/object_sound_test "$(DATA)/TRACKS/L4RA.BUN" "$(DATA)/TRACKS/STREAML4RA.BUN"; fi

OBJECT_SOUND_REGION ?= L4RA
object-sound-bench: tools/object_sound_bench.c src/object_sound.h src/asset_chunks.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror -Isrc tools/object_sound_bench.c -o build/scratch/object_sound_bench
	build/scratch/object_sound_bench "$(DATA)/TRACKS/$(OBJECT_SOUND_REGION).BUN" "$(DATA)/TRACKS/STREAM$(OBJECT_SOUND_REGION).BUN"
.PHONY: object-sound-bench

car-contact-audio-test: tools/car_contact_audio_test.c src/ai.c src/physics.c src/world.c $(HDRS)
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror -ffunction-sections -fdata-sections $(SDL_CFLAGS) -Isrc tools/car_contact_audio_test.c src/ai.c src/physics.c src/world.c -Wl,--gc-sections -o build/scratch/car_contact_audio_test -lm
	build/scratch/car_contact_audio_test

.PHONY: object-sound-test car-contact-audio-test
tests: object-sound-test car-contact-audio-test

EXACT_DATA ?=
crash-sound-wav: tools/crash_sound_capture.c src/audio.c src/sfx_game.c $(HDRS) src/sfx_play.c src/sfx_bank.c src/sfx_fe.c src/speech.c src/bigf.c src/mtalk.c
	@mkdir -p build/scratch/wav
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/crash_sound_capture.c src/sfx_play.c src/sfx_bank.c src/sfx_fe.c src/speech.c src/bigf.c src/mtalk.c -o build/scratch/crash_sound_capture $(SDL_LIBS) -lm
	build/scratch/crash_sound_capture "$(DATA)" build/scratch/wav $(if $(EXACT_DATA),"$(EXACT_DATA)")
.PHONY: crash-sound-wav

crash-sound-compare-test: tools/crash_sound_compare_test.py
	python3 tools/crash_sound_compare_test.py build/scratch/wav/comparison.csv
.PHONY: crash-sound-compare-test

# Opponent engine voices. With OPENUG2_DATA set it also checks the installed banks and mix map.
opponent-sound-test: tools/opponent_sound_test.c src/audio.c src/sfx_game.c $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/opponent_sound_test.c $(SFX_FE_TEST_SRC) src/speech.c src/bigf.c src/mtalk.c -o build/opponent_sound_test $(SDL_LIBS) -lm
	./build/opponent_sound_test $(if $(wildcard $(OPENUG2_DATA)/SOUND/MIXMAPS/MAPOUTPUT.mxb),"$(OPENUG2_DATA)")
.PHONY: opponent-sound-test
tests: opponent-sound-test

# Levels of the in-game sound buses out of the user's mix map; tyre and road noise rules.
mix-levels-test: tools/mix_levels_test.c src/mix_levels.h src/opponent_sound.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/mix_levels_test.c -o build/mix_levels_test -lm
	./build/mix_levels_test $(if $(wildcard $(OPENUG2_DATA)/SOUND/MIXMAPS/MAPOUTPUT.mxb),"$(OPENUG2_DATA)")
.PHONY: mix-levels-test
tests: mix-levels-test

wind-bank-test: tools/wind_bank_test.c src/wind_bank.h src/sfx_bank.c src/sfx_bank.h src/traffic_sound.h src/opponent_sound.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/wind_bank_test.c src/sfx_bank.c -o build/wind_bank_test -lm
	OPENUG2_DATA=$(if $(wildcard $(OPENUG2_DATA)/SOUND/IG_GLOBAL/WIND_00_MB.abk),"$(OPENUG2_DATA)") ./build/wind_bank_test
.PHONY: wind-bank-test
tests: wind-bank-test

wind-mix-test: tools/wind_mix_test.c src/wind_mix.h src/mix_math.h src/mix_levels.h src/opponent_sound.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/wind_mix_test.c -o build/wind_mix_test -lm
	OPENUG2_DATA=$(if $(wildcard $(OPENUG2_DATA)/SOUND/MIXMAPS/MAPOUTPUT.mxb),"$(OPENUG2_DATA)") ./build/wind_mix_test
.PHONY: wind-mix-test
tests: wind-mix-test

wind-weather-test: tools/wind_weather_test.c src/wind_weather.h src/wind_bank.h src/sfx_bank.c src/sfx_bank.h src/traffic_sound.h src/opponent_sound.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/wind_weather_test.c src/sfx_bank.c -o build/wind_weather_test -lm
	OPENUG2_DATA=$(if $(wildcard $(OPENUG2_DATA)/SOUND/IG_GLOBAL/WIND_00_MB.abk),"$(OPENUG2_DATA)") ./build/wind_weather_test

wind-voice-test: tools/wind_voice_test.c src/wind_voice.h src/sfx_positioned.h src/sfx_play.h src/sfx_play.c src/sfx_bank.c src/sfx_bank.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/wind_voice_test.c src/sfx_play.c src/sfx_bank.c -o build/wind_voice_test -lm
	./build/wind_voice_test
.PHONY: wind-weather-test wind-voice-test
tests: wind-weather-test wind-voice-test

WIND_TEST_DATA = $(if $(and $(wildcard $(OPENUG2_DATA)/SOUND/IG_GLOBAL/WIND_00_MB.abk),$(wildcard $(OPENUG2_DATA)/SOUND/MIXMAPS/MAPOUTPUT.mxb)),"$(OPENUG2_DATA)")
wind-control-test: tools/wind_control_test.c $(WIND_CONTROL_HDRS) src/sfx_bank.c
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/wind_control_test.c src/sfx_bank.c -o build/wind_control_test -lm
	OPENUG2_DATA=$(WIND_TEST_DATA) ./build/wind_control_test
.PHONY: wind-control-test
tests: wind-control-test

wind-audio-test: tools/wind_audio_test.c $(WIND_AUDIO_HDRS) src/sfx_bank.c src/sfx_play.c
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/wind_audio_test.c src/sfx_bank.c src/sfx_play.c -o build/wind_audio_test -lm
	OPENUG2_DATA=$(WIND_TEST_DATA) ./build/wind_audio_test
wind-host-test: tools/wind_host_test.c $(GAME_AUDIO_HDRS) src/audio.c src/audio.h src/sfx_game.c src/sfx_game.h src/sfx_play.c src/sfx_bank.c src/echo.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/wind_host_test.c src/sfx_play.c src/sfx_bank.c src/sfx_fe.c src/speech.c src/bigf.c src/mtalk.c -o build/wind_host_test $(SDL_LIBS) -lm
	SDL_AUDIODRIVER=dummy OPENUG2_NO_ECHO=1 OPENUG2_DATA=$(WIND_TEST_DATA) ./build/wind_host_test
.PHONY: wind-audio-test wind-host-test
tests: wind-audio-test wind-host-test

rain-map-test: tools/rain_map_test.c src/rain_map.h $(TRACK_PROPERTY_HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/rain_map_test.c -o build/rain_map_test -lm
	OPENUG2_DATA=$(if $(wildcard $(OPENUG2_DATA)/TRACKS/L4RA.BUN),"$(OPENUG2_DATA)") ./build/rain_map_test
.PHONY: rain-map-test
tests: rain-map-test

rain-weather-test: tools/rain_weather_test.c $(RAIN_WEATHER_HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/rain_weather_test.c -o build/rain_weather_test -lm
	OPENUG2_DATA=$(if $(wildcard $(OPENUG2_DATA)/TRACKS/L4RA.BUN),"$(OPENUG2_DATA)") ./build/rain_weather_test
.PHONY: rain-weather-test
tests: rain-weather-test

city-ambience-map-test: tools/city_ambience_map_test.c src/city_ambience_map.h $(TRACK_PROPERTY_HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/city_ambience_map_test.c -o build/city_ambience_map_test -lm
	OPENUG2_DATA=$(if $(wildcard $(OPENUG2_DATA)/TRACKS/L4RA.BUN),"$(OPENUG2_DATA)") ./build/city_ambience_map_test
.PHONY: city-ambience-map-test
tests: city-ambience-map-test

city-ambience-catalog-test: src/music_player.c src/music_player.h src/music_trax.c src/music_trax.h src/fe_trace.c src/fe_trace.h
city-ambience-catalog-test: tools/city_ambience_catalog_test.c src/city_ambience_catalog.h src/city_ambience_map.h $(TRACK_PROPERTY_HDRS) src/pe_image.h src/music_index.h src/music.h src/music.c third_party/minimp3/minimp3.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/city_ambience_catalog_test.c src/music.c src/music_player.c src/music_trax.c src/fe_trace.c -o build/city_ambience_catalog_test -lm
	./build/city_ambience_catalog_test $(if $(and $(OPENUG2_NIS_EXE),$(OPENUG2_DATA)),"$(OPENUG2_DATA)" "$(OPENUG2_NIS_EXE)")
.PHONY: city-ambience-catalog-test
tests: city-ambience-catalog-test

CITY_MIX_HDRS = src/city_ambience_mix.h src/wind_mix.h src/mix_math.h src/mix_levels.h src/opponent_sound.h
city-ambience-mix-test: tools/city_ambience_mix_test.c $(CITY_MIX_HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/city_ambience_mix_test.c -o build/city_ambience_mix_test -lm
	OPENUG2_DATA=$(if $(wildcard $(OPENUG2_DATA)/SOUND/MIXMAPS/MAPOUTPUT.mxb),"$(OPENUG2_DATA)") ./build/city_ambience_mix_test
.PHONY: city-ambience-mix-test
tests: city-ambience-mix-test

city-ambience-control-test: tools/city_ambience_control_test.c src/city_ambience_control.h $(CITY_MIX_HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/city_ambience_control_test.c -o build/city_ambience_control_test -lm
	OPENUG2_DATA=$(if $(wildcard $(OPENUG2_DATA)/SOUND/MIXMAPS/MAPOUTPUT.mxb),"$(OPENUG2_DATA)") ./build/city_ambience_control_test
.PHONY: city-ambience-control-test
tests: city-ambience-control-test

city-ambience-host-test: tools/city_ambience_host_test.c $(CITY_HOST_HDRS) $(CITY_MIX_HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/city_ambience_host_test.c -o build/city_ambience_host_test -lm
	./build/city_ambience_host_test
.PHONY: city-ambience-host-test
tests: city-ambience-host-test

pass-bank-test: tools/pass_bank_test.c src/pass_bank.h $(SFX_SELECTOR_HDRS) src/sfx_bank.c src/sfx_play.c src/sfx_play.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/pass_bank_test.c src/sfx_bank.c src/sfx_play.c -o build/pass_bank_test -lm
	OPENUG2_DATA=$(if $(wildcard $(OPENUG2_DATA)/SOUND/IG_GLOBAL/MB_Stitch_Whoosh.abk),"$(OPENUG2_DATA)") ./build/pass_bank_test
.PHONY: pass-bank-test
tests: pass-bank-test

stitch-events-test: tools/stitch_events_test.c $(STITCH_EVENT_HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/stitch_events_test.c -o build/stitch_events_test -lm
	OPENUG2_DATA=$(if $(wildcard $(OPENUG2_DATA)/GLOBAL/InGameCommon.bun),"$(OPENUG2_DATA)") ./build/stitch_events_test
.PHONY: stitch-events-test
tests: stitch-events-test

pass-mix-test: tools/pass_mix_test.c src/pass_mix.h $(TRAFFIC_MIX_HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/pass_mix_test.c -o build/pass_mix_test -lm
	OPENUG2_DATA=$(if $(wildcard $(OPENUG2_DATA)/SOUND/MIXMAPS/MAPOUTPUT.mxb),"$(OPENUG2_DATA)") ./build/pass_mix_test
.PHONY: pass-mix-test
tests: pass-mix-test

horn-bank-test: tools/horn_bank_test.c src/horn_bank.h $(SFX_SELECTOR_HDRS) src/sfx_bank.c src/sfx_play.c src/sfx_play.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/horn_bank_test.c src/sfx_bank.c src/sfx_play.c -o build/horn_bank_test -lm
	OPENUG2_DATA=$(if $(wildcard $(OPENUG2_DATA)/SOUND/IG_GLOBAL/ENV_COMMON_MB.abk),"$(OPENUG2_DATA)") ./build/horn_bank_test
.PHONY: horn-bank-test
tests: horn-bank-test

horn-envelope-test: tools/horn_envelope_test.c src/horn_envelope.h src/sfx_envelope.h src/sfx_bank.c src/sfx_bank.h src/opponent_sound.h src/traffic_sound.h src/mix_math.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/horn_envelope_test.c src/sfx_bank.c -o build/horn_envelope_test -lm
	OPENUG2_DATA=$(if $(wildcard $(OPENUG2_DATA)/SOUND/IG_GLOBAL/ENV_COMMON_MB.abk),"$(OPENUG2_DATA)") ./build/horn_envelope_test
.PHONY: horn-envelope-test
tests: horn-envelope-test

horn-voice-test: tools/horn_voice_test.c $(HORN_VOICE_HDRS) src/sfx_play.c src/sfx_bank.c
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/horn_voice_test.c src/sfx_play.c src/sfx_bank.c -o build/horn_voice_test -lm
	./build/horn_voice_test
.PHONY: horn-voice-test
tests: horn-voice-test

pass-audio-test: tools/pass_audio_test.c $(PASS_AUDIO_HDRS) src/sfx_play.c src/sfx_bank.c
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/pass_audio_test.c src/sfx_play.c src/sfx_bank.c -o build/pass_audio_test -lm
	OPENUG2_DATA=$(if $(and $(wildcard $(OPENUG2_DATA)/SOUND/IG_GLOBAL/MB_Stitch_Whoosh.abk),$(wildcard $(OPENUG2_DATA)/GLOBAL/InGameCommon.bun)),"$(OPENUG2_DATA)") ./build/pass_audio_test
.PHONY: pass-audio-test
tests: pass-audio-test

horn-audio-test: tools/horn_audio_test.c $(HORN_AUDIO_HDRS) src/sfx_play.c src/sfx_bank.c
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/horn_audio_test.c src/sfx_play.c src/sfx_bank.c -o build/horn_audio_test -lm
	OPENUG2_DATA=$(if $(wildcard $(OPENUG2_DATA)/SOUND/IG_GLOBAL/ENV_COMMON_MB.abk),"$(OPENUG2_DATA)") ./build/horn_audio_test
.PHONY: horn-audio-test
tests: horn-audio-test

traffic-effects-test: tools/traffic_effects_test.c $(TRAFFIC_EFFECTS_HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/traffic_effects_test.c -o build/traffic_effects_test -lm
	./build/traffic_effects_test
.PHONY: traffic-effects-test
tests: traffic-effects-test

pass-host-test: tools/pass_host_test.c $(GAME_AUDIO_HDRS) \
                src/audio.c src/audio.h src/sfx_game.c src/sfx_game.h src/sfx_play.c src/sfx_bank.c src/echo.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/pass_host_test.c src/sfx_play.c src/sfx_bank.c src/sfx_fe.c src/speech.c src/bigf.c src/mtalk.c -o build/pass_host_test $(SDL_LIBS) -lm
	SDL_AUDIODRIVER=dummy OPENUG2_NO_ECHO=1 OPENUG2_DATA=$(if $(and $(wildcard $(OPENUG2_DATA)/SOUND/IG_GLOBAL/MB_Stitch_Whoosh.abk),$(wildcard $(OPENUG2_DATA)/GLOBAL/InGameCommon.bun),$(WIND_TEST_DATA)),"$(OPENUG2_DATA)") ./build/pass_host_test
.PHONY: pass-host-test
tests: pass-host-test

horn-host-test: tools/horn_host_test.c $(GAME_AUDIO_HDRS) \
                src/audio.c src/audio.h src/sfx_game.c src/sfx_game.h src/sfx_play.c src/sfx_bank.c src/echo.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/horn_host_test.c src/sfx_play.c src/sfx_bank.c src/sfx_fe.c src/speech.c src/bigf.c src/mtalk.c -o build/horn_host_test $(SDL_LIBS) -lm
	SDL_AUDIODRIVER=dummy OPENUG2_NO_ECHO=1 OPENUG2_DATA=$(if $(and $(wildcard $(OPENUG2_DATA)/SOUND/IG_GLOBAL/ENV_COMMON_MB.abk),$(WIND_TEST_DATA)),"$(OPENUG2_DATA)") ./build/horn_host_test
.PHONY: horn-host-test
tests: horn-host-test

hydraulic-host-test: tools/hydraulic_host_test.c $(GAME_AUDIO_HDRS) \
                src/audio.c src/audio.h src/sfx_game.c src/sfx_game.h src/sfx_play.c src/sfx_bank.c src/echo.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/hydraulic_host_test.c src/sfx_play.c src/sfx_bank.c src/sfx_fe.c src/speech.c src/bigf.c src/mtalk.c -o build/hydraulic_host_test $(SDL_LIBS) -lm
	SDL_AUDIODRIVER=dummy OPENUG2_NO_ECHO=1 OPENUG2_DATA=$(if $(and $(wildcard $(OPENUG2_DATA)/SOUND/NOS/Hydraulics_00_MB.abk),$(WIND_TEST_DATA)),"$(OPENUG2_DATA)") ./build/hydraulic_host_test
.PHONY: hydraulic-host-test
tests: hydraulic-host-test

traffic-position-test: tools/traffic_position_test.c $(TRAFFIC_MIX_HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/traffic_position_test.c -o build/traffic_position_test -lm
	./build/traffic_position_test
.PHONY: traffic-position-test
tests: traffic-position-test

horn-mix-test: tools/horn_mix_test.c src/horn_mix.h src/horn_spatial.h $(TRAFFIC_MIX_HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/horn_mix_test.c -o build/horn_mix_test -lm
	OPENUG2_DATA=$(if $(wildcard $(OPENUG2_DATA)/SOUND/MIXMAPS/MAPOUTPUT.mxb),"$(OPENUG2_DATA)") ./build/horn_mix_test
.PHONY: horn-mix-test
tests: horn-mix-test

hydraulic-triggers-test: tools/hydraulic_triggers_test.c src/hydraulic_triggers.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/hydraulic_triggers_test.c -o build/hydraulic_triggers_test
	./build/hydraulic_triggers_test

hydraulic-audio-test: tools/hydraulic_audio_test.c $(HYDRAULIC_AUDIO_HDRS) src/sfx_bank.c src/sfx_play.c
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/hydraulic_audio_test.c src/sfx_play.c src/sfx_bank.c -o build/hydraulic_audio_test -lm
	OPENUG2_DATA=$(if $(wildcard $(OPENUG2_DATA)/SOUND/NOS/Hydraulics_00_MB.abk),"$(OPENUG2_DATA)") ./build/hydraulic_audio_test
.PHONY: hydraulic-triggers-test hydraulic-audio-test
tests: hydraulic-triggers-test hydraulic-audio-test

hydraulic-voice-test: tools/hydraulic_voice_test.c src/hydraulic_voice.h $(HYDRAULIC_BANK_HDRS) src/sfx_bank.c src/sfx_play.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/hydraulic_voice_test.c src/sfx_bank.c -o build/hydraulic_voice_test -lm
	OPENUG2_DATA=$(if $(wildcard $(OPENUG2_DATA)/SOUND/NOS/Hydraulics_00_MB.abk),"$(OPENUG2_DATA)") ./build/hydraulic_voice_test

hydraulic-graph-test: tools/hydraulic_graph_test.c $(HYDRAULIC_GRAPH_HDRS) src/sfx_bank.c
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/hydraulic_graph_test.c src/sfx_bank.c -o build/hydraulic_graph_test -lm
	OPENUG2_DATA=$(if $(wildcard $(OPENUG2_DATA)/SOUND/NOS/Hydraulics_00_MB.abk),"$(OPENUG2_DATA)") ./build/hydraulic_graph_test
.PHONY: hydraulic-voice-test hydraulic-graph-test
tests: hydraulic-voice-test hydraulic-graph-test

hydraulic-mix-test: tools/hydraulic_mix_test.c src/hydraulic_mix.h $(TRAFFIC_MIX_HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/hydraulic_mix_test.c -o build/hydraulic_mix_test -lm
	OPENUG2_DATA=$(if $(wildcard $(OPENUG2_DATA)/SOUND/MIXMAPS/MAPOUTPUT.mxb),"$(OPENUG2_DATA)") ./build/hydraulic_mix_test
.PHONY: hydraulic-mix-test
tests: hydraulic-mix-test

hydraulic-bank-test: tools/hydraulic_bank_test.c $(HYDRAULIC_BANK_HDRS) src/sfx_bank.c src/sfx_play.c src/sfx_play.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/hydraulic_bank_test.c src/sfx_play.c src/sfx_bank.c -o build/hydraulic_bank_test -lm
	OPENUG2_DATA=$(if $(wildcard $(OPENUG2_DATA)/SOUND/NOS/Hydraulics_00_MB.abk),"$(OPENUG2_DATA)") ./build/hydraulic_bank_test
.PHONY: hydraulic-bank-test
tests: hydraulic-bank-test

rain-bank-test: tools/rain_bank_test.c $(RAIN_BANK_HDRS) src/sfx_bank.c src/sfx_play.c src/sfx_play.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/rain_bank_test.c src/sfx_play.c src/sfx_bank.c -o build/rain_bank_test -lm
	OPENUG2_DATA=$(if $(wildcard $(OPENUG2_DATA)/SOUND/IG_GLOBAL/FX_Rain_MB.abk),"$(OPENUG2_DATA)") ./build/rain_bank_test
.PHONY: rain-bank-test
tests: rain-bank-test

rain-voice-test: tools/rain_voice_test.c src/rain_voice.h $(RAIN_BANK_HDRS) src/sfx_bank.c
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/rain_voice_test.c src/sfx_bank.c -o build/rain_voice_test -lm
	OPENUG2_DATA=$(if $(wildcard $(OPENUG2_DATA)/SOUND/IG_GLOBAL/FX_Rain_MB.abk),"$(OPENUG2_DATA)") ./build/rain_voice_test

rain-graph-test: tools/rain_graph_test.c $(RAIN_GRAPH_HDRS) src/sfx_bank.c
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/rain_graph_test.c src/sfx_bank.c -o build/rain_graph_test -lm
	OPENUG2_DATA=$(if $(wildcard $(OPENUG2_DATA)/SOUND/IG_GLOBAL/FX_Rain_MB.abk),"$(OPENUG2_DATA)") ./build/rain_graph_test
.PHONY: rain-voice-test rain-graph-test
tests: rain-voice-test rain-graph-test

rain-audio-test: tools/rain_audio_test.c $(RAIN_AUDIO_HDRS) src/sfx_bank.c src/sfx_play.c
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/rain_audio_test.c src/sfx_bank.c src/sfx_play.c -o build/rain_audio_test -lm
	OPENUG2_DATA=$(if $(wildcard $(OPENUG2_DATA)/SOUND/IG_GLOBAL/FX_Rain_MB.abk),"$(OPENUG2_DATA)") ./build/rain_audio_test
.PHONY: rain-audio-test
tests: rain-audio-test

rain-host-test: tools/rain_host_test.c $(RAIN_HOST_HDRS) src/sfx_bank.c src/sfx_play.c
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/rain_host_test.c src/sfx_bank.c src/sfx_play.c -o build/rain_host_test -lm
	OPENUG2_DATA=$(if $(and $(wildcard $(OPENUG2_DATA)/SOUND/IG_GLOBAL/FX_Rain_MB.abk),$(wildcard $(OPENUG2_DATA)/SOUND/MIXMAPS/MAPOUTPUT.mxb)),"$(OPENUG2_DATA)") ./build/rain_host_test
.PHONY: rain-host-test
tests: rain-host-test

rain-game-test: tools/rain_game_test.c $(GAME_AUDIO_HDRS) \
                src/audio.c src/audio.h src/sfx_game.c src/sfx_game.h src/sfx_play.c src/sfx_bank.c src/echo.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/rain_game_test.c src/sfx_play.c src/sfx_bank.c src/sfx_fe.c src/speech.c src/bigf.c src/mtalk.c -o build/rain_game_test $(SDL_LIBS) -lm
	SDL_AUDIODRIVER=dummy OPENUG2_NO_ECHO=1 OPENUG2_DATA=$(if $(and $(wildcard $(OPENUG2_DATA)/SOUND/IG_GLOBAL/FX_Rain_MB.abk),$(WIND_TEST_DATA)),"$(OPENUG2_DATA)") ./build/rain_game_test
.PHONY: rain-game-test
tests: rain-game-test

rain-mix-test: tools/rain_mix_test.c $(RAIN_MIX_HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/rain_mix_test.c -o build/rain_mix_test -lm
	OPENUG2_DATA=$(if $(wildcard $(OPENUG2_DATA)/SOUND/MIXMAPS/MAPOUTPUT.mxb),"$(OPENUG2_DATA)") ./build/rain_mix_test
.PHONY: rain-mix-test
tests: rain-mix-test

pass-control-test: tools/pass_control_test.c $(PASS_CONTROL_HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/pass_control_test.c -o build/pass_control_test -lm
	./build/pass_control_test
.PHONY: pass-control-test
tests: pass-control-test

horn-control-test: tools/horn_control_test.c src/horn_control.h src/traffic_listener.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/horn_control_test.c -o build/horn_control_test -lm
	./build/horn_control_test
.PHONY: horn-control-test
tests: horn-control-test

horn-wind-test: tools/horn_wind_test.c src/horn_wind.h src/horn_mix.h src/traffic_sound.h $(TRAFFIC_MIX_HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/horn_wind_test.c -o build/horn_wind_test -lm
	./build/horn_wind_test
.PHONY: horn-wind-test
tests: horn-wind-test

# Car -> native engine recording map: file/RPM checks, fallbacks and callback renders.
ENGINE_MAP_TEST_AUDIO := $(SFX_FE_TEST_SRC) src/speech.c src/bigf.c src/mtalk.c
engine-map-test: tools/engine_map_test.c src/audio.c src/audio.h src/sfx_game.c $(ENGINE_MAP_TEST_AUDIO)
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/engine_map_test.c $(ENGINE_MAP_TEST_AUDIO) -o build/engine_map_test $(SDL_LIBS) -lm
.PHONY: engine-map-test
.PHONY: fe-paint-test
fe-paint-test: tools/fe_paint_test.c $(SCREENS_TEST_SRC) $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/fe_paint_test.c $(SCREENS_TEST_SRC) -o build/fe_paint_test $(SDL_LIBS) $(GL_LIBS) $(UGUI_IMAGE_LIBS) $(SETTINGS_LIBS) -lm
	./build/fe_paint_test
.PHONY: fe-vinyl-test
fe-vinyl-test: tools/fe_vinyl_test.c $(SCREENS_TEST_SRC) $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/fe_vinyl_test.c $(SCREENS_TEST_SRC) -o build/fe_vinyl_test $(SDL_LIBS) $(GL_LIBS) $(UGUI_IMAGE_LIBS) $(SETTINGS_LIBS) -lm
	./build/fe_vinyl_test

# Retail post-race family render/flow check. Output is supplied by the caller.
postrace-check: tools/postrace_check.c $(SCREENS_TEST_SRC) $(HDRS)
	@mkdir -p build/postrace
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/postrace_check.c $(SCREENS_TEST_SRC) -o build/postrace_check $(SDL_LIBS) $(GL_LIBS) $(UGUI_IMAGE_LIBS) $(SETTINGS_LIBS) -lm
	SDL_VIDEODRIVER=offscreen ./build/postrace_check "$(OPENUG2_DATA)" "$(or $(POSTRACE_SHOTS),build/postrace)"

postrace-stats-test: tools/postrace_stats_test.c src/postrace_stats.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/postrace_stats_test.c -o build/postrace_stats_test -lm
	./build/postrace_stats_test

postrace-lap-test: tools/postrace_lap_test.c src/postrace_stats.h $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -ffunction-sections -fdata-sections -Isrc tools/postrace_lap_test.c src/world.c -Wl,--gc-sections -o build/postrace_lap_test -lm
	./build/postrace_lap_test

fe-status-host-check: fe-status-check
fe-magazine-host-check: fe-magazine-check
.PHONY: fe-status-host-check fe-magazine-host-check
.PHONY: fe-sponsor-test
fe-sponsor-test: tools/fe_sponsor_test.c $(SCREENS_TEST_SRC) $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/fe_sponsor_test.c $(SCREENS_TEST_SRC) -o build/fe_sponsor_test $(SDL_LIBS) $(GL_LIBS) $(UGUI_IMAGE_LIBS) $(SETTINGS_LIBS) -lm
	./build/fe_sponsor_test

.PHONY: fe-sponsor-dialog-test
fe-sponsor-dialog-test: tools/fe_sponsor_dialog_test.c $(SCREENS_TEST_SRC) $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/fe_sponsor_dialog_test.c $(SCREENS_TEST_SRC) -o build/fe_sponsor_dialog_test $(SDL_LIBS) $(GL_LIBS) $(UGUI_IMAGE_LIBS) $(SETTINGS_LIBS) -lm
	./build/fe_sponsor_dialog_test

# Task AT screenshot tool (manual evidence, not a gate): retail-art renders of the sponsor
# choice/reward pages and the profile-delete dialog into $(AT_SHOT_DIR) (must pre-exist).
.PHONY: fe-at-shots
fe-at-shots: tools/fe_at_shots.c $(SCREENS_TEST_SRC) $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/fe_at_shots.c $(SCREENS_TEST_SRC) -o build/fe_at_shots $(SDL_LIBS) $(GL_LIBS) $(UGUI_IMAGE_LIBS) $(SETTINGS_LIBS) -lm
	SDL_VIDEODRIVER=offscreen ./build/fe_at_shots "$(OPENUG2_DATA)" "$(AT_SHOT_DIR)"

# Task AT2 diagnostic probe (manual evidence, not a gate): brand-icon bind state per frame.
# It includes src/fe_menu.c directly (private struct access), so that TU is not linked twice.
PROBE_SRC = $(filter-out src/fe_menu.c,$(SCREENS_TEST_SRC))
.PHONY: at-logo-probe
at-logo-probe: tools/at_logo_probe.c $(PROBE_SRC) $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/at_logo_probe.c $(PROBE_SRC) -o build/at_logo_probe $(SDL_LIBS) $(GL_LIBS) $(UGUI_IMAGE_LIBS) $(SETTINGS_LIBS) -lm
	SDL_VIDEODRIVER=offscreen ./build/at_logo_probe "$(OPENUG2_DATA)" "$(or $(AT_PROBE_DIR),build/at-probe)" "$(or $(AT_PROBE_MODE),0)"

# Task AT2 item-3 probe (manual evidence, not a gate): reward-page "3 Circuit Races"
# row geometry through the real page-2 path. Includes src/fe_menu.c like at-logo-probe.
.PHONY: at-row-probe
at-row-probe: tools/at_row_probe.c $(PROBE_SRC) $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/at_row_probe.c $(PROBE_SRC) -o build/at_row_probe $(SDL_LIBS) $(GL_LIBS) $(UGUI_IMAGE_LIBS) $(SETTINGS_LIBS) -lm
	SDL_VIDEODRIVER=offscreen ./build/at_row_probe "$(OPENUG2_DATA)" "$(or $(AT_PROBE_DIR),build/at-probe)"

.PHONY: sponsor-check
sponsor-check: tools/sponsor_check.c src/career_host.c src/preset_car.c $(CAREER_CORE) $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/sponsor_check.c src/career_host.c src/preset_car.c $(CAREER_CORE) -o build/sponsor_check -lm
	./build/sponsor_check "$(OPENUG2_DATA)"

.PHONY: sponsor-render-check
sponsor-render-check: tools/sponsor_render_check.c $(SCREENS_TEST_SRC) $(HDRS)
	@mkdir -p build "$(or $(SPONSOR_SHOTS),build/scratch/sponsors)"
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/sponsor_render_check.c $(SCREENS_TEST_SRC) -o build/sponsor_render_check $(SDL_LIBS) $(GL_LIBS) $(UGUI_IMAGE_LIBS) $(SETTINGS_LIBS) -lm
	SDL_VIDEODRIVER=offscreen ./build/sponsor_render_check "$(OPENUG2_DATA)" "$(or $(SPONSOR_SHOTS),build/scratch/sponsors)"

gps-graph-test: tools/gps_graph_test.c src/gps_graph.c src/gps_graph.h src/career_roads.h src/ai.c src/ai.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -ffunction-sections -fdata-sections -Isrc tools/gps_graph_test.c src/gps_graph.c src/ai.c -Wl,--gc-sections -o build/gps_graph_test -lm
	./build/gps_graph_test

# M8 (task BU): BIG4 audio container reader + structure dump. Not linked into the game.
# See docs/parity/M8-MUSIC-SPEECH.md. Adds targets only; nothing here changes the game build.
bigf-test: tools/bigf_test.c src/bigf.c src/bigf.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/bigf_test.c src/bigf.c -o build/bigf_test
	./build/bigf_test

mtalk-test: tools/mtalk_test.c src/mtalk.c src/mtalk.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/mtalk_test.c src/mtalk.c -o build/mtalk_test
	./build/mtalk_test

# Container structure over a retail BIG4:  make audio-data-dump && ./build/audio_data_dump "$<VIV>" [--wav DIR]
audio-data-dump: tools/audio_data_dump.c src/bigf.c src/bigf.h src/mtalk.c src/mtalk.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/audio_data_dump.c src/bigf.c src/mtalk.c -o build/audio_data_dump -lm

# M8 (task BZ): one speech stream to a 16-bit WAV, or the census that says why not.
#   make speech-wav && ./build/speech_wav "$<sdat.viv>" 0 -o <scratch-dir>
# speech-wav-test runs the tool's own synthetic checks (no game data, writes nothing).
# Adds targets only; nothing here changes the game build.
speech-wav: tools/speech_wav.c src/bigf.c src/bigf.h src/mtalk.c src/mtalk.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/speech_wav.c src/bigf.c src/mtalk.c -o build/speech_wav -lm

speech-wav-test: speech-wav
	./build/speech_wav --selftest

# Task CI: what an airport-flyover NIS bundle actually contains. Read-only, writes nothing.
#   make nis-dump && ./build/nis_dump "$<Scene_CareerNis1_BundleB.bun>"
# nis-dump-test runs the tool's own synthetic checks (no game data, writes nothing).
# Adds targets only; nothing here changes the game build. The binary name follows the
# source (build/nis_dump) as the other tool targets do; the target itself is `nis-dump`.
nis-dump: tools/nis_dump.c src/asset_chunks.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/nis_dump.c -o build/nis_dump -lm

nis-dump-test: nis-dump
	./build/nis_dump --selftest

# speech-test checks src/speech.c end to end: it decodes a stream through the module and compares
# the sample count against the figure tools/speech_wav.c reports for the same stream. Against
# $OPENUG2_DATA it uses retail data; without it the retail half prints that it skipped.
speech-test: tools/speech_test.c src/speech.c src/speech.h src/bigf.c src/mtalk.c src/sfx_play.c src/sfx_bank.c
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/speech_test.c src/speech.c src/bigf.c src/mtalk.c src/sfx_play.c src/sfx_bank.c -o build/speech_test -lm

speech-test-run: speech-test
	@mkdir -p build/scratch
	TMPDIR="$(CURDIR)/build/scratch" ./build/speech_test

.PHONY: blown-engine-test
tests: blown-engine-test
blown-engine-test: tools/blown_engine_test.c src/speech.c src/speech.h src/bigf.c src/mtalk.c src/sfx_play.c src/sfx_bank.c
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror -Isrc tools/blown_engine_test.c src/bigf.c src/mtalk.c src/sfx_play.c src/sfx_bank.c -o build/scratch/blown_engine_test -lm
	./build/scratch/blown_engine_test $(if $(OPENUG2_DATA),"$(OPENUG2_DATA)")

.PHONY: scene-audio-test
tests: scene-audio-test
scene-audio-test: tools/scene_audio_test.c src/audio.c src/audio.h src/sfx_game.c src/sfx_game.h $(SFX_FE_TEST_SRC) src/speech.c src/speech.h src/bigf.c src/mtalk.c $(GAME_AUDIO_HDRS)
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror $(SDL_CFLAGS) -Isrc tools/scene_audio_test.c $(SFX_FE_TEST_SRC) src/speech.c src/bigf.c src/mtalk.c -o build/scratch/scene_audio_test $(SDL_LIBS) -lm
	./build/scratch/scene_audio_test $(if $(wildcard $(OPENUG2_DATA)/SDATA/sdat.viv),"$(OPENUG2_DATA)")

.PHONY: scene-draw-test
tests: scene-draw-test
scene-draw-test: tools/scene_draw_test.c src/scene_draw.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Werror -Isrc tools/scene_draw_test.c -o build/scene_draw_test
	./build/scene_draw_test

.PHONY: thunder-clock-test
tests: thunder-clock-test
thunder-clock-test: tools/thunder_clock_test.c src/thunder_clock.h src/sfx_random.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/thunder_clock_test.c -o build/thunder_clock_test -lm
	./build/thunder_clock_test

.PHONY: thunder-mix-test
tests: thunder-mix-test
thunder-mix-test: tools/thunder_mix_test.c $(SCENE_MIX_HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/thunder_mix_test.c -o build/thunder_mix_test -lm
	OPENUG2_DATA=$(if $(wildcard $(OPENUG2_DATA)/SOUND/MIXMAPS/MAPOUTPUT.mxb),"$(OPENUG2_DATA)") ./build/thunder_mix_test

.PHONY: thunder-clips-test
tests: thunder-clips-test
thunder-clips-test: tools/thunder_clips_test.c src/speech.c src/speech.h src/bigf.c src/mtalk.c src/sfx_play.c src/sfx_bank.c
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror -Isrc tools/thunder_clips_test.c src/bigf.c src/mtalk.c src/sfx_play.c src/sfx_bank.c -o build/scratch/thunder_clips_test -lm
	./build/scratch/thunder_clips_test $(if $(wildcard $(OPENUG2_DATA)/SDATA/sdat.viv),"$(OPENUG2_DATA)")

.PHONY: drift-mix-test
tests: drift-mix-test
drift-mix-test: tools/drift_mix_test.c src/audio.c src/audio.h src/mix_levels.h src/opponent_sound.h src/sfx_game.c src/sfx_game.h src/tyre_sound.h src/sfx_play.c src/sfx_bank.c src/sfx_fe.c src/sfx_fe_curve.h src/speech.c src/speech.h src/bigf.c src/mtalk.c
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror $(SDL_CFLAGS) -Isrc tools/drift_mix_test.c src/sfx_play.c src/sfx_bank.c src/sfx_fe.c src/speech.c src/bigf.c src/mtalk.c -o build/scratch/drift_mix_test $(SDL_LIBS) -lm
	./build/scratch/drift_mix_test $(if $(OPENUG2_DATA),"$(OPENUG2_DATA)")

.PHONY: blown-audio-test
tests: blown-audio-test
blown-audio-test: tools/blown_audio_test.c src/audio.c src/audio.h src/sfx_game.c src/sfx_game.h src/sfx_play.c src/sfx_bank.c src/sfx_fe.c src/sfx_fe_curve.h src/speech.c src/speech.h src/bigf.c src/mtalk.c $(SCENE_FX_HDRS)
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror $(SDL_CFLAGS) -Isrc tools/blown_audio_test.c src/sfx_play.c src/sfx_bank.c src/sfx_fe.c src/speech.c src/bigf.c src/mtalk.c -o build/scratch/blown_audio_test $(SDL_LIBS) -lm
	./build/scratch/blown_audio_test $(if $(OPENUG2_DATA),"$(OPENUG2_DATA)")

# Task CM: re-check every `path:line` citation in docs/parity/UPSTREAM-BUGS.md and
# docs/parity/RETAIL-VERSION.md against the tree, so a stale or wrong citation cannot
# survive a merge. Runs no game and needs no game data. Run it after touching those docs.
parity-cite-audit:
	python3 tools/parity_cite_audit.py

.PHONY: bigf-test mtalk-test audio-data-dump speech-wav speech-wav-test nis-dump nis-dump-test speech-test speech-test-run parity-cite-audit

# Airport flyover camera and its standalone preview.
.PHONY: flyover-test flyover-preview nis-anim-test
nis-anim-test:
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Isrc tools/nis_anim_test.c src/nis_anim.c -o build/scratch/nis_anim_test -lm
	./build/scratch/nis_anim_test "$(OPENUG2_DATA)"
flyover-test:
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/flyover_test.c src/nis_flyover.c -o build/flyover_test -lm
	./build/flyover_test
.PHONY: race-intro-test
race-intro-test: tools/race_intro_test.c src/race_intro.c src/race_intro.h src/race_intro_motion.h src/nis_flyover.c src/nis_anim.c src/nis_char.c src/nis_skel.c src/nis_char.h src/nis_skel.h src/nis_bank.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Isrc tools/race_intro_test.c src/race_intro.c src/nis_flyover.c src/nis_anim.c src/nis_char.c src/nis_skel.c -o build/scratch/race_intro_test -lz -lm
	./build/scratch/race_intro_test "$(OPENUG2_DATA)"
.PHONY: race-intro-variants-test
race-intro-variants-test: tools/race_intro_variants_test.c src/race_intro.c src/race_intro.h src/nis_flyover.c src/nis_anim.c src/career_data.c src/nis_char.c src/nis_skel.c src/nis_char.h src/nis_skel.h src/nis_bank.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Isrc tools/race_intro_variants_test.c src/race_intro.c src/nis_flyover.c src/nis_anim.c src/nis_char.c src/nis_skel.c src/career_data.c -o build/scratch/race_intro_variants_test -lz -lm
	./build/scratch/race_intro_variants_test "$(OPENUG2_DATA)"
flyover-preview:
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/flyover_preview.c src/nis_flyover.c -o build/flyover_preview -lm

car-lighting-test: tools/car_lighting_test.c src/car_lighting.c src/car_lighting.h src/nfsu2.h src/career_data.c
	mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/car_lighting_test.c src/car_lighting.c src/career_data.c -o build/car_lighting_test -lz -lm
	@./build/car_lighting_test; status=$$?; if [ $$status -ne 77 ]; then exit $$status; fi

car-rating-test: tools/car_rating_test.c src/car_rating.c src/car_rating.h
	mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/car_rating_test.c src/car_rating.c -o build/car_rating_test -lm
	./build/car_rating_test "$(OPENUG2_DATA)"

.PHONY: nis-char-test
NIS_CHAR_SRC := src/nis_char.c src/nis_skel.c src/nis_anim.c
nis-char-test: tools/nis_char_test.c $(NIS_CHAR_SRC) src/nis_char.h src/nis_skel.h src/nis_bank.h src/nfsu2.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/nis_char_test.c $(NIS_CHAR_SRC) -o build/nis_char_test -lm -lz
	@# Some 39-bit AArch64 kernels cannot map ASan's fixed allocator range.
	@san=address,undefined; \
	printf '%s\n' 'int main(void) { return 0; }' | $(CC) -x c - -fsanitize=$$san -o build/nis_asan_probe && \
	./build/nis_asan_probe 2>/dev/null || san=undefined; \
	$(CC) -O1 -g -std=c99 -Wall -Wextra -Wno-unused-function -D_DEFAULT_SOURCE -fsanitize=$$san -fno-sanitize-recover=undefined \
	    -Isrc tools/nis_char_test.c $(NIS_CHAR_SRC) -o build/nis_char_test_san -lm -lz
	./build/nis_char_test_san $(OPENUG2_DATA)
	./build/nis_char_test $(OPENUG2_DATA)
tests: nis-char-test

.PHONY: nis-render-check
NIS_RENDER_SRC := src/nis_render.c $(NIS_CHAR_SRC) src/nis_flyover.c src/car_lighting.c src/render.c src/render_params.c src/rhi_gl_state.c src/rhi_gl.c src/tex_override.c
NIS_RENDER_OUT ?= build/nis_render_check.png
nis-render-check: tools/nis_render_check.c $(NIS_RENDER_SRC) $(HDRS) src/generated_world_debug_shaders.h src/generated_shaders.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -ffunction-sections -fdata-sections -Isrc tools/nis_render_check.c $(NIS_RENDER_SRC) -Wl,--gc-sections -o build/nis_render_check $(SDL_LIBS) $(GL_LIBS) $(UGUI_IMAGE_LIBS) -lz -lm
	SDL_VIDEODRIVER=offscreen ./build/nis_render_check "$(OPENUG2_DATA)" "$(NIS_RENDER_OUT)"

.PHONY: shop-door-binding-test shop-door-assets-test
shop-door-binding-test: tools/shop_door_binding_test.c $(SHOP_DOOR_SRC) src/shop_door.h src/door_anim.h src/career_data.h src/nfsu2.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Isrc tools/shop_door_binding_test.c $(SHOP_DOOR_SRC) -o build/scratch/shop_door_binding_test -lm
	build/scratch/shop_door_binding_test
tests: shop-door-binding-test

shop-door-assets-test: tools/shop_door_assets_test.c src/career_data.c src/world.c $(SHOP_DOOR_SRC) $(HDRS)
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -ffunction-sections -fdata-sections -Isrc tools/shop_door_assets_test.c src/career_data.c src/world.c src/resource.c src/world_instance.c $(SHOP_DOOR_SRC) src/render.c src/render_params.c src/rhi_gl_state.c src/rhi_gl.c src/tex_override.c src/physics.c src/race_rules.c -Wl,--gc-sections -o build/scratch/shop_door_assets_test $(SDL_LIBS) $(GL_LIBS) -lz -lm
	build/scratch/shop_door_assets_test "$(OPENUG2_DATA)"

.PHONY: door-anim-test
door-anim-test: tools/door_anim_test.c src/door_anim.c src/door_anim.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/door_anim_test.c src/door_anim.c -o build/door_anim_test -lm
	./build/door_anim_test

# The core suite used by the M1 gate.
.PHONY: car-lamp-socket-test
car-lamp-socket-test: tools/car_lamp_socket_test.c src/fe_showroom_car.h src/nfsu2.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/car_lamp_socket_test.c -o build/car_lamp_socket_test -lm
	./build/car_lamp_socket_test

.PHONY: tests
tests: fe-boot-prompt-test fe-menu-session-test

tests: fe-sponsor-test fe-shoproom-test fe-showroom-camera-test car-lamp-socket-test lamp-flare-math-test nis-anim-test flyover-test car-lighting-test car-rating-test hud-race-test race-notices-test hud-minimap-test hud-host-map-test gps-marker-test \
       career-test career-data-test race-drag-rules-test race-drift-rules-test garage-test fe-garage-test fe-lot-test postrace-test \
       fe-track-test fe-screens-check race-series-rules-test race-options-test race-rewards-test drag-physics-test controls-test \
       fe-screen-test game-flow-test input-script-test touch-controls-test settings-test race-intro-test

tune-range-test: tools/tune_range_test.c src/tune_range.c src/tune_range.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -o build/scratch/tune_range_test tools/tune_range_test.c src/tune_range.c -lm
	build/scratch/tune_range_test
.PHONY: tune-range-test
tests: tune-range-test

# DATA points at the installed game directory.
ifeq ($(origin DATA),file)
screen-tint-test: DATA = $(or $(OPENUG2_DATA),.)
endif
screen-tint-test: tools/screen_tint_test.c src/screen_tint.c src/screen_tint.h src/asset_chunks.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Isrc tools/screen_tint_test.c src/screen_tint.c -o build/scratch/screen_tint_test -lm
	build/scratch/screen_tint_test '$(DATA)/TRACKS/L4RA.BUN'

.PHONY: sky-morph-test
sky-morph-test: tools/sky_morph_test.c src/sky_morph.h src/nfsu2.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Isrc tools/sky_morph_test.c -o build/scratch/sky_morph_test -lm
	build/scratch/sky_morph_test

loan-parts-check: tools/loan_parts_check.c src/preset_car.c
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/loan_parts_check.c src/preset_car.c -o build/loan_parts_check -lm -lz
	@if [ -z "$$OPENUG2_DATA" ]; then echo "SKIP: OPENUG2_DATA not set"; exit 77; fi; ./build/loan_parts_check "$$OPENUG2_DATA"
.PHONY: loan-parts-check

.PHONY: track-fog-test
track-fog-test: tools/track_fog_test.c src/screen_tint.c src/screen_tint.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Isrc tools/track_fog_test.c src/screen_tint.c -o build/scratch/track_fog_test -lm
	build/scratch/track_fog_test

.PHONY: sky-start-test
sky-start-test: tools/sky_start_test.c src/sky_morph.h src/nfsu2.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Isrc tools/sky_start_test.c -o build/scratch/sky_start_test -lm
	build/scratch/sky_start_test

.PHONY: headlight-projector-test
headlight-projector-test: tools/headlight_projector_test.c src/render.c src/render_params.c src/rhi_gl_state.c src/rhi_gl.c src/tex_override.c src/render.h src/generated_shaders.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/headlight_projector_test.c src/render.c src/render_params.c src/rhi_gl_state.c src/rhi_gl.c src/tex_override.c -o build/scratch/headlight_projector_test $(SDL_LIBS) $(GL_LIBS) -lz -lm
	build/scratch/headlight_projector_test

.PHONY: fe-dyno-math-test
fe-dyno-math-test: tools/fe_dyno_math_test.c src/fe_dyno_math.c src/fe_dyno_math.h src/tune_curve_fit.h
	$(CC) $(CFLAGS) tools/fe_dyno_math_test.c src/fe_dyno_math.c -o build/fe_dyno_math_test -lm
	./build/fe_dyno_math_test

save-tuning-physics-test: tools/save_tuning_physics_test.c src/career.c src/career_data.c src/settings.c $(DRIVE_TEST_SRC)
	@mkdir -p build
	$(CC) $(CFLAGS) -ffunction-sections -fdata-sections -Isrc $^ -Wl,--gc-sections -o build/save_tuning_physics_test -lm
	./build/save_tuning_physics_test
.PHONY: save-tuning-physics-test
tests: save-tuning-physics-test
build/vk_target_features_test$(EXEEXT): tools/vk_target_features_test.c src/render_target.c src/post_chain.c src/render.c src/render_params.c src/rear_mirror.c src/rhi_vk.c src/generated_shaders_vk.h
	@mkdir -p build
	$(CC) $(VK_CFLAGS) -Wno-unused-function -ffunction-sections -fdata-sections tools/vk_target_features_test.c src/render_target.c src/post_chain.c src/render.c src/render_params.c src/rear_mirror.c src/rhi_vk.c -Wl,--gc-sections -o $@ $(VK_LIBS) -lz -lm

.PHONY: vk-target-features-test
vk-target-features-test: build/vk_target_features_test$(EXEEXT)
	$(VK_RUN_ENV) ./build/vk_target_features_test$(EXEEXT)

.PHONY: lamp-flare-math-test
lamp-flare-math-test: tools/lamp_flare_math_test.c src/lamp_flare_math.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Isrc tools/lamp_flare_math_test.c -o build/scratch/lamp_flare_math_test -lm
	build/scratch/lamp_flare_math_test

.PHONY: data-path-test
data-path-test: tools/data_path_test.c src/data_path.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/data_path_test.c -o build/data_path_test
	./build/data_path_test

tests: data-path-test

build/ugui_rhi_test: tools/ugui_rhi_test.c src/ugui/ugui_rhi.c $(UGUI_SRC) src/rhi_vk.c src/generated_shaders_vk.h
	@mkdir -p build
	$(CC) $(VK_CFLAGS) $(UGUI_FLAGS) $< src/ugui/ugui_rhi.c $(UGUI_SRC) src/rhi_vk.c -o $@ $(VK_LIBS) $(UGUI_IMAGE_LIBS) -lz -lm

ugui-rhi-test: build/ugui_rhi_test
	@$(VK_RUN_ENV) ./build/ugui_rhi_test; status=$$?; if [ $$status -ne 77 ]; then exit $$status; fi
.PHONY: ugui-rhi-test

# Fixed retail menu capture, built once per backend for image comparisons.
build/vk_gl_menu_gl: tools/vk_gl_menu_capture.c $(SCREENS_TEST_SRC) $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc $< $(SCREENS_TEST_SRC) -o $@ $(SDL_LIBS) $(GL_LIBS) $(UGUI_IMAGE_LIBS) $(SETTINGS_LIBS) -lm

build/vk_gl_menu_vk: tools/vk_gl_menu_capture.c $(SCREENS_TEST_SRC) $(HDRS) src/generated_shaders_vk.h
	@mkdir -p build
	$(CC) $(VK_GAME_CFLAGS) $< $(filter-out src/ugui/ugui_gl.c src/rhi_gl.c src/rhi_gl_state.c,$(SCREENS_TEST_SRC)) src/ugui/ugui_rhi.c src/rhi_vk.c -o $@ $(VK_GAME_LIBS)

# Backend comparison of the weather fixture's road and wall.
build/vk_gl_scene_gl: tools/vk_gl_scene_capture.c src/render_target.c src/post_chain.c src/render.c src/render_params.c src/tex_override.c src/fe_showroom.c src/car_aux_paint.c src/car_lighting.c src/nis_anim.c src/career_data.c src/rhi_gl.c src/rhi_gl_state.c $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc $< src/render_target.c src/post_chain.c src/render.c src/render_params.c src/tex_override.c src/fe_showroom.c src/car_aux_paint.c src/car_lighting.c src/nis_anim.c src/career_data.c src/rhi_gl.c src/rhi_gl_state.c -o $@ $(SDL_LIBS) $(GL_LIBS) $(UGUI_IMAGE_LIBS) -lz -lm

build/vk_gl_scene_vk: tools/vk_gl_scene_capture.c src/render_target.c src/post_chain.c src/render.c src/render_params.c src/tex_override.c src/fe_showroom.c src/car_aux_paint.c src/car_lighting.c src/nis_anim.c src/career_data.c src/rhi_vk.c $(HDRS) src/generated_shaders_vk.h
	@mkdir -p build
	$(CC) $(VK_CFLAGS) -Wno-unused-function $< src/render_target.c src/post_chain.c src/render.c src/render_params.c src/tex_override.c src/fe_showroom.c src/car_aux_paint.c src/car_lighting.c src/nis_anim.c src/career_data.c src/rhi_vk.c -o $@ $(VK_LIBS) $(UGUI_IMAGE_LIBS) -lz -lm

build/debugui_rhi_test: tools/debugui_rhi_test.c src/debugui_rhi.c src/debugui_rhi.h src/rhi_vk.c src/rhi.h src/generated_shaders_vk.h
	@mkdir -p build
	$(CC) $(VK_CFLAGS) tools/debugui_rhi_test.c src/debugui_rhi.c src/rhi_vk.c -o $@ $(VK_LIBS)
.PHONY: debugui-rhi-test
debugui-rhi-test: build/debugui_rhi_test
	$(VK_RUN_ENV) ./build/debugui_rhi_test
.PHONY: car-lamp-flares-test
car-lamp-flares-test: tools/car_lamp_flares_test.c src/car_lamp_flares.h src/lamp_flare_math.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Isrc tools/car_lamp_flares_test.c -o build/scratch/car_lamp_flares_test -lm
	build/scratch/car_lamp_flares_test

tests: car-lamp-flares-test

.PHONY: street-flare-math-test
street-flare-math-test: tools/street_flare_math_test.c src/street_flare_math.h src/lamp_flare_math.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Isrc tools/street_flare_math_test.c -o build/scratch/street_flare_math_test -lm
	build/scratch/street_flare_math_test

tests: street-flare-math-test

.PHONY: street-flares-test
street-flares-test: tools/street_flares_test.c src/street_flares.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Isrc tools/street_flares_test.c -o build/scratch/street_flares_test -lm
	build/scratch/street_flares_test; rc=$$?; [ $$rc -eq 77 ] && echo "street-flares-test: SKIP (no data)" || exit $$rc

tests: street-flares-test

.PHONY: music-test music-open-test
music-open-test: tools/music_open_test.c src/music.c src/music.h src/music_index.h third_party/minimp3/minimp3.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Isrc tools/music_open_test.c src/music.c -o build/scratch/music_open_test -lm
	build/scratch/music_open_test
tests: music-open-test

music-test: tools/music_test.c src/music.c src/music.h src/music_index.h third_party/minimp3/minimp3.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Isrc tools/music_test.c src/music.c -o build/scratch/music_test -lm
	build/scratch/music_test "$${OPENUG2_DATA:-$$HOME/nfsu2}"

tests: music-test

.PHONY: music-chyron-test
music-chyron-test: tools/music_chyron_test.c src/music_chyron.c src/music_chyron.h $(UGUI_SRC)
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) $(UGUI_FLAGS) -Isrc tools/music_chyron_test.c src/music_chyron.c $(UGUI_SRC) -o build/scratch/music_chyron_test $(UGUI_IMAGE_LIBS) -lm
	build/scratch/music_chyron_test "$${OPENUG2_DATA:-$$HOME/nfsu2}"
tests: music-chyron-test

.PHONY: music-trax-test
music-trax-test: tools/music_trax_test.c src/music_trax.c src/music_trax.h src/settings.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Isrc tools/music_trax_test.c src/music_trax.c -o build/scratch/music_trax_test
	build/scratch/music_trax_test

tests: music-trax-test

.PHONY: music-player-test
music-player-test music-city-test: src/city_ambience_catalog.h src/pe_image.h src/music_index.h
music-player-test: tools/music_player_test.c src/music_player.c src/music_trax.c src/fe_trace.c src/fe_trace.h src/music_player.h src/music_mode.h src/game_flow.h src/music_trax.h src/music.h src/settings.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Isrc tools/music_player_test.c src/music_player.c src/music_trax.c src/fe_trace.c -o build/scratch/music_player_test
	build/scratch/music_player_test

tests: music-player-test

.PHONY: music-city-test
music-city-test: tools/music_city_test.c src/music_player.c src/music_trax.c src/fe_trace.c src/fe_trace.h src/music_player.h src/music_mode.h src/music_trax.h src/music.h src/settings.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Isrc tools/music_city_test.c src/music_trax.c src/fe_trace.c -o build/scratch/music_city_test -lm
	build/scratch/music_city_test

tests: music-city-test

.PHONY: movie-pcm-test
movie-pcm-test: tools/movie_pcm_test.c src/movie_pcm.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Isrc tools/movie_pcm_test.c -o build/scratch/movie_pcm_test
	build/scratch/movie_pcm_test
tests: movie-pcm-test

tests: fe-dyno-math-test

.PHONY: road-reflection-plane-test
road-reflection-plane-test: tools/road_reflection_plane_test.c src/road_reflection_plane.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Isrc tools/road_reflection_plane_test.c -o build/scratch/road_reflection_plane_test -lm
	./build/scratch/road_reflection_plane_test

.PHONY: scenery-cull-test
tests: scenery-cull-test
scenery-cull-test: tools/scenery_cull_test.c src/scenery_cull.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/scenery_cull_test.c -o build/scenery_cull_test -lm
	./build/scenery_cull_test

tests: road-reflection-plane-test

.PHONY: boot-sequence-test
boot-sequence-test: tools/boot_sequence_test.c src/boot_sequence.c src/boot_sequence.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/boot_sequence_test.c src/boot_sequence.c -o build/boot_sequence_test
	./build/boot_sequence_test
tests: boot-sequence-test
.PHONY: drift-class-source-test
drift-class-source-test: tools/drift_class_source_test.c src/drive_stage1.c src/car_rating.c src/drivetrain.c src/resistance.c src/tune_range.c $(HDRS)
	mkdir -p build/scratch
	$(CC) $(CFLAGS) -ffunction-sections -fdata-sections -Isrc tools/drift_class_source_test.c src/drive_stage1.c src/car_rating.c src/drivetrain.c src/resistance.c src/tune_range.c -Wl,--gc-sections -lm -o build/scratch/drift_class_source_test
	build/scratch/drift_class_source_test "$(OPENUG2_DATA)"

tests: drift-class-source-test

.PHONY: drift-inputs-test
drift-inputs-test: tools/drift_inputs_test.c src/drift_inputs.c src/drift_inputs.h src/ug2_track_collision.h src/race_rules.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror -Isrc tools/drift_inputs_test.c src/drift_inputs.c -o build/scratch/drift_inputs_test -lm
	build/scratch/drift_inputs_test "$(OPENUG2_DATA)"

.PHONY: drift-traffic-test
drift-traffic-test: tools/drift_traffic_test.c src/ai.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror $(SDL_CFLAGS) -Isrc tools/drift_traffic_test.c -o build/scratch/drift_traffic_test -lm
	build/scratch/drift_traffic_test

tests: drift-inputs-test drift-traffic-test

.PHONY: fe-cover-capture-test
fe-cover-capture-test: tools/fe_cover_capture_test.c src/fe_cover_capture.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Isrc tools/fe_cover_capture_test.c -o build/scratch/fe_cover_capture_test
	build/scratch/fe_cover_capture_test
tests: fe-cover-capture-test
tests: fe-perf-test
.PHONY: drift-route-source-test
drift-route-source-test: tools/drift_route_source_test.c src/drift_route.h src/drift_route_runtime.h src/drift_route_runtime.c src/asset_chunks.h
	mkdir -p build/scratch
	$(CC) $(CFLAGS) -Isrc tools/drift_route_source_test.c src/drift_route_runtime.c -o build/scratch/drift_route_source_test -lm
	build/scratch/drift_route_source_test "$(OPENUG2_DATA)"

race-results-projection-test: tools/race_results_projection_test.c src/race_results_projection.c src/race_results_projection.h src/drift_route_runtime.c src/drift_route_runtime.h src/race_rules.c src/race_rules.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror -Isrc tools/race_results_projection_test.c src/race_results_projection.c src/drift_route_runtime.c src/race_rules.c -lm -o build/scratch/race_results_projection_test
	build/scratch/race_results_projection_test "$(OPENUG2_DATA)/TRACKS" "$(RACE_RESULTS_LOG)"
.PHONY: race-results-projection-test

.PHONY: fe-cover-setup-test fe-cover-art-test
fe-cover-setup-test: tools/fe_cover_setup_test.c src/fe_cover_setup.h src/fe_cover_fallback.h src/fe_cover_clock.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/fe_cover_setup_test.c -o build/fe_cover_setup_test
	./build/fe_cover_setup_test
fe-cover-art-test: tools/fe_cover_art_test.c src/fe_cover_art.c src/fe_cover_art.h src/fe_cover_setup.h src/fe_cover_fallback.h
	@mkdir -p build
	$(CC) $(CFLAGS) -ffunction-sections -fdata-sections -Isrc tools/fe_cover_art_test.c src/fe_cover_art.c src/ugui/ugui_tex.c src/ugui/ugui_bundle.c src/ugui/ugui_codec.c src/ugui/ugui_scene.c -Wl,--gc-sections -o build/fe_cover_art_test -lm
	./build/fe_cover_art_test
tests: fe-cover-setup-test fe-cover-art-test

.PHONY: fe-crib-save-test fe-mc-locale-test fe-crib-save-view-test fe-crib-save-menu-test
fe-crib-save-test: tools/fe_crib_save_test.c src/fe_crib_save.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/fe_crib_save_test.c -o build/fe_crib_save_test
	./build/fe_crib_save_test
fe-mc-locale-test: tools/fe_mc_locale_test.c src/fe_mc_locale.c src/fe_mc_locale.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/fe_mc_locale_test.c src/fe_mc_locale.c -o build/fe_mc_locale_test
	./build/fe_mc_locale_test
fe-crib-save-view-test: tools/fe_crib_save_view_test.c src/fe_crib_save_view.c src/fe_mc_locale.c src/gui_view.c src/fe_trace.c src/gui_timing.c $(UGUI_SRC) $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) -ffunction-sections -fdata-sections -Isrc tools/fe_crib_save_view_test.c src/fe_crib_save_view.c src/fe_mc_locale.c src/gui_view.c src/fe_trace.c src/gui_timing.c $(UGUI_SRC) -Wl,--gc-sections -o build/fe_crib_save_view_test -lz -lm
	./build/fe_crib_save_view_test
fe-crib-save-menu-test: tools/fe_crib_save_menu_test.c $(SCREENS_TEST_SRC) $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/fe_crib_save_menu_test.c $(SCREENS_TEST_SRC) -o build/fe_crib_save_menu_test $(SDL_LIBS) $(GL_LIBS) $(UGUI_IMAGE_LIBS) $(SETTINGS_LIBS) -lm
	./build/fe_crib_save_menu_test
.PHONY: fe-lan-test
fe-lan-test: build/scratch/fe_lan_test
	./build/scratch/fe_lan_test
.PHONY: fe-lan-test-no-sockets
fe-lan-test-no-sockets: build/scratch/fe_lan_test
	./build/scratch/fe_lan_test --no-sockets
build/scratch/fe_lan_test: tools/fe_lan_test.c tools/lan_timed_fixture.h src/world.c $(SCREENS_TEST_SRC) $(HDRS) src/lan_session.c $(LAN_SESSION_HDR) src/lan_room.h src/lan_cli.h $(LAN_TLS_CONFIG)
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) $(LAN_TLS_FLAGS) -DLAN_TEST $(SDL_CFLAGS) -ffunction-sections -fdata-sections -Isrc tools/fe_lan_test.c $(SCREENS_TEST_SRC) src/world.c src/lan_session.c -Wl,--gc-sections -o build/scratch/fe_lan_test $(SDL_LIBS) $(GL_LIBS) $(UGUI_IMAGE_LIBS) $(SETTINGS_LIBS) $(LAN_TLS_LIBS) -lm
tests: fe-lan-test$(LAN_TEST_SUFFIX)
.PHONY: save-atomic-test
save-atomic-test: tools/save_atomic_test.c src/save_atomic.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/save_atomic_test.c -o build/save_atomic_test
	./build/save_atomic_test
tests: save-atomic-test

.PHONY: fe-save-question-test
fe-save-question-test: tools/fe_save_question_test.c $(SCREENS_TEST_SRC) $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/fe_save_question_test.c $(SCREENS_TEST_SRC) -o build/fe_save_question_test $(SDL_LIBS) $(GL_LIBS) $(UGUI_IMAGE_LIBS) $(SETTINGS_LIBS) -lm
	./build/fe_save_question_test
tests: fe-save-question-test
tests: fe-crib-save-test fe-mc-locale-test fe-crib-save-view-test fe-crib-save-menu-test

.PHONY: fe-cover-store-test
fe-cover-store-test: tools/fe_cover_store_test.c src/fe_cover_store.c src/fe_cover_tex.c src/settings.c src/ugui/ugui_tex.c $(HDRS)
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -ffunction-sections -fdata-sections -Isrc tools/fe_cover_store_test.c src/fe_cover_store.c src/fe_cover_tex.c src/settings.c src/ugui/ugui_tex.c -Wl,--gc-sections -o build/fe_cover_store_test $(SETTINGS_LIBS) -lm
	./build/fe_cover_store_test
tests: fe-cover-store-test

.PHONY: fe-cover-view-test
fe-cover-view-test: tools/fe_cover_view_test.c src/fe_magazine.c src/fe_cover_art.c src/fe_cover_store.c src/fe_cover_tex.c $(STATUS_CHECK_SRC) $(HDRS)
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/fe_cover_view_test.c src/fe_magazine.c src/fe_cover_art.c src/fe_cover_store.c src/fe_cover_tex.c $(STATUS_CHECK_SRC) -o build/fe_cover_view_test $(SDL_LIBS) $(SETTINGS_LIBS) $(UGUI_IMAGE_LIBS) -lz -lm
	./build/fe_cover_view_test
tests: fe-cover-view-test

.PHONY: fe-cover-gate-test
fe-cover-gate-test: tools/fe_cover_gate_test.c src/fe_cover_gate.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/fe_cover_gate_test.c -o build/fe_cover_gate_test
	./build/fe_cover_gate_test
tests: fe-cover-gate-test

fe-dyno-nos-test: tools/fe_dyno_nos_test.c src/fe_dyno_nos.c src/fe_dyno_nos.h
	$(CC) $(CFLAGS) -Isrc tools/fe_dyno_nos_test.c src/fe_dyno_nos.c -o build/fe_dyno_nos_test -lm
	./build/fe_dyno_nos_test
tests: fe-dyno-nos-test

fe-dyno-graph-test: tools/fe_dyno_graph_test.c src/fe_dyno_graph.c src/fe_dyno_graph.h
	$(CC) $(CFLAGS) -Isrc tools/fe_dyno_graph_test.c src/fe_dyno_graph.c -o build/fe_dyno_graph_test -lm
	./build/fe_dyno_graph_test
tests: fe-dyno-graph-test

fe-dyno-scalar-test: tools/fe_dyno_scalar_test.c src/fe_dyno_scalar.c src/fe_dyno_scalar.h
	$(CC) $(CFLAGS) -Isrc tools/fe_dyno_scalar_test.c src/fe_dyno_scalar.c -o build/fe_dyno_scalar_test -lm
	./build/fe_dyno_scalar_test
tests: fe-dyno-scalar-test

fe-dyno-gear-test: tools/fe_dyno_gear_test.c src/fe_dyno_gear.c src/fe_dyno_gear.h
	$(CC) $(CFLAGS) -Isrc tools/fe_dyno_gear_test.c src/fe_dyno_gear.c -o build/fe_dyno_gear_test -lm
	./build/fe_dyno_gear_test
tests: fe-dyno-gear-test

gps-retail-goal-test: tools/gps_retail_goal_test.c src/gps_retail.c src/road_sectors.c src/gps_retail.h src/road_sectors.h
	@mkdir -p build
	$(CC) -O2 -std=c99 -Wall -Wextra -Isrc tools/gps_retail_goal_test.c src/gps_retail.c src/road_sectors.c -o build/gps_retail_goal_test -lm
	./build/gps_retail_goal_test

tests: gps-retail-goal-test

.PHONY: nitro-flame-test
nitro-flame-test: tools/nitro_flame_test.c src/nitro_flame.c src/nitro_flame.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/nitro_flame_test.c src/nitro_flame.c -o build/nitro_flame_test -lm
	./build/nitro_flame_test
tests: nitro-flame-test

.PHONY: nitro-flame-drive-test
nitro-flame-drive-test: tools/nitro_flame_drive_test.c src/drive_stage1.c src/drive_stage1.h src/nitro_flame.c src/nitro_flame.h
	@mkdir -p build
	$(CC) $(CFLAGS) -ffunction-sections -fdata-sections -Isrc tools/nitro_flame_drive_test.c src/drive_stage1.c src/nitro_flame.c -Wl,--gc-sections -o build/nitro_flame_drive_test -lm
	./build/nitro_flame_drive_test
tests: nitro-flame-drive-test

.PHONY: fe-cover-compose-test
fe-cover-compose-test: tools/fe_cover_compose_test.c src/fe_cover_compose.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Isrc tools/fe_cover_compose_test.c -o build/scratch/fe_cover_compose_test
	build/scratch/fe_cover_compose_test

tests: fe-cover-compose-test

.PHONY: fe-boot-prompt-test
.PHONY: fe-menu-session-test
fe-menu-session-test: tools/fe_menu_session_test.c $(SCREENS_TEST_SRC) $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/fe_menu_session_test.c $(filter-out src/fe_menu.c,$(SCREENS_TEST_SRC)) -o build/fe_menu_session_test $(SDL_LIBS) $(GL_LIBS) $(UGUI_IMAGE_LIBS) $(SETTINGS_LIBS) -lm
	./build/fe_menu_session_test

.PHONY: fe-showroom-ground-check
fe-showroom-ground-check: tools/fe_showroom_ground_check.c $(SRC) $(HDRS)
	@mkdir -p build/scratch
	$(CC) $(filter-out -O%,$(CFLAGS)) -O0 -Wno-format-truncation -ffunction-sections -fdata-sections $(SDL_CFLAGS) -Isrc tools/fe_showroom_ground_check.c src/resource.c src/render.c -Wl,--gc-sections -o build/scratch/fe_showroom_ground_check $(SDL_LIBS) $(GL_LIBS) $(UGUI_IMAGE_LIBS) -lz -lm
	build/scratch/fe_showroom_ground_check "$(OPENUG2_DATA)" after

.PHONY: fe-lot-picture-build
fe-lot-picture-build: tools/fe_lot_picture_check.c $(SRC) $(HDRS) $(GEN)
	@mkdir -p build/scratch
	$(CC) $(filter-out -O%,$(CFLAGS)) -O0 -Wno-format-truncation -ffunction-sections -fdata-sections $(SDL_CFLAGS) -Isrc tools/fe_lot_picture_check.c $(filter-out src/main.c,$(SRC)) -Wl,--gc-sections -o build/scratch/fe_lot_picture_after $(SDL_LIBS) $(GL_LIBS) $(UGUI_IMAGE_LIBS) -lz -lm

.PHONY: fe-main-preview-check
fe-main-preview-check: tools/fe_main_preview_check.c $(SRC) $(HDRS)
	@mkdir -p build/scratch/menu4-home/.config build/scratch/menu4-home/.local/share
	$(CC) $(CFLAGS) -ffunction-sections -fdata-sections $(SDL_CFLAGS) -Isrc tools/fe_main_preview_check.c $(filter-out src/main.c,$(SRC)) -Wl,--gc-sections -o build/scratch/fe_main_preview_check $(SDL_LIBS) $(GL_LIBS) $(UGUI_IMAGE_LIBS) -lz -lm
	XDG_CONFIG_HOME="$(CURDIR)/build/scratch/menu4-home/.config" XDG_DATA_HOME="$(CURDIR)/build/scratch/menu4-home/.local/share" SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy build/scratch/fe_main_preview_check "$(OPENUG2_DATA)" build/scratch/menu4-native.png

fe-boot-prompt-test: tools/fe_boot_prompt_test.c $(SCREENS_TEST_SRC) $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/fe_boot_prompt_test.c $(SCREENS_TEST_SRC) -o build/fe_boot_prompt_test $(SDL_LIBS) $(GL_LIBS) $(UGUI_IMAGE_LIBS) $(SETTINGS_LIBS) -lm
	./build/fe_boot_prompt_test

.PHONY: turbo-boost-test
turbo-boost-test: tools/turbo_boost_test.c src/turbo_boost.h src/retail_sin16.h src/hud_asset.c src/hud_asset.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Isrc tools/turbo_boost_test.c src/hud_asset.c -o build/scratch/turbo_boost_test -lm
	build/scratch/turbo_boost_test

tests: turbo-boost-test

.PHONY: race-exit-test
race-exit-test: tools/race_exit_test.c $(SCREENS_TEST_SRC) src/game_flow.c src/music_player.c src/music_trax.c $(HDRS)
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/race_exit_test.c $(SCREENS_TEST_SRC) src/game_flow.c src/music_player.c src/music_trax.c -o build/scratch/race_exit_test $(SDL_LIBS) $(GL_LIBS) $(UGUI_IMAGE_LIBS) $(SETTINGS_LIBS) -lm
	SDL_VIDEODRIVER=offscreen OPENUG2_FE_TRACE=1 ./build/scratch/race_exit_test "$(OPENUG2_DATA)" > build/scratch/race-exit-host.log 2>&1
	python3 -I tools/log_assert.py tools/log_specs/race_exit_host.spec build/scratch/race-exit-host.log

tests: race-exit-test

track-icon-test: tools/track_icon_test.c src/game_catalog.h src/race.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/track_icon_test.c -o build/track_icon_test
	./build/track_icon_test

tests: track-icon-test

# Offline lot-drive baseline against local RoutesAll data; no game process.
gps-lot-drive-test: tools/gps_lot_drive.c src/gps_retail.c src/road_sectors.c src/career_data.c src/career_data.h src/gps_retail.h src/road_sectors.h src/gps_marker.h
	@mkdir -p build/scratch
	$(CC) -O2 -std=c99 -D_DEFAULT_SOURCE -Wall -Wextra -Wno-unused-function -Isrc tools/gps_lot_drive.c src/gps_retail.c src/road_sectors.c src/career_data.c -o build/scratch/gps_lot_drive -lz -lm
	build/scratch/gps_lot_drive "$(OPENUG2_DATA)"

.PHONY: gps-lot-drive-test
tests: gps-lot-drive-test

# Exit 77 = no game data. The lot-drive poses are a private capture, compared when present.
GPS_LOT_POSES ?= ../re-tools/trace/gpsrec/poses.csv
gps-career-test: tools/gps_career_test.c src/gps_retail.c src/road_sectors.c src/career_data.c src/career_data.h src/gps_retail.h src/road_sectors.h src/gps_marker.h
	@mkdir -p build/scratch
	$(CC) -O2 -std=c99 -D_DEFAULT_SOURCE -Wall -Wextra -Wno-unused-function -Isrc tools/gps_career_test.c src/career_data.c src/gps_retail.c src/road_sectors.c -o build/scratch/gps_career_test -lz -lm
	@build/scratch/gps_career_test "$(OPENUG2_DATA)" docs/parity/data/gps2-poses.csv "$(GPS_LOT_POSES)"; status=$$?; if [ $$status -ne 77 ]; then exit $$status; fi

.PHONY: gps-career-test
tests: gps-career-test

.PHONY: gps-satellite-test
gps-satellite-test: tools/gps_satellite_test.c src/gps_satellite.h src/gps_retail.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror -Isrc tools/gps_satellite_test.c -o build/scratch/gps_satellite_test
	./build/scratch/gps_satellite_test

tests: gps-satellite-test

.PHONY: flight-rec-test
flight-rec-test: tools/flight_rec_test.c src/flight_rec.c src/flight_rec.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Isrc tools/flight_rec_test.c src/flight_rec.c -o build/scratch/flight_rec_test -lm
	./build/scratch/flight_rec_test

tests: flight-rec-test

# Pure intro selectors and installed NIS stream decode (no game execution).
tests: speech-test-run

event-markers-test: tools/event_markers_test.c src/event_markers.h src/shop_markers.h src/race.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/event_markers_test.c -o build/event_markers_test -lm
	./build/event_markers_test

fng-shot: tools/fng_shot.c $(SCREENS_TEST_SRC) $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/fng_shot.c $(SCREENS_TEST_SRC) -o build/fng_shot $(SDL_LIBS) $(GL_LIBS) $(UGUI_IMAGE_LIBS) $(SETTINGS_LIBS) -lm
.PHONY: lan-test
.PHONY: lan-tls lan-session-test lan-room-test lan-room-menu-test
lan-tls: tools/lan_tls_source.sh
	bash tools/lan_tls_source.sh build/lan-tls $(if $(LAN_TLS_ARCHIVE),"$(LAN_TLS_ARCHIVE)")
	cmake -S build/lan-tls/mbedtls -B build/lan-tls/build -DENABLE_PROGRAMS=OFF -DENABLE_TESTING=OFF -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_LIBDIR=lib
	cmake --build build/lan-tls/build --parallel 3
	cmake --install build/lan-tls/build --prefix "$(abspath build/lan-tls/prefix)"
lan-session-test: tools/lan_session_test.c src/lan_session.c $(LAN_SESSION_HDR)
	@test -n "$(strip $(LAN_TLS_PREFIX))" || { echo "Set LAN_TLS_PREFIX to the staged Mbed TLS 4.1.2 prefix" >&2; exit 1; }
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) $(LAN_TLS_FLAGS) -Isrc tools/lan_session_test.c src/lan_session.c -o build/scratch/lan_session_test $(LAN_TLS_LIBS) -lm
	build/scratch/lan_session_test
lan-room-test: tools/lan_room_test.c tools/lan_room_drift.h tools/lan_timed_fixture.h src/world.c src/lan.c src/lan.h src/lan_room.h src/lan_session.c $(LAN_SESSION_HDR) $(LAN_TIMING_HDR)
	@test -n "$(strip $(LAN_TLS_PREFIX))" || { echo "Set LAN_TLS_PREFIX to the staged Mbed TLS 4.1.2 prefix" >&2; exit 1; }
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) $(LAN_TLS_FLAGS) $(SDL_CFLAGS) -DLAN_TEST -Isrc -ffunction-sections -fdata-sections tools/lan_room_test.c src/lan.c src/lan_session.c src/world.c -Wl,--gc-sections -o build/scratch/lan_room_test $(LAN_TLS_LIBS) -lm
	build/scratch/lan_room_test
lan-room-menu-test: tools/lan_room_test.c tools/lan_room_drift.h tools/lan_room_menu.h tools/lan_timed_fixture.h $(SCREENS_TEST_SRC) src/world.c src/lan_session.c $(HDRS)
	@test -n "$(strip $(LAN_TLS_PREFIX))" || { echo "Set LAN_TLS_PREFIX to the staged Mbed TLS 4.1.2 prefix" >&2; exit 1; }
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) $(LAN_TLS_FLAGS) -DLAN_TEST -DLAN_ROOM_MENU $(SDL_CFLAGS) -ffunction-sections -fdata-sections -Isrc tools/lan_room_test.c $(SCREENS_TEST_SRC) src/world.c src/lan_session.c -Wl,--gc-sections -o build/scratch/lan_room_menu_test $(SDL_LIBS) $(GL_LIBS) $(UGUI_IMAGE_LIBS) $(SETTINGS_LIBS) $(LAN_TLS_LIBS) -lm
	SDL_VIDEODRIVER=dummy build/scratch/lan_room_menu_test

ifneq ($(strip $(LAN_TLS_PREFIX)),)
tests: lan-session-test lan-room-test
endif
.PHONY: lan-peer
LAN_PEER_COURSE_SRC = tools/lan_peer_course.c src/ai.c src/world.c src/resource.c src/world_instance.c $(SHOP_DOOR_SRC) src/render.c src/render_params.c src/rhi_gl_state.c src/rhi_gl.c src/tex_override.c src/physics.c src/race_rules.c
LAN_PEER_COURSE_HDR = tools/lan_peer_course.h $(HDRS)
LAN_PEER_COURSE_FLAGS = $(CFLAGS) $(SDL_CFLAGS) -DWORLD_INSTANCE_TESTING -ffunction-sections -fdata-sections -Isrc
LAN_PEER_COURSE_LIBS = -Wl,--gc-sections $(SDL_LIBS) $(GL_LIBS) -lz -lm
lan-peer: tools/lan_peer.c tools/lan_peer_grid.h tools/lan_peer_outrun.h src/lan.c src/lan_session.c src/preset_car.c src/preset_car.h $(LAN_PEER_COURSE_SRC) $(LAN_PEER_COURSE_HDR)
	@mkdir -p build/scratch
	$(CC) $(LAN_PEER_COURSE_FLAGS) $(LAN_TLS_FLAGS) tools/lan_peer.c src/lan.c src/lan_session.c src/preset_car.c $(LAN_PEER_COURSE_SRC) $(LAN_PEER_COURSE_LIBS) $(LAN_TLS_LIBS) -o build/scratch/lan_peer
.PHONY: lan-peer-course-test
lan-peer-course-test: tools/lan_peer_course_test.c $(LAN_PEER_COURSE_SRC) $(LAN_PEER_COURSE_HDR)
	@mkdir -p build/scratch
	$(CC) $(LAN_PEER_COURSE_FLAGS) tools/lan_peer_course_test.c $(LAN_PEER_COURSE_SRC) $(LAN_PEER_COURSE_LIBS) -o build/scratch/lan_peer_course_test
	build/scratch/lan_peer_course_test "$(OPENUG2_DATA)"

build/scratch/lan_visual_assets_test: tools/lan_visual_assets_test.c src/lan.c src/lan.h src/lan_visual.h src/car_mod.h src/preset_car.c src/career_data.c
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Isrc tools/lan_visual_assets_test.c src/lan.c src/preset_car.c src/career_data.c -o $@ -lm -lz

lan-test: build/scratch/lan_test
	build/scratch/lan_test
.PHONY: lan-fuzz-test
lan-fuzz-test: build/scratch/lan_fuzz_test
	build/scratch/lan_fuzz_test
build/scratch/lan_fuzz_test: tools/lan_fuzz_test.c src/lan.c src/lan.h src/lan_visual.h src/garage.h src/career_data.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -DLAN_TEST -fsanitize=address,undefined -fno-sanitize-recover=all -Isrc tools/lan_fuzz_test.c src/lan.c -o $@ -lm
build/scratch/lan_race_test build/scratch/lan_test build/scratch/lan_outrun_game_test: $(LAN_TIMING_HDR)
.PHONY: lan-grid-timing-test
lan-grid-timing-test: tools/lan_grid_timing_test.c src/lan.c src/lan.h src/lan_race.h $(LAN_TIMING_HDR) src/world.c src/world.h src/debug.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -DLAN_TEST -ffunction-sections -fdata-sections -Isrc tools/lan_grid_timing_test.c src/lan.c src/world.c -Wl,--gc-sections -o build/scratch/lan_grid_timing_test -lm
	build/scratch/lan_grid_timing_test
tests: lan-grid-timing-test
.PHONY: lan-timing-test
lan-timing-test: tools/lan_timing_test.c src/lan.c src/lan.h $(LAN_TIMING_HDR) src/world.c src/world.h src/debug.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -DLAN_TEST -ffunction-sections -fdata-sections -Isrc tools/lan_timing_test.c src/lan.c src/world.c -Wl,--gc-sections -o build/scratch/lan_timing_test -lm
	build/scratch/lan_timing_test
tests: lan-timing-test
.PHONY: lan-standings-test
lan-standings-test: tools/lan_standings_test.c src/lan_standings.h src/lan.h src/race.h src/lan_outrun.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Isrc tools/lan_standings_test.c -o build/scratch/lan_standings_test -lm
	build/scratch/lan_standings_test
tests: lan-standings-test
.PHONY: lan-layout-test
lan-layout-test: tools/lan_layout_test.c src/lan_course.h src/lan_layout.h src/lan_crossing.h src/world.h src/debug.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/lan_layout_test.c -o build/scratch/lan_layout_test -lm
	build/scratch/lan_layout_test
tests: lan-layout-test
.PHONY: lan-bound-course-test
lan-bound-course-test: tools/lan_bound_course_test.c src/ai.c src/world.c src/car_hull.h src/lan_course.h src/lan_layout.h src/lan_crossing.h $(HDRS)
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -DWORLD_INSTANCE_TESTING -ffunction-sections -fdata-sections -Isrc tools/lan_bound_course_test.c src/ai.c src/world.c src/resource.c src/world_instance.c $(SHOP_DOOR_SRC) src/render.c src/render_params.c src/rhi_gl_state.c src/rhi_gl.c src/tex_override.c src/physics.c src/race_rules.c -Wl,--gc-sections -o build/scratch/lan_bound_course_test $(SDL_LIBS) $(GL_LIBS) -lz -lm
	build/scratch/lan_bound_course_test "$(OPENUG2_DATA)" $(LAN_EVENTS)

.PHONY: lan-course-test
lan-course-test: tools/lan_course_test.c src/lan_course.h src/lan_layout.h src/lan_crossing.h src/world.c src/world.h src/debug.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -ffunction-sections -fdata-sections -Isrc tools/lan_course_test.c src/world.c -Wl,--gc-sections -o build/scratch/lan_course_test -lm
	build/scratch/lan_course_test
.PHONY: lan-drift-test lan-drift-replay-test
lan-drift-test: tools/lan_drift_test.c src/lan_drift.h src/lan_crossing.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Isrc tools/lan_drift_test.c -o build/scratch/lan_drift_test -lm
	build/scratch/lan_drift_test
lan-drift-replay-test: tools/lan_drift_replay_test.c src/lan_drift_replay.h src/lan_drift.h src/lan_course.h src/lan_layout.h src/lan_crossing.h src/world.c src/world.h src/race.h src/race_rules.h src/physics.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -ffunction-sections -fdata-sections -Isrc tools/lan_drift_replay_test.c src/world.c -Wl,--gc-sections -o build/scratch/lan_drift_replay_test -lm
	build/scratch/lan_drift_replay_test
tests: lan-drift-test lan-drift-replay-test
.PHONY: lan-progress-test
lan-progress-test: tools/lan_progress_test.c src/lan_progress.h src/lan_crossing.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Isrc tools/lan_progress_test.c -o build/scratch/lan_progress_test -lm
	build/scratch/lan_progress_test
tests: lan-course-test lan-progress-test
.PHONY: lan-course-assets-test
lan-course-assets-test: tools/lan_course_assets_test.c src/lan_drift_replay.h src/lan_drift.h src/lan_course.h src/lan_layout.h src/lan_crossing.h src/world.c $(HDRS)
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -ffunction-sections -fdata-sections -Isrc tools/lan_course_assets_test.c src/world.c src/resource.c src/world_instance.c $(SHOP_DOOR_SRC) src/render.c src/render_params.c src/rhi_gl_state.c src/rhi_gl.c src/tex_override.c src/physics.c src/race_rules.c -Wl,--gc-sections -o build/scratch/lan_course_assets_test $(SDL_LIBS) $(GL_LIBS) -lz -lm
	build/scratch/lan_course_assets_test "$(OPENUG2_DATA)"

.PHONY: lan-race-test
lan-race-test: build/scratch/lan_race_test
	build/scratch/lan_race_test
.PHONY: lan-field-assets-test
lan-field-assets-test: tools/lan_field_assets_test.c tools/lan_peer_grid.h src/ai.c $(HDRS)
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -DWORLD_INSTANCE_TESTING -ffunction-sections -fdata-sections -Isrc tools/lan_field_assets_test.c src/ai.c src/world.c src/resource.c src/world_instance.c $(SHOP_DOOR_SRC) src/render.c src/render_params.c src/rhi_gl_state.c src/rhi_gl.c src/tex_override.c src/physics.c src/race_rules.c -Wl,--gc-sections -o build/scratch/lan_field_assets_test $(SDL_LIBS) $(GL_LIBS) -lz -lm
build/scratch/lan_race_test: src/world.c tools/lan_race_test.c src/lan_race.h src/lan_event.h src/lan.c src/lan.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -DLAN_TEST -ffunction-sections -fdata-sections -Isrc tools/lan_race_test.c src/lan.c src/world.c -Wl,--gc-sections -o $@ -lm
build/scratch/lan_test: tools/lan_test.c tools/lan_timed_fixture.h src/world.c src/lan.c src/lan.h src/lan_visual.h src/garage.h src/career_data.h src/lan_session.c $(LAN_SESSION_HDR) src/lan_room.h src/lan_cli.h $(LAN_TLS_CONFIG)
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) $(LAN_TLS_FLAGS) $(SDL_CFLAGS) -DLAN_TEST -ffunction-sections -fdata-sections -Isrc tools/lan_test.c src/lan.c src/world.c src/lan_session.c -Wl,--gc-sections -o build/scratch/lan_test $(LAN_TLS_LIBS) -lm
tests: lan-test$(LAN_TEST_SUFFIX)
.PHONY: replay-test replay-screen-check
replay-test: tools/replay_test.c src/replay.c src/replay.h replay-host-test replay-audio-test
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Isrc tools/replay_test.c src/replay.c -o build/scratch/replay_test -lm
	build/scratch/replay_test

replay-screen-check: tools/replay_screen_check.c src/replay_screen.c src/gui_view.c src/fe_trace.c $(UGUI_SRC)
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -ffunction-sections -fdata-sections -Isrc tools/replay_screen_check.c src/replay_screen.c src/gui_view.c src/fe_trace.c $(UGUI_SRC) -Wl,--gc-sections -o build/scratch/replay_screen_check $(UGUI_IMAGE_LIBS) -lz -lm
	@build/scratch/replay_screen_check; status=$$?; if [ $$status -ne 77 ]; then exit $$status; fi

tests: replay-test replay-screen-check

.PHONY: fe-create-profile-test
fe-create-profile-test: tools/fe_create_profile_test.c $(SCREENS_TEST_SRC) $(HDRS)
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/fe_create_profile_test.c $(SCREENS_TEST_SRC) -o build/fe_create_profile_test $(SDL_LIBS) $(GL_LIBS) $(UGUI_IMAGE_LIBS) $(SETTINGS_LIBS) -lm
	./build/fe_create_profile_test
tests: fe-create-profile-test

.PHONY: tyre-fx-test tyre-fx-ai-test lan-test-no-sockets
tyre-fx-test: tools/tyre_fx_test.c src/tyre_fx.h src/nos_purge.h src/shop_fx.h src/pe_image.h src/nfsu2.h src/drive_stage1.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/tyre_fx_test.c -o build/tyre_fx_test -lz -lm
	./build/tyre_fx_test "$(OPENUG2_DATA)"
tyre-fx-ai-test: tools/tyre_fx_ai_test.c src/tyre_fx_ai.h src/tyre_fx.h src/nos_purge.h src/shop_fx.h src/pe_image.h src/nfsu2.h src/drive_stage1.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Isrc tools/tyre_fx_ai_test.c -o build/scratch/tyre_fx_ai_test -lz -lm
	build/scratch/tyre_fx_ai_test "$(OPENUG2_DATA)"
lan-test-no-sockets: build/scratch/lan_test
	build/scratch/lan_test --no-sockets
tests: tyre-fx-test tyre-fx-ai-test

.PHONY: fe-career-restart-test
fe-career-restart-test: tools/fe_career_restart_test.c $(SCREENS_TEST_SRC) $(HDRS)
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/fe_career_restart_test.c $(SCREENS_TEST_SRC) -o build/fe_career_restart_test $(SDL_LIBS) $(GL_LIBS) $(UGUI_IMAGE_LIBS) $(SETTINGS_LIBS) -lm
	SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy ./build/fe_career_restart_test

.PHONY: lan-outrun-test
lan-outrun-test: tools/lan_outrun_test.c src/lan_outrun.h build/scratch/lan_outrun_game_test
	@mkdir -p build/scratch
	$(CC) -O1 -g -std=c99 -Wall -Wextra -Werror -fsanitize=undefined -fno-sanitize-recover=all -Isrc tools/lan_outrun_test.c -o build/scratch/lan_outrun_test -lm
	build/scratch/lan_outrun_test
	build/scratch/lan_outrun_game_test

.PHONY: lan-outrun-game-test
lan-outrun-game-test: build/scratch/lan_outrun_game_test
	build/scratch/lan_outrun_game_test

build/scratch/lan_outrun_game_test: tools/lan_outrun_game_test.c tools/lan_peer_grid.h tools/lan_peer_outrun.h src/lan_race.h src/lan_outrun_game.h src/lan_outrun_world.h src/lan.c src/lan.h src/lan_outrun.h src/hud_race.c src/hud_race.h src/hud_asset.c src/hud_asset.h src/hud.h src/game_flow.c src/game_flow.h src/postrace.h src/world.h src/ai.h src/pause_menu.h
	@mkdir -p build/scratch
	$(CC) -O1 -g -std=c99 -Wall -Wextra -Werror -Wno-unused-function -fsanitize=undefined -fno-sanitize-recover=all $(SDL_CFLAGS) -DLAN_TEST -ffunction-sections -fdata-sections -Isrc -Itools tools/lan_outrun_game_test.c src/lan.c src/hud_race.c src/hud_asset.c src/game_flow.c -Wl,--gc-sections -o $@ -lm

.PHONY: replay-host-test replay-audio-test
replay-host-test: src/replay_director.c src/replay_camera.c tools/replay_host_test.c src/replay_host.c src/replay.c src/replay_fx.h src/replay_effects.h src/tire_marks.c
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -ffunction-sections -fdata-sections -Isrc tools/replay_host_test.c src/replay.c src/replay_director.c src/replay_camera.c src/tire_marks.c -Wl,--gc-sections -o build/scratch/replay_host_test -lz -lm
	build/scratch/replay_host_test

replay-audio-test: tools/replay_audio_test.c src/audio.c src/sfx_game.c src/sfx_play.c src/sfx_bank.c
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -ffunction-sections -fdata-sections -Isrc tools/replay_audio_test.c src/sfx_play.c src/sfx_bank.c src/sfx_fe.c src/speech.c src/bigf.c src/mtalk.c -Wl,--gc-sections -o build/scratch/replay_audio_test $(SDL_LIBS) -lm
	SDL_AUDIODRIVER=dummy build/scratch/replay_audio_test

.PHONY: port-review-host-test
port-review-host-test: tools/port_review_host_test.py src/main.c src/race_results_host.h
	@mkdir -p build/scratch
	python3 tools/port_review_host_test.py
tests: port-review-host-test

.PHONY: camera-index-test ground-sweep-index-test rhi-submission-test rhi-submission-gles-test
camera-index-test: tools/camera_index_test.c src/world.c src/world.h src/world_camera_index.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc -ffunction-sections -fdata-sections tools/camera_index_test.c -Wl,--gc-sections -o build/camera_index_test -lm
	./build/camera_index_test "$(OPENUG2_DATA)"
ground-sweep-index-test: tools/ground_sweep_index_test.c src/world.c src/world.h src/world_camera_index.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc -ffunction-sections -fdata-sections tools/ground_sweep_index_test.c -Wl,--gc-sections -o build/ground_sweep_index_test -lm
	./build/ground_sweep_index_test "$(OPENUG2_DATA)"
SUBMISSION_TEST_SRC := tools/rhi_submission_test.c src/render.c src/render_params.c src/rhi_gl.c src/rhi_gl_state.c src/tex_override.c
SUBMISSION_WRAPS := $(foreach f,glBindBuffer glEnableVertexAttribArray glDisableVertexAttribArray glVertexAttribPointer glBindTexture glDrawElements,-Wl,--wrap=$(f))
rhi-submission-test: $(SUBMISSION_TEST_SRC) tools/legacy_draw.h $(HDRS) $(GEN)
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -DRHI_SUBMISSION_COMPARE -Isrc $(SUBMISSION_TEST_SRC) $(SUBMISSION_WRAPS) -o build/rhi_submission_test $(SDL_LIBS) $(GL_LIBS) -lz -lm
	SDL_VIDEODRIVER=offscreen ./build/rhi_submission_test
rhi-submission-gles-test: $(SUBMISSION_TEST_SRC) tools/legacy_draw.h $(HDRS) $(GEN)
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -DN2_GLES -DRHI_SUBMISSION_COMPARE -Isrc $(SUBMISSION_TEST_SRC) $(SUBMISSION_WRAPS) -o build/rhi_submission_gles_test $(SDL_LIBS) -lGLESv2 -lz -lm
	SDL_VIDEODRIVER=offscreen ./build/rhi_submission_gles_test
tests: camera-index-test ground-sweep-index-test rhi-submission-test rhi-submission-gles-test

.PHONY: career-roads-test
CAREER_ROADS_TEST_SRC := tools/career_roads_test.c src/ai.c src/world.c src/resource.c src/world_instance.c $(SHOP_DOOR_SRC) src/render.c src/render_params.c src/rhi_gl_state.c src/rhi_gl.c src/tex_override.c src/physics.c
career-roads-test: $(CAREER_ROADS_TEST_SRC) $(HDRS) src/generated_shaders.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc $(CAREER_ROADS_TEST_SRC) -o build/career_roads_test $(SDL_LIBS) $(GL_LIBS) -lz -lm
	./build/career_roads_test "$(OPENUG2_DATA)"
tests: career-roads-test

.PHONY: replay-view-host-test
replay-view-host-test: tools/replay_view_host_check.py src/main.c src/camera.c src/replay_host.h
	python3 tools/replay_view_host_check.py
tests: replay-view-host-test

.PHONY: shop-loading-host-test
shop-loading-host-test:
	python3 tools/shop_loading_host_test.py
tests: shop-loading-host-test

.PHONY: race-caption-test
race-caption-test: tools/race_caption_test.c src/world.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/race_caption_test.c -o build/race_caption_test $(LDFLAGS)
	./build/race_caption_test
tests: race-caption-test lap-records-test

.PHONY: car-setup-host-test
car-setup-host-test: tools/car_setup_host_test.c src/main.c src/career_host.c src/preset_car.c src/drive_stage1.c src/physics.c src/drivetrain.c $(CAREER_CORE) $(HDRS)
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -ffunction-sections -fdata-sections -Isrc tools/car_setup_host_test.c src/career_host.c src/preset_car.c src/drive_stage1.c src/physics.c src/drivetrain.c $(CAREER_CORE) -Wl,--gc-sections -o build/scratch/car_setup_host_test -lm -lz
	build/scratch/car_setup_host_test
tests: car-setup-host-test

.PHONY: car-aux-paint-test
car-aux-paint-test: tools/car_aux_paint_test.c src/car_aux_paint.c src/car_aux_paint.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -DCAR_AUX_PAINT_NO_DRAW -Isrc tools/car_aux_paint_test.c src/car_aux_paint.c -o build/scratch/car_aux_paint_test
	./build/scratch/car_aux_paint_test

tests: car-aux-paint-test

.PHONY: car-aux-paint-data-test
car-aux-paint-data-test: tools/car_aux_paint_data_test.c src/car_aux_paint.c src/career_data.c src/nfsu2.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -DCAR_AUX_PAINT_NO_DRAW -Isrc tools/car_aux_paint_data_test.c src/car_aux_paint.c src/career_data.c -o build/scratch/car_aux_paint_data_test -lz -lm
	./build/scratch/car_aux_paint_data_test

tests: car-aux-paint-data-test

.PHONY: car-aux-paint-draw-test
car-aux-paint-draw-test: tools/car_aux_paint_draw_test.c src/car_aux_paint.c src/car_aux_paint.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/car_aux_paint_draw_test.c src/car_aux_paint.c -o build/scratch/car_aux_paint_draw_test
	./build/scratch/car_aux_paint_draw_test

tests: car-aux-paint-draw-test
.PHONY: replay-camera-test
replay-camera-test: tools/replay_camera_test.c src/replay_camera.c src/replay_camera.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Isrc tools/replay_camera_test.c src/replay_camera.c -lm -o build/scratch/replay_camera_test
	build/scratch/replay_camera_test
replay-test: replay-camera-test

.PHONY: replay-director-test
replay-director-test: tools/replay_director_test.c src/replay_director.c src/replay_camera.c src/replay_director.h src/replay_camera.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Isrc tools/replay_director_test.c src/replay_director.c src/replay_camera.c -lm -o build/scratch/replay_director_test
	build/scratch/replay_director_test
replay-test: replay-director-test

# Offline driving sound graph and lifecycle checks; requires installed data.
driving-sound-test: tools/driving_sound_test.c src/road_sound.h src/sfx_game.c src/sfx_game.h src/sfx_play.c src/sfx_play.h src/sfx_bank.c src/sfx_bank.h src/mix_levels.h src/traffic_sound.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror -Isrc tools/driving_sound_test.c src/sfx_play.c src/sfx_bank.c -o build/scratch/driving_sound_test -lm
	@if [ -z "$$OPENUG2_DATA" ]; then echo "driving-sound-test: SKIP (OPENUG2_DATA not set)"; else build/scratch/driving_sound_test "$$OPENUG2_DATA"; fi
driving-sound-capture: tools/driving_sound_capture.c src/road_sound.h src/sfx_game.c src/sfx_game.h src/audio.c src/audio.h src/sfx_play.c src/sfx_bank.c src/mix_levels.h src/traffic_sound.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror $(SDL_CFLAGS) -Isrc tools/driving_sound_capture.c src/sfx_play.c src/sfx_bank.c src/sfx_fe.c src/speech.c src/bigf.c src/mtalk.c -o build/scratch/driving_sound_capture $(SDL_LIBS) -lm
.PHONY: driving-sound-test driving-sound-capture
tests: driving-sound-test

# Rival engine demand and turbo envelope. Both controllers run once per sound update.
rival-demand-test: tools/rival_demand_test.c src/rival_demand.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror -Isrc tools/rival_demand_test.c -o build/scratch/rival_demand_test -lm
	./build/scratch/rival_demand_test
.PHONY: rival-demand-test
tests: rival-demand-test

rival-turbo-test: tools/rival_turbo_test.c src/rival_turbo.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror -Isrc tools/rival_turbo_test.c -o build/scratch/rival_turbo_test -lm
	./build/scratch/rival_turbo_test
.PHONY: rival-turbo-test
tests: rival-turbo-test

rival-shift-test: tools/rival_shift_test.c src/rival_shift.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror -Isrc tools/rival_shift_test.c -o build/scratch/rival_shift_test -lm
	./build/scratch/rival_shift_test
.PHONY: rival-shift-test
tests: rival-shift-test

rival-motor-test: tools/rival_motor_test.c src/rival_motor.h src/rival_demand.h src/rival_turbo.h src/rival_shift.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror -Isrc tools/rival_motor_test.c -o build/scratch/rival_motor_test -lm
	./build/scratch/rival_motor_test
.PHONY: rival-motor-test
tests: rival-motor-test

rival-mix-test: tools/rival_mix_test.c src/rival_mix.h src/mix_levels.h src/opponent_sound.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror -Isrc tools/rival_mix_test.c -o build/scratch/rival_mix_test -lm
	@if [ -n "$(OPENUG2_DATA)" ]; then build/scratch/rival_mix_test "$(OPENUG2_DATA)"; else echo "rival-mix-test: SKIP (OPENUG2_DATA not set)"; fi
.PHONY: rival-mix-test
tests: rival-mix-test

rival-tyre-test: tools/rival_tyre_test.c src/rival_tyre.h src/mix_levels.h src/opponent_sound.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror -Isrc tools/rival_tyre_test.c -o build/scratch/rival_tyre_test -lm
	./build/scratch/rival_tyre_test
.PHONY: rival-tyre-test
tests: rival-tyre-test

rival-skid-test: tools/rival_skid_test.c src/rival_skid.h src/rival_tyre.h src/mix_levels.h src/opponent_sound.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror -Isrc tools/rival_skid_test.c -o build/scratch/rival_skid_test -lm
	./build/scratch/rival_skid_test
.PHONY: rival-skid-test
tests: rival-skid-test

rival-wheel-test: tools/rival_wheel_test.c $(DRIVE_TEST_SRC) src/car_rating.c $(HDRS)
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror -Isrc tools/rival_wheel_test.c $(DRIVE_TEST_SRC) src/car_rating.c -o build/scratch/rival_wheel_test -lm
	OPENUG2_DATA="$(OPENUG2_DATA)" ./build/scratch/rival_wheel_test
.PHONY: rival-wheel-test
tests: rival-wheel-test

rival-reduced-test: tools/rival_reduced_test.c $(DRIVE_TEST_SRC) src/car_rating.c $(HDRS)
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror -Isrc tools/rival_reduced_test.c $(DRIVE_TEST_SRC) src/car_rating.c -o build/scratch/rival_reduced_test -lm
	OPENUG2_DATA="$(OPENUG2_DATA)" ./build/scratch/rival_reduced_test
.PHONY: rival-reduced-test
tests: rival-reduced-test

rival-playback-test: tools/rival_playback_test.c src/rival_turbo.h src/rival_turbo_level.h src/sfx_game.c src/sfx_game.h src/sfx_play.c src/sfx_bank.c
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror -Isrc tools/rival_playback_test.c src/sfx_play.c src/sfx_bank.c -o build/scratch/rival_playback_test -lm
	@if [ -n "$(OPENUG2_DATA)" ]; then build/scratch/rival_playback_test "$(OPENUG2_DATA)"; else echo "rival-playback-test: SKIP (OPENUG2_DATA not set)"; fi
.PHONY: rival-playback-test
tests: rival-playback-test

# Stereo device mix and per-car transmission recording selection, offline only.
shift-sound-test: tools/shift_sound_test.c src/shift_sound.h src/sfx_game.c src/sfx_game.h src/sfx_play.c src/sfx_bank.c
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror -Isrc tools/shift_sound_test.c src/sfx_play.c src/sfx_bank.c -o build/scratch/shift_sound_test -lm
	build/scratch/shift_sound_test $(if $(OPENUG2_DATA),"$(OPENUG2_DATA)")
stereo-audio-test: tools/stereo_audio_test.c src/audio.c src/audio.h src/audio_pan.h src/sfx_game.c src/sfx_game.h src/sfx_play.c src/sfx_bank.c src/sfx_fe.c src/speech.c src/bigf.c src/mtalk.c
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror $(SDL_CFLAGS) -Isrc tools/stereo_audio_test.c src/sfx_play.c src/sfx_bank.c src/sfx_fe.c src/speech.c src/bigf.c src/mtalk.c -o build/scratch/stereo_audio_test $(SDL_LIBS) -lm
	build/scratch/stereo_audio_test
.PHONY: shift-sound-test stereo-audio-test
tests: shift-sound-test stereo-audio-test
stereo-audio-capture: tools/stereo_audio_capture.c src/audio.c src/audio.h src/sfx_game.c src/sfx_game.h src/music_player.c src/music.c src/speech.c tools/audio_capture_mono.h
	@mkdir -p build/scratch/stereo
	$(CC) $(CFLAGS) -Werror $(SDL_CFLAGS) -Isrc tools/stereo_audio_capture.c src/music_player.c src/music.c src/music_trax.c src/fe_trace.c src/sfx_play.c src/sfx_bank.c src/sfx_fe.c src/speech.c src/bigf.c src/mtalk.c -o build/scratch/stereo/full-after $(SDL_LIBS) -lm
.PHONY: stereo-audio-capture

turbo-sound-test: tools/turbo_sound_test.c src/turbo_sound.h src/sfx_game.c src/sfx_game.h src/sfx_play.c src/sfx_bank.c
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror -Isrc tools/turbo_sound_test.c src/sfx_play.c src/sfx_bank.c -o build/scratch/turbo_sound_test -lm
	build/scratch/turbo_sound_test $(if $(OPENUG2_DATA),"$(OPENUG2_DATA)")
.PHONY: turbo-sound-test
tests: turbo-sound-test
turbo-audio-test: tools/turbo_audio_test.c src/audio.c src/audio.h src/sfx_game.c src/sfx_game.h src/turbo_sound.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror $(SDL_CFLAGS) -Isrc tools/turbo_audio_test.c src/sfx_play.c src/sfx_bank.c src/sfx_fe.c src/speech.c src/bigf.c src/mtalk.c -o build/scratch/turbo_audio_test $(SDL_LIBS) -lm
	build/scratch/turbo_audio_test $(if $(OPENUG2_DATA),"$(OPENUG2_DATA)")
.PHONY: turbo-audio-test
tests: turbo-audio-test
.PHONY: display-runtime-test
display-runtime-test: tools/display_runtime_test.c src/display_runtime.c src/display_runtime.h src/settings.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror -Isrc tools/display_runtime_test.c src/display_runtime.c -o build/scratch/display_runtime_test
	./build/scratch/display_runtime_test

tests: display-runtime-test
.PHONY: horizon-glow-test
horizon-glow-test: tools/horizon_glow_test.c src/horizon_glow.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror -Isrc tools/horizon_glow_test.c -o build/scratch/horizon_glow_test -lm
	./build/scratch/horizon_glow_test $(wildcard $(OPENUG2_DATA)/TRACKS/L4RA.BUN)
tests: horizon-glow-test
.PHONY: echo-test
echo-test: tools/echo_test.c src/echo.h src/asset_chunks.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror -Isrc tools/echo_test.c -o build/scratch/echo_test -lm
	build/scratch/echo_test $(if $(DATA),"$(DATA)")
tests: echo-test

.PHONY: display-car-lod-test
display-car-lod-test: tools/display_car_lod_test.c src/nfsu2.h src/car_config.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror -Isrc tools/display_car_lod_test.c -o build/scratch/display_car_lod_test -lz -lm
	./build/scratch/display_car_lod_test

tests: display-car-lod-test
.PHONY: race-ending-test
race-ending-test: tools/race_ending_test.c src/race_ending.c src/race_ending.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/race_ending_test.c src/race_ending.c src/nis_char.c src/nis_skel.c src/nis_anim.c src/nis_flyover.c src/speech.c src/bigf.c src/mtalk.c src/sfx_play.c src/sfx_bank.c -o build/scratch/race_ending_test -lm -lz
	./build/scratch/race_ending_test "$(OPENUG2_DATA)"
tests: race-ending-test

# Civilian placement rules, plus optional installed-road point-driver census.
TRAFFIC_PLACEMENT_TEST_SRC := tools/traffic_placement_test.c $(filter-out tools/career_roads_test.c,$(CAREER_ROADS_TEST_SRC))
.PHONY: traffic-placement-test traffic-placement-data-test
# Separate make processes can build the two checks at the same time.
build/scratch/traffic_placement_test build/scratch/traffic_placement_data_test: $(TRAFFIC_PLACEMENT_TEST_SRC) $(HDRS) src/generated_shaders.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror $(AI_ALLOC_GUARD_FLAGS) $(SDL_CFLAGS) -Isrc $(TRAFFIC_PLACEMENT_TEST_SRC) -o $@ $(SDL_LIBS) $(GL_LIBS) -lz -lm
traffic-placement-test: build/scratch/traffic_placement_test
	./$<
traffic-placement-data-test: build/scratch/traffic_placement_data_test
	@test -n "$(OPENUG2_DATA)" || { echo 'OPENUG2_DATA is required' >&2; exit 1; }
	./$< "$(OPENUG2_DATA)"
tests: traffic-placement-test

.PHONY: language-test
language-test: tools/language_test.c src/language.c src/language.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror -Isrc tools/language_test.c src/language.c -o build/scratch/language_test
	./build/scratch/language_test
tests: language-test

.PHONY: language-assets-test
language-assets-test: tools/language_assets_test.c $(UGUI_SRC)
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror -Isrc tools/language_assets_test.c $(UGUI_SRC) -o build/scratch/language_assets_test $(UGUI_IMAGE_LIBS) -lm
	./build/scratch/language_assets_test
tests: language-assets-test

.PHONY: language-data-test
language-data-test: tools/language_data_test.c $(UGUI_SRC)
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror -Isrc tools/language_data_test.c $(UGUI_SRC) -o build/scratch/language_data_test $(UGUI_IMAGE_LIBS) -lm
	./build/scratch/language_data_test
tests: language-data-test

HDRS += src/save_replace.h

.PHONY: shop-car-choice-test
shop-car-choice-test: tools/shop_car_choice_test.c src/shop.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/shop_car_choice_test.c -o build/shop_car_choice_test $(LDFLAGS)
	./build/shop_car_choice_test
tests: shop-car-choice-test

.PHONY: menu-track-test
menu-track-test: tools/menu_track_test.c src/main_menu.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/menu_track_test.c -o build/menu_track_test
	./build/menu_track_test
tests: menu-track-test

.PHONY: resource-list-test
resource-list-test: tools/resource_list_test.c src/resource.c src/resource.h src/nfsu2.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc tools/resource_list_test.c src/resource.c -o build/resource_list_test -lz -lm
	./build/resource_list_test
tests: resource-list-test

.PHONY: ground-bucket-test
ground-bucket-test: tools/ground_bucket_test.c src/world.c src/world.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Isrc -ffunction-sections -fdata-sections tools/ground_bucket_test.c -Wl,--gc-sections -o build/ground_bucket_test -lm
	./build/ground_bucket_test
tests: ground-bucket-test

.PHONY: race-scene-cues-test race-scene-audio-test
race-scene-cues-test: tools/race_scene_cues_test.c src/nis_anim.c src/nis_anim.h src/race_intro_hydraulics.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror -Isrc tools/race_scene_cues_test.c src/nis_anim.c -o build/scratch/race_scene_cues_test -lm
	build/scratch/race_scene_cues_test "$(OPENUG2_DATA)"
race-scene-audio-test: tools/race_scene_audio_test.c src/nis_anim.c src/nis_anim.h src/race_intro_audio.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror $(SDL_CFLAGS) -ffunction-sections -fdata-sections -Isrc tools/race_scene_audio_test.c src/nis_anim.c src/sfx_play.c src/sfx_bank.c src/sfx_fe.c src/speech.c src/bigf.c src/mtalk.c -Wl,--gc-sections -o build/scratch/race_scene_audio_test $(SDL_LIBS) -lm
	build/scratch/race_scene_audio_test "$(OPENUG2_DATA)"
tests: race-scene-cues-test race-scene-audio-test

.PHONY: rhi-params-test
rhi-params-test: tools/rhi_params_test.c src/rhi_gl.c src/rhi_gl_state.h src/render_params.c src/render_params.h src/rhi.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -ffunction-sections -fdata-sections -Isrc tools/rhi_params_test.c src/render_params.c -Wl,--gc-sections -o build/rhi_params_test
	./build/rhi_params_test
tests: rhi-params-test

.PHONY: career-lines-check
career-lines-check: tools/career_lines_check.c src/career_data.c src/career_data.h src/shop.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror -Isrc tools/career_lines_check.c src/career_data.c -o build/scratch/career_lines_check -lm
	./build/scratch/career_lines_check "$(OPENUG2_DATA)"

# Complete progression with the current career rules, then validate event markers.
.PHONY: career-check
career-check: career-walk career-lines-check
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tools/career_check.c -o build/career_check -lz -lm
	./build/career_check $(DATA)

.PHONY: career-opponents-check
career-opponents-check: tools/career_opponents_check.c src/career_opponents.h src/career_data.c
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror -Isrc tools/career_opponents_check.c src/career_data.c -o build/scratch/career_opponents_check -lz -lm
	./build/scratch/career_opponents_check "$(OPENUG2_DATA)" > build/scratch/OPPONENTS-TABLE.md

.PHONY: career-opponents-test
career-opponents-test: tools/career_opponents_test.c src/career_opponents.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror -Isrc tools/career_opponents_test.c -o build/scratch/career_opponents_test
	./build/scratch/career_opponents_test

.PHONY: career-opponents-parts-check
career-opponents-parts-check: tools/career_opponents_parts_check.c src/career_opponents.h src/career_data.c src/preset_car.c
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror -Isrc tools/career_opponents_parts_check.c src/career_data.c src/preset_car.c -o build/scratch/career_opponents_parts_check -lz -lm
	./build/scratch/career_opponents_parts_check "$(OPENUG2_DATA)"

race-offer-test: tools/race_offer_test.c src/race_offer.h src/race_offer_map.h src/career_data.c $(UGUI_SRC)
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror -Isrc tools/race_offer_test.c src/career_data.c $(UGUI_SRC) -o build/scratch/race_offer_test $(UGUI_IMAGE_LIBS) -lm
	build/scratch/race_offer_test
.PHONY: race-offer-test

.PHONY: outspeech-test outspeech-audio-test
outspeech-test: tools/outspeech_test.c tools/outspeech_alloc.c tools/outspeech_alloc.h src/speech.c src/speech.h src/bigf.c src/mtalk.c src/sfx_play.c src/sfx_bank.c
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror -Isrc tools/outspeech_test.c tools/outspeech_alloc.c src/speech.c src/bigf.c src/mtalk.c src/sfx_play.c src/sfx_bank.c -Wl,--wrap=malloc -Wl,--wrap=calloc -Wl,--wrap=realloc -Wl,--wrap=free -o build/scratch/outspeech_test -lm -pthread
	build/scratch/outspeech_test

outspeech-audio-test: tools/outspeech_audio_test.c src/audio.c src/audio.h src/sfx_game.c src/sfx_game.h src/sfx_play.c src/sfx_bank.c src/sfx_fe.c src/speech.c src/bigf.c src/mtalk.c
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror $(SDL_CFLAGS) -Isrc tools/outspeech_audio_test.c src/sfx_play.c src/sfx_bank.c src/sfx_fe.c src/speech.c src/bigf.c src/mtalk.c -o build/scratch/outspeech_audio_test $(SDL_LIBS) -lm
	build/scratch/outspeech_audio_test

.PHONY: outspeech-save-test
outspeech-save-test: tools/outspeech_save_test.c $(CAREER_CORE) src/career.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror -D_DEFAULT_SOURCE -Isrc tools/outspeech_save_test.c $(CAREER_CORE) -o build/scratch/outspeech_save_test -lm
	build/scratch/outspeech_save_test

OUTSPEECH_ASYNC_SRC := tools/outspeech_async_test.c tools/outspeech_alloc.c src/outspeech.c src/loader_task.c src/speech.c src/bigf.c src/mtalk.c src/sfx_play.c src/sfx_bank.c
OUTSPEECH_ALLOC_WRAP := -Wl,--wrap=malloc -Wl,--wrap=calloc -Wl,--wrap=realloc -Wl,--wrap=free
.PHONY: outspeech-async-test outspeech-thread-test
outspeech-async-test: $(OUTSPEECH_ASYNC_SRC) src/outspeech.h src/loader_task.h src/speech.h tools/outspeech_alloc.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror $(SDL_CFLAGS) -Isrc $(OUTSPEECH_ASYNC_SRC) $(OUTSPEECH_ALLOC_WRAP) -o build/scratch/outspeech_async_test $(SDL_LIBS) -lm -pthread
	build/scratch/outspeech_async_test

outspeech-thread-test: $(OUTSPEECH_ASYNC_SRC) src/outspeech.h src/loader_task.h src/speech.h tools/outspeech_alloc.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -g -O1 -Werror -fsanitize=thread $(SDL_CFLAGS) -Isrc $(OUTSPEECH_ASYNC_SRC) $(OUTSPEECH_ALLOC_WRAP) -o build/scratch/outspeech_thread_test $(SDL_LIBS) -lm -pthread
	build/scratch/outspeech_thread_test

.PHONY: outspeech-device-test
outspeech-device-test: tools/outspeech_device_test.c src/audio.c src/audio.h src/sfx_game.c src/speech.c src/speech.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror $(SDL_CFLAGS) -Isrc tools/outspeech_device_test.c src/sfx_play.c src/sfx_bank.c src/sfx_fe.c src/speech.c src/bigf.c src/mtalk.c -o build/scratch/outspeech_device_test $(SDL_LIBS) -lm
	build/scratch/outspeech_device_test

style-projection-test: tools/style_projection_test.c src/race_position.h src/race_results_projection.c src/race_results_projection.h src/style_host.h src/style_points.h
	@mkdir -p build/scratch
	$(CC) $(CFLAGS) -Werror -DSDL_MAIN_HANDLED $(filter-out -Dmain=SDL_main,$(SDL_CFLAGS)) -Isrc tools/style_projection_test.c src/race_results_projection.c src/drift_route_runtime.c src/race_rules.c -o build/scratch/style_projection_test -lm
	build/scratch/style_projection_test
.PHONY: style-projection-test

# Android integration checks and the desktop-hosted platform path.
.PHONY: android-check android-host
android-check:
	bash android/tools/check_android.sh
android-host: $(SRC) $(HDRS) src/generated_world_debug_shaders.h src/generated_shaders.h android/platform_android.c src/platform_android.h
	@mkdir -p build
	$(CC) -Iios/include $(CFLAGS) $(LAN_TLS_FLAGS) -DN2_GLES -DN2_ANDROID $(SDL_CFLAGS) $(SRC) android/platform_android.c -o build/nfsu2-android-host $(SDL_LIBS) -lGLESv2 $(UGUI_IMAGE_LIBS) $(LAN_TLS_LIBS) -lz -lm -pthread

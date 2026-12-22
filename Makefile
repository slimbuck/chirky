CC ?= cc
.DEFAULT_GOAL := all
NODE ?= node

CPPFLAGS += -D_GNU_SOURCE -Iinclude -Isrc -Isrc/platform/linux
CFLAGS += -std=c11 -O2 -Wall -Wextra -Wpedantic
LDLIBS += -pthread -ldl -Wl,--no-as-needed -l:libdrm.so.2 -l:libgbm.so.1 -l:libEGL.so.1 -l:libGLESv2.so.2 -lm

TARGET := build/chirky-host
CORE_SOURCES := src/asset_store.c src/runtime.c src/console.c
PLATFORM_SOURCES := src/platform/linux/asset_platform.c src/platform/linux/audio_mixer.c src/platform/linux/director_client.c src/platform/linux/save_store.c
LINUX_HEADERS := $(wildcard src/platform/linux/*.h)
SOURCES := src/platform/linux/host.c src/platform/linux/input_bindings.c src/rect_renderer.c $(CORE_SOURCES) $(PLATFORM_SOURCES)
GAME_SOURCES := $(wildcard games/*/game.c)
GAME_TARGETS := $(patsubst games/%/game.c,build/games/%.so,$(GAME_SOURCES))
# A game is one module, written in C (games/<id>/game.c and the .c files
# beside it) or in C++ (games/<id>/game.cpp and every .cpp below it).
CXX ?= c++
CXX_GAME_SOURCES := $(wildcard games/*/game.cpp)
GAME_TARGETS += $(patsubst games/%/game.cpp,build/games/%.so,$(CXX_GAME_SOURCES))
# No fused multiply-add: the same arithmetic from every compiler and target,
# so a picture or a recorded run made with one can be compared with another's.
GAME_CXXFLAGS := -std=c++17 -O3 -ffp-contract=off -fno-math-errno -Wall -Wextra -fvisibility=hidden -pthread

.PHONY: all clean test benchmark performance-benchmark web play play-test play-test-web play-record

EMSDK ?= $(HOME)/.cache/chirky/emsdk-$(shell cat .emscripten-version)
EMCC ?= $(if $(wildcard $(EMSDK)/upstream/emscripten/emcc),$(EMSDK)/upstream/emscripten/emcc,emcc)
WEB_FLAGS = -D_GNU_SOURCE -Iinclude -Isrc -std=c11 -O2 -Wall -Wextra -sGL_PREINITIALIZED_CONTEXT=1 -sMIN_WEBGL_VERSION=2 -sMAX_WEBGL_VERSION=2 -sMODULARIZE=1 -sEXPORT_ES6=1 -sENVIRONMENT=web -sALLOW_MEMORY_GROWTH=1 -sFORCE_FILESYSTEM=1 -sEXPORTED_RUNTIME_METHODS=FS,ccall,HEAPU8 --no-entry
WEB_COMMON = src/platform/web/host.c src/platform/web/asset_platform.c src/rect_renderer.c $(CORE_SOURCES)
WEB_HEADERS = $(wildcard include/*.h src/*.h src/platform/web/*.h)
WEB_TARGETS = $(patsubst games/%/game.c,build/web/%.wasm,$(wildcard games/*/game.c)) $(patsubst games/%/game.cpp,build/web/%.wasm,$(wildcard games/*/game.cpp))
EMXX ?= $(patsubst %emcc,%em++,$(EMCC))
.SECONDEXPANSION:

web: build/web/launcher.js $(WEB_TARGETS)
	$(NODE) tools/web-assets.js

.PHONY: texture-tests-web
texture-tests-web: check-web-toolchain
	EMCC="$(EMCC)" TEXTURE_TEST_DIR=build/texture-tests sh tools/texture-tests.sh --web

.PHONY: check-web-toolchain
check-web-toolchain:
	python3 tools/check-web-toolchain.py "$(EMCC)"

build/web/launcher.js $(WEB_TARGETS): | check-web-toolchain

build/web/launcher.js: $(WEB_COMMON) $(WEB_HEADERS) .emscripten-version
	mkdir -p $(@D)
	$(EMCC) $(WEB_FLAGS) -sMAIN_MODULE=1 $(WEB_COMMON) -o $@

build/web/%.wasm: games/%/game.c $$(wildcard games/$$*/*.c games/$$*/*.h) $(WEB_HEADERS) .emscripten-version
	mkdir -p $(@D)
	$(EMCC) -D_GNU_SOURCE -Iinclude -std=c11 -O2 -Wall -Wextra -fvisibility=hidden -sSIDE_MODULE=2 -sEXPORTED_FUNCTIONS=_chirky_game_entry $(wildcard games/$*/*.c) -o $@

# A C++ game: every .cpp below its folder, as for the Pi. The browser has
# one thread.
build/web/%.wasm: games/%/game.cpp $$(shell find games/$$* -name '*.cpp' -o -name '*.h') $(WEB_HEADERS) .emscripten-version
	mkdir -p $(@D)
	$(EMXX) -D_GNU_SOURCE -Iinclude $(filter-out -pthread,$(GAME_CXXFLAGS)) -sSIDE_MODULE=2 -sEXPORTED_FUNCTIONS=_chirky_game_entry $(shell find games/$* -name '*.cpp') -o $@

all: $(TARGET) $(GAME_TARGETS)

$(TARGET): $(SOURCES) $(wildcard include/*.h src/*.h) $(LINUX_HEADERS)
	mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(SOURCES) -o $@.next $(LDLIBS)
	mv $@.next $@

.SECONDEXPANSION:
build/games/%.so: games/%/game.c $$(wildcard games/$$*/*.c games/$$*/*.h) $(wildcard include/*.h)
	mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) -Iinclude -fPIC -shared $(filter %.c,$^) -lm -o $@.next
	mv $@.next $@

# One compiler run for the whole module. GL comes from the host's process.
build/games/%.so: games/%/game.cpp $$(shell find games/$$* -name '*.cpp' -o -name '*.h') $(wildcard include/*.h)
	mkdir -p $(@D)
	$(CXX) -D_GNU_SOURCE -Iinclude $(GAME_CXXFLAGS) -fPIC -shared $(filter %.cpp,$^) -lm -o $@.next
	mv $@.next $@

clean:
	rm -rf build

# EGL pbuffer benchmark; leaves the running CRT host and its input untouched.
benchmark: build/games/rosey-chop.so
	$(CC) $(CPPFLAGS) $(CFLAGS) -ffunction-sections -fdata-sections tools/render_benchmark.c src/rect_renderer.c $(PLATFORM_SOURCES) -pthread -Wl,--gc-sections -ldl -l:libEGL.so.1 -l:libGLESv2.so.2 -o build/render-benchmark
	./build/render-benchmark

# Build only: the explicit supervisor command temporarily takes over the CRT.
performance-benchmark: build/performance-benchmark $(GAME_TARGETS)

build/performance-benchmark: tools/performance_benchmark.c $(SOURCES) $(wildcard src/*.h include/*.h) $(LINUX_HEADERS)
	mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) -ffunction-sections -fdata-sections tools/performance_benchmark.c src/platform/linux/input_bindings.c $(CORE_SOURCES) $(PLATFORM_SOURCES) -Wl,--gc-sections -ldl $(LDLIBS) -o $@

# Scripted play without a Pi or a display (docs/scripted-play.md). The player
# is the shared console and runtime with a software renderer, loading every
# game as a module through the same entry point the Pi uses.
# References must be the same bytes on every machine, so this build pins what
# compilers and C libraries are free to vary: no fused multiply-add, the Pi's
# unsigned plain char, and correctly rounded float maths (portable_math.h).
PLAY := build/chirky-play
PLAY_CFLAGS := -D_GNU_SOURCE -Iinclude -Isrc $(CFLAGS) -ffp-contract=off -funsigned-char
PLAY_SOURCES := src/platform/headless/host.c src/platform/headless/renderer.c src/platform/web/asset_platform.c $(CORE_SOURCES)
# A game that draws through the GPU service (gpu=1) cannot run here.
GPU_GAMES := $(patsubst games/%/game.conf,%,$(shell grep -ls '^gpu=1' games/*/game.conf))
PLAY_GAMES := $(filter-out $(GPU_GAMES),$(patsubst games/%/game.c,%,$(GAME_SOURCES)))
PLAY_MODULES := $(patsubst %,build/play/games/%.so,$(PLAY_GAMES))
$(PLAY): $(PLAY_SOURCES) $(wildcard include/*.h src/*.h src/platform/headless/*.h)
	mkdir -p $(@D)
	$(CC) $(PLAY_CFLAGS) $(PLAY_SOURCES) -ldl -lm -o $@
build/play/games/%.so: games/%/game.c $$(wildcard games/$$*/*.c games/$$*/*.h) $(wildcard include/*.h) src/platform/headless/portable_math.h
	mkdir -p $(@D)
	$(CC) $(PLAY_CFLAGS) -include src/platform/headless/portable_math.h -fPIC -shared $(filter %.c,$^) -lm -o $@

# make play GAME=phosphor-run INPUT=30:0,2:start,120:right CAPTURE=every:30
# SAFE=0,0 is the browser's whole 320x240 picture; SAFE=11,9 a Pi calibrated to 298x222.
OUT ?= build/play/run
play: $(PLAY) $(PLAY_MODULES)
	$(PLAY) $(if $(GAME),--game=$(GAME)) $(if $(INPUT),--input=$(INPUT)) $(if $(FRAMES),--frames=$(FRAMES)) $(if $(CAPTURE),--capture=$(CAPTURE)) $(if $(SAFE),--safe=$(SAFE)) --out=$(OUT)
	$(NODE) tools/play.cjs png $(OUT)

# Every scenario in tests/play against its approved reference.
play-test: $(PLAY) $(PLAY_MODULES)
	@for s in tests/play/*/*/scenario.conf; do d=$${s%/scenario.conf}; \
		$(PLAY) --scenario=$$d --out=build/play/check/$${d#tests/play/} >/dev/null; [ $$? -le 1 ] || exit 2; done
	$(NODE) tools/play.cjs check tests/play build/play/check
	$(NODE) --test tests/play_harness.test.cjs

# The same player and scenarios as WebAssembly under Node: the browser's
# compiler, C library and 32-bit data model against the same references.
PLAY_WEB_FLAGS = $(filter-out -Wpedantic,$(PLAY_CFLAGS))
play-test-web: check-web-toolchain
	mkdir -p build/play/web/games
	@for g in $(PLAY_GAMES); do \
		$(EMCC) $(PLAY_WEB_FLAGS) -include src/platform/headless/portable_math.h -fvisibility=hidden -sSIDE_MODULE=2 \
			-sEXPORTED_FUNCTIONS=_chirky_game_entry games/$$g/*.c -o build/play/web/games/$$g.so || exit 2; done
	$(EMCC) $(PLAY_WEB_FLAGS) -sMAIN_MODULE=1 -sNODERAWFS=1 -sALLOW_MEMORY_GROWTH=1 -sENVIRONMENT=node $(PLAY_SOURCES) -o build/play/web/chirky-play.js
	@for s in tests/play/*/*/scenario.conf; do d=$${s%/scenario.conf}; \
		$(NODE) build/play/web/chirky-play.js --scenario=$$d --modules=build/play/web/games --out=build/play/check-web/$${d#tests/play/} >/dev/null; [ $$? -le 1 ] || exit 2; done
	$(NODE) tools/play.cjs check tests/play build/play/check-web

# Deliberately approve what a scenario looks like now: make play-record SCENARIO=<group>/<name>
play-record: $(PLAY) $(PLAY_MODULES)
	@test -f tests/play/$(SCENARIO)/scenario.conf || { echo "usage: make play-record SCENARIO=<group>/<name>, with tests/play/<group>/<name>/scenario.conf"; exit 2; }
	@for run in first second; do $(PLAY) --scenario=tests/play/$(SCENARIO) --out=build/play/record/$$run >/dev/null; [ $$? -le 1 ] || exit 2; done
	$(NODE) tools/play.cjs record tests/play/$(SCENARIO) build/play/record/first build/play/record/second

test: $(GAME_TARGETS) play-test
	mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) tests/circuit_clash.c -o /tmp/circuit-clash-test
	/tmp/circuit-clash-test
	$(CC) $(CPPFLAGS) $(CFLAGS) tests/circuit_workbench.c -o /tmp/circuit-workbench-test
	/tmp/circuit-workbench-test
	$(NODE) --test tests/circuit_art.cjs
	python3 tests/circuit_sounds.py
	$(NODE) --test tests/workbench_audio.cjs
	$(NODE) --test dashboard/character-tuning.test.js
	$(NODE) --test tests/launcher_art.cjs
	$(NODE) --test tests/ui_atlas.cjs
	$(CC) $(CPPFLAGS) $(CFLAGS) tests/ui_service.c -o /tmp/ui-service-test
	/tmp/ui-service-test
	$(CC) $(CPPFLAGS) $(CFLAGS) tests/rosey_runtime.c games/rosey-chop/*.c -lm -o /tmp/rosey-runtime-test
	/tmp/rosey-runtime-test
	$(CC) $(CPPFLAGS) $(CFLAGS) tests/console.c src/console.c -o /tmp/console-test
	/tmp/console-test
	$(CC) $(CPPFLAGS) $(CFLAGS) tests/runtime.c src/runtime.c -o /tmp/runtime-test
	/tmp/runtime-test
	$(CC) $(CPPFLAGS) $(CFLAGS) tests/save_store.c src/platform/linux/save_store.c -o /tmp/save-store-test
	/tmp/save-store-test
	$(CC) $(CPPFLAGS) $(CFLAGS) tests/asset_store.c src/asset_store.c src/platform/linux/asset_platform.c -pthread -o /tmp/asset-store-test
	/tmp/asset-store-test
	$(CC) $(CPPFLAGS) $(CFLAGS) tests/asset_awaited.c src/asset_store.c -o /tmp/asset-awaited-test
	/tmp/asset-awaited-test
	$(CC) $(CPPFLAGS) $(CFLAGS) tests/audio_mixer.c -pthread -ldl -o /tmp/audio-mixer-test
	/tmp/audio-mixer-test
	$(CC) $(CPPFLAGS) $(CFLAGS) tests/audio_samples.c src/asset_store.c src/platform/linux/asset_platform.c -pthread -ldl -o /tmp/audio-samples-test
	/tmp/audio-samples-test
	$(CC) $(CPPFLAGS) $(CFLAGS) tests/texture_splash.c -o /tmp/texture-splash-test
	/tmp/texture-splash-test
	$(CC) $(CPPFLAGS) $(CFLAGS) tests/platform_runtime.c src/asset_store.c src/platform/linux/asset_platform.c -pthread -ldl -lm -o /tmp/platform-runtime-test
	/tmp/platform-runtime-test $(CURDIR)/build/games
	$(CC) $(CPPFLAGS) $(CFLAGS) tests/trace.c -o /tmp/trace-test
	/tmp/trace-test
	python3 tests/profile_report.py
	python3 tests/capture_profile.py
	python3 tests/performance_analysis.py
	$(CC) $(CPPFLAGS) $(CFLAGS) tests/profile.c -o /tmp/profile-test
	/tmp/profile-test
	python3 tests/gpu_profiler.py
	$(CC) $(CPPFLAGS) $(CFLAGS) tests/gpu_timing.c -o /tmp/gpu-timing-test
	/tmp/gpu-timing-test
	$(CC) $(CPPFLAGS) $(CFLAGS) tests/director_client.c src/platform/linux/director_client.c -pthread -o /tmp/director-client-test
	/tmp/director-client-test
	$(NODE) --test dashboard/editors.test.js dashboard/ppm.test.js dashboard/launcher.test.js dashboard/play.test.js dashboard/robot-preview.test.js tests/robot_asset.test.cjs tests/architecture.test.cjs tests/director_server.test.mjs tests/game_catalog.test.cjs tests/player_audio.cjs tests/player_input.cjs tests/player_program.cjs tests/web_package.cjs
	sh tests/service_install.sh
	python3 tests/provision.py
	mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) tests/splash_runtime.c -o /tmp/splash-runtime-test
	/tmp/splash-runtime-test
	$(CC) $(CPPFLAGS) $(CFLAGS) tests/launcher_runtime.c -o /tmp/launcher-runtime-test
	/tmp/launcher-runtime-test
	$(CC) $(CPPFLAGS) $(CFLAGS) -Werror -fsyntax-only tests/scanout_header.c
	$(CXX) -Isrc/platform/linux -std=c++11 -Wall -Wextra -Wpedantic -Werror -fsyntax-only -x c++ tests/scanout_header.c
	mkdir -p build/tests
	$(CC) $(CPPFLAGS) $(CFLAGS) -fPIC -shared tests/scanout_module.c -o build/tests/scanout-module.so
	$(CC) $(CPPFLAGS) $(CFLAGS) -DSCANOUT_FIXTURE_PLAIN -fPIC -shared tests/scanout_module.c -o build/tests/plain-module.so
	$(CC) $(CPPFLAGS) $(CFLAGS) -ffunction-sections -fdata-sections tests/host_runtime.c src/platform/linux/input_bindings.c src/rect_renderer.c $(CORE_SOURCES) $(PLATFORM_SOURCES) -pthread -Wl,--gc-sections -ldl -l:libGLESv2.so.2 -o /tmp/host-runtime-test
	/tmp/host-runtime-test $(CURDIR)/build
	$(CC) $(CPPFLAGS) $(CFLAGS) -Igames/phosphor-run tests/phosphor_runtime.c games/phosphor-run/*.c -lm -o /tmp/phosphor-runtime-test
	/tmp/phosphor-runtime-test
	$(CC) $(CPPFLAGS) $(CFLAGS) -Igames/phosphor-run tests/robot_runtime.c games/phosphor-run/robot.c -lm -o /tmp/robot-runtime-test
	/tmp/robot-runtime-test
	$(CC) $(CPPFLAGS) $(CFLAGS) tests/bramble_runtime.c games/bramble-hollow/*.c src/asset_store.c src/platform/linux/asset_platform.c -pthread -lm -o /tmp/bramble-runtime-test
	/tmp/bramble-runtime-test

# Local development tool: same robot evaluator and renderer, outside the public package.
.PHONY: robot-preview
robot-preview: build/robot-preview/preview.js
build/robot-preview/preview.js: tools/phosphor-preview.c games/phosphor-run/robot.c games/phosphor-run/robot.h src/rect_renderer.c $(WEB_HEADERS) .emscripten-version | check-web-toolchain
	mkdir -p $(@D)
	$(EMCC) $(WEB_FLAGS) tools/phosphor-preview.c games/phosphor-run/robot.c src/rect_renderer.c -o $@

.PHONY: robot-review
.PHONY: animation-workbench
animation-workbench: build/animation-workbench/circuit-clash/preview.js
build/animation-workbench/circuit-clash/preview.js: tools/circuit-workbench.c games/circuit-clash/game.c $(wildcard games/circuit-clash/*.h) $(WEB_HEADERS) .emscripten-version | check-web-toolchain
	mkdir -p $(@D)
	$(EMCC) $(WEB_FLAGS) tools/circuit-workbench.c -o $@

robot-review:
	mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -ffunction-sections -fdata-sections tools/robot-review.c games/phosphor-run/robot.c src/rect_renderer.c -Wl,--gc-sections -l:libEGL.so.1 -l:libGLESv2.so.2 -lm -o build/robot-review
	./build/robot-review build/robot-gpu-review.ppm
